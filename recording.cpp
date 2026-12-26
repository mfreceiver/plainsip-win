// Convert only PlainSIP's own mono PCM16 PJSUA recordings.
#include <windows.h>
#include <string>
#include <vector>
#include <cstdio>
#include <share.h>
#include <algorithm>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/intreadwrite.h>
}
using std::wstring;
namespace {
struct Encoder {
    AVFormatContext *out = nullptr;
    AVCodecContext *codec = nullptr;
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    AVStream *stream = nullptr;
    ~Encoder() {
        av_packet_free(&packet);
        av_frame_free(&frame);
        avcodec_free_context(&codec);
        if (out) {
            avio_closep(&out->pb);
            avformat_free_context(out);
        }
    }
    bool write(AVFrame *samples) {
        if (avcodec_send_frame(codec, samples) < 0)
            return false;
        for (;;) {
            int rc = avcodec_receive_packet(codec, packet);
            if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF)
                return true;
            if (rc < 0)
                return false;
            av_packet_rescale_ts(packet, codec->time_base, stream->time_base);
            if (av_interleaved_write_frame(out, packet) < 0)
                return false;
        }
    }
    bool run(FILE *file, const char *target) {
        unsigned char header[44];
        if (!frame || !packet || fread(header, 1, 44, file) != 44 || memcmp(header, "RIFF", 4) ||
            memcmp(header + 8, "WAVEfmt ", 8) || memcmp(header + 36, "data", 4) ||
            AV_RL16(header + 20) != 1 || AV_RL16(header + 22) != 1 || AV_RL16(header + 34) != 16)
            return false;
        int rate = AV_RL32(header + 24);
        int64_t count = AV_RL32(header + 40) / 2;
        if (count <= 0 || rate <= 0 || _fseeki64(file, 0, SEEK_END) ||
            _ftelli64(file) != 44 + count * 2 || _fseeki64(file, 44, SEEK_SET))
            return false;
        const AVCodec *aac = avcodec_find_encoder(AV_CODEC_ID_AAC);
        if (!aac || !(codec = avcodec_alloc_context3(aac)) ||
            avformat_alloc_output_context2(&out, nullptr, "ipod", target) < 0 ||
            !(stream = avformat_new_stream(out, nullptr)))
            return false;
        codec->sample_rate = rate;
        codec->time_base = {1, rate};
        codec->bit_rate = 24000;
        codec->profile = AV_PROFILE_AAC_LOW;
        codec->sample_fmt = AV_SAMPLE_FMT_FLTP;
        codec->ch_layout = AV_CHANNEL_LAYOUT_MONO;
        codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        stream->time_base = codec->time_base;
        if (avcodec_open2(codec, aac, nullptr) < 0 ||
            avcodec_parameters_from_context(stream->codecpar, codec) < 0 ||
            avio_open(&out->pb, target, AVIO_FLAG_WRITE) < 0 || avformat_write_header(out, nullptr) < 0)
            return false;
        frame->format = codec->sample_fmt;
        frame->sample_rate = rate;
        frame->ch_layout = AV_CHANNEL_LAYOUT_MONO;
        frame->nb_samples = codec->frame_size;
        if (av_frame_get_buffer(frame, 0) < 0)
            return false;
        std::vector<int16_t> pcm(codec->frame_size);
        for (int64_t pos = 0; pos < count; pos += codec->frame_size) {
            frame->pts = pos;
            frame->nb_samples = std::min<int64_t>(codec->frame_size, count - pos);
            if (av_frame_make_writable(frame) < 0 ||
                fread(pcm.data(), 2, frame->nb_samples, file) != size_t(frame->nb_samples))
                return false;
            for (int i = 0; i < frame->nb_samples; i++)
                reinterpret_cast<float *>(frame->data[0])[i] = pcm[i] / 32768.f;
            if (!write(frame))
                return false;
        }
        if (!write(nullptr) || av_write_trailer(out) < 0 || avio_closep(&out->pb) < 0)
            return false;
        AVFormatContext *check = nullptr;
        if (avformat_open_input(&check, target, nullptr, nullptr) < 0)
            return false;
        bool ok = check->nb_streams == 1 && check->streams[0]->codecpar->codec_id == AV_CODEC_ID_AAC &&
                  av_read_frame(check, packet) >= 0;
        avformat_close_input(&check);
        return ok;
    }
};
} // namespace
void convertRecording(wstring base) {
    auto source = base + L".wav", temp = base + L".part.m4a", target = base + L".m4a";
    // Conference port removal can finish asynchronously after recorder_destroy.
    FILE *file = nullptr;
    for (int i = 0; i < 100 && !file; i++) {
        file = _wfsopen(source.c_str(), L"rb", _SH_DENYWR);
        if (!file)
            Sleep(20);
    }
    if (!file)
        return;
    std::vector<char> name(temp.size() * 4 + 1);
    bool ok =
        WideCharToMultiByte(CP_UTF8, 0, temp.c_str(), -1, name.data(), name.size(), nullptr, nullptr) &&
        Encoder().run(file, name.data());
    fclose(file);
    if (ok && MoveFileW(temp.c_str(), target.c_str()))
        DeleteFileW(source.c_str());
    else
        DeleteFileW(temp.c_str());
}
