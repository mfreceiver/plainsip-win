// Adapted 2026 from MicroSIP 3.23.7 global.cpp, mainDlg.cpp and MessagesDlg.cpp.
// Copyright (C) 2011-2026 MicroSIP (http://www.microsip.org)
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <pjsua-lib/pjsua.h>
#include <pjsua-lib/pjsua_internal.h>
#include "phone.h"
#include "version.h"
#include <atomic>
#include <map>
#include <mutex>

namespace sip {
using std::string;
using std::wstring;
inline string utf8(const wstring &value) {
    int n = WideCharToMultiByte(CP_UTF8, 0, value.data(), value.size(), nullptr, 0, nullptr, nullptr);
    string result(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, value.data(), value.size(), result.data(), n, nullptr, nullptr);
    return result;
}
inline pj_str_t str(string &value) {
    return pj_str(value.data());
}

constexpr UINT ended = WM_APP + 1;
constexpr UINT offered = WM_APP + 2;
constexpr UINT confirmed = WM_APP + 4;
inline HWND window;
inline int account = -1, call = -1, recorder = -1, slot = -1;
inline bool muted = false, speakerMuted = false, started = false;
inline wstring remote;

// Each call owns a unique opaque user_data value. A queued UI message can
// outlive a PJSUA slot, even when two invitations use the same SIP Call-ID.
inline std::atomic<WPARAM> nextToken{1};
inline WPARAM currentToken = 0; // UI thread only
inline void stateChanged(int id, pjsip_event *) {
    pjsua_call_info info;
    if (pjsua_call_get_info(id, &info) != PJ_SUCCESS)
        return;
    auto token = reinterpret_cast<WPARAM>(pjsua_call_get_user_data(id));
    if (info.state == PJSIP_INV_STATE_CONFIRMED)
        PostMessage(window, confirmed, token, GetTickCount64());
    if (info.state == PJSIP_INV_STATE_DISCONNECTED)
        PostMessage(window, ended, token, info.last_status);
}

// A CANCEL can release the dialog before the UI even sees the offer. Snapshot
// the caller while the INVITE is valid, without retaining any PJSIP pointers.
inline std::mutex offerMutex;
inline std::map<WPARAM, wstring> pendingOffers;
inline wstring callerNumber(pjsip_rx_data *data) {
    auto *uri = (pjsip_uri *)pjsip_uri_get_uri(data->msg_info.from->uri);
    if (!PJSIP_URI_SCHEME_IS_SIP(uri) && !PJSIP_URI_SCHEME_IS_SIPS(uri))
        return {};
    auto user = ((pjsip_sip_uri *)uri)->user;
    if (!user.ptr || user.slen <= 0 || user.slen > 64)
        return {};
    wstring number(user.ptr, user.ptr + user.slen);
    return phone::validDial(number) ? number : wstring{};
}
inline void incoming(int, int id, pjsip_rx_data *data) {
    WPARAM token = nextToken++;
    if (pjsua_call_set_user_data(id, reinterpret_cast<void *>(token)) == PJ_SUCCESS) {
        std::lock_guard<std::mutex> lock(offerMutex);
        pendingOffers.emplace(token, callerNumber(data));
        if (PostMessage(window, offered, token, id))
            return;
        pendingOffers.erase(token);
    }
    pjsua_call_answer(id, 486, nullptr, nullptr);
}

// PJSUA 2.16's dialog lock keeps a slot from being recycled between checking
// its token and responding to an invitation or hanging up.
template <typename Action> bool withCall(int id, WPARAM token, Action action) {
    if (!token || id < 0 || id >= (int)pjsua_call_get_max_count())
        return false;
    pjsua_call *line;
    pjsip_dialog *dialog;
    if (acquire_call("PlainSIP", id, &line, &dialog) != PJ_SUCCESS)
        return false;
    bool ok = reinterpret_cast<WPARAM>(line->user_data) == token && action();
    pjsip_dlg_dec_lock(dialog);
    return ok;
}
inline bool callInfo(pjsua_call_info &info) {
    return withCall(call, currentToken, [&]() { return pjsua_call_get_info(call, &info) == PJ_SUCCESS; });
}
inline void hangup() {
    withCall(call, currentToken, []() { return pjsua_call_hangup(call, 0, nullptr, nullptr) == PJ_SUCCESS; });
}
inline bool respond(int id, WPARAM token, unsigned code) {
    return withCall(id, token, [&]() {
        pjsua_call_info info;
        if (pjsua_call_get_info(id, &info) != PJ_SUCCESS || info.role != PJSIP_ROLE_UAS ||
            (info.state != PJSIP_INV_STATE_INCOMING && info.state != PJSIP_INV_STATE_EARLY))
            return false;
        return pjsua_call_answer(id, code, nullptr, nullptr) == PJ_SUCCESS;
    });
}
enum class OfferResult { ignored, missed, ringing };
inline OfferResult acceptOffer(int id, WPARAM token, wstring &caller) {
    {
        std::lock_guard<std::mutex> lock(offerMutex);
        auto offer = pendingOffers.extract(token);
        if (offer.empty())
            return OfferResult::ignored;
        caller = std::move(offer.mapped());
    }
    if (call != -1) {
        respond(id, token, 486);
        return OfferResult::ignored;
    }
    if (!respond(id, token, 180))
        return OfferResult::missed;
    call = id;
    currentToken = token;
    return OfferResult::ringing;
}
inline bool answer() { return respond(call, currentToken, 200); }
inline bool reject() { return respond(call, currentToken, 486); }
// PJSUA skips on_call_replace_request while the old call is hanging up.
// Reject before dialog matching so no replacement can be auto-answered.
inline pj_bool_t rejectReplacement(pjsip_rx_data *data) {
    auto *msg = data->msg_info.msg;
    const pj_str_t replaces = pj_str((char *)"Replaces");
    if (msg->line.req.method.id != PJSIP_INVITE_METHOD ||
        !pjsip_msg_find_hdr_by_name(msg, &replaces, nullptr))
        return PJ_FALSE;
    pjsip_endpt_respond_stateless(pjsua_get_pjsip_endpt(), data, PJSIP_SC_BUSY_HERE,
                                  nullptr, nullptr, nullptr);
    return PJ_TRUE;
}
inline bool start(HWND owner) {
    window = owner;
    if (pjsua_create() != PJ_SUCCESS)
        return false;
    pjsua_config cfg;
    pjsua_config_default(&cfg);
    cfg.max_calls = 2; // reserve a slot to reject an incoming INVITE
    cfg.user_agent = pj_str((char *)"PlainSIP/" SIP_VERSION);
    cfg.cb.on_call_state = stateChanged;
    cfg.cb.on_incoming_call = incoming;
    cfg.cb.on_call_transfer_request = [](int, const pj_str_t *, pjsip_status_code *code) {
        *code = PJSIP_SC_FORBIDDEN;
    };
    cfg.cb.on_incoming_subscribe = [](int, pjsua_srv_pres *, int, const pj_str_t *, pjsip_rx_data *,
                                      pjsip_status_code *code, pj_str_t *,
                                      pjsua_msg_data *) { *code = PJSIP_SC_FORBIDDEN; };
    cfg.enable_upnp = PJ_FALSE;
    cfg.enable_unsolicited_mwi = PJ_FALSE;
    pjsua_logging_config log;
    pjsua_logging_config_default(&log);
    log.msg_logging = PJ_FALSE;
    log.console_level = 0;
    pjsua_media_config media;
    pjsua_media_config_default(&media);
    media.enable_ice = media.enable_turn = PJ_FALSE;
    pjsua_transport_config udp;
    pjsua_transport_config_default(&udp);
    udp.port = 0;
    static pjsip_module guard;
    guard = {};
    guard.name = pj_str((char *)"mod-no-replaces");
    guard.id = -1;
    guard.priority = PJSIP_MOD_PRIORITY_UA_PROXY_LAYER - 1;
    guard.on_rx_request = rejectReplacement;
    if (pjsua_init(&cfg, &log, &media) != PJ_SUCCESS ||
        pjsip_endpt_register_module(pjsua_get_pjsip_endpt(), &guard) != PJ_SUCCESS ||
        pjsua_transport_create(PJSIP_TRANSPORT_UDP, &udp, nullptr) != PJ_SUCCESS ||
        pjsua_start() != PJ_SUCCESS) {
        pjsua_destroy();
        return false;
    }
#ifdef TEST_NULL_AUDIO
    pjsua_set_null_snd_dev();
#endif
    return started = true;
}
inline void logout() {
    if (account != -1)
        pjsua_acc_del(account);
    account = -1;
}
inline bool login(const wstring &server, const wstring &user, const wstring &password) {
    logout();
    remote = server;
    auto identity = utf8(L"sip:" + user + L"@" + server);
    auto registrar = utf8(L"sip:" + server + L";transport=udp");
    auto name = utf8(user), secret = utf8(password);
    pjsua_acc_config cfg;
    pjsua_acc_config_default(&cfg);
    cfg.id = str(identity);
    cfg.reg_uri = str(registrar);
    cfg.cred_count = 1;
    auto &auth = cfg.cred_info[0];
    auth.realm = pj_str((char *)"*");
    auth.scheme = pj_str((char *)"digest");
    auth.username = str(name);
    auth.data_type = PJSIP_CRED_DATA_PLAIN_PASSWD;
    auth.data = str(secret);
    cfg.allow_via_rewrite = cfg.allow_sdp_nat_rewrite = cfg.allow_contact_rewrite = PJ_FALSE;
    cfg.sip_stun_use = cfg.media_stun_use = PJSUA_STUN_USE_DISABLED;
    cfg.ka_interval = 0;
    cfg.publish_enabled = cfg.mwi_enabled = PJ_FALSE;
    auto rc = pjsua_acc_add(&cfg, PJ_TRUE, &account);
    SecureZeroMemory(secret.data(), secret.size());
    if (rc != PJ_SUCCESS)
        account = -1;
    return rc == PJ_SUCCESS;
}
inline int status() {
    pjsua_acc_info info;
    if (account < 0 || pjsua_acc_get_info(account, &info) != PJ_SUCCESS)
        return -1;
    if (info.status == 200 && info.expires <= 0)
        return 0;
    return info.status;
}
inline bool dial(const wstring &number) {
    if (call != -1 || status() != 200 || !phone::validDial(number))
        return false;
    auto dest = utf8(phone::uri(number, remote));
    auto uri = str(dest);
    pjsua_call_setting settings;
    pjsua_call_setting_default(&settings);
    settings.aud_cnt = 1;
    settings.vid_cnt = 0;
    int id = -1;
    WPARAM token = nextToken++;
    if (pjsua_call_make_call(account, &uri, &settings, reinterpret_cast<void *>(token), nullptr, &id) !=
        PJ_SUCCESS)
        return false;
    call = id;
    currentToken = token;
    return true;
}
inline void stopRecording() {
    if (recorder != -1)
        pjsua_recorder_destroy(recorder);
    recorder = -1;
}
inline bool connectRecorder() {
    auto rec = pjsua_recorder_get_conf_port(recorder);
    if (pjsua_conf_connect(slot, rec) != PJ_SUCCESS ||
        (!muted && pjsua_conf_connect(0, rec) != PJ_SUCCESS)) {
        stopRecording();
        return false;
    }
    return true;
}
inline bool record(const wstring &path) {
    if (slot < 0 || recorder != -1)
        return false;
    auto filename = utf8(path);
    auto file = str(filename);
    if (pjsua_recorder_create(&file, 0, nullptr, -1, 0, &recorder) != PJ_SUCCESS) {
        recorder = -1;
        return false;
    }
    return connectRecorder();
}
inline bool mute() {
    if (slot < 0)
        return false;
    auto change = muted ? pjsua_conf_connect : pjsua_conf_disconnect;
    if (change(0, slot) != PJ_SUCCESS)
        return false;
    muted = !muted;
    if (recorder != -1 && change(0, pjsua_recorder_get_conf_port(recorder)) != PJ_SUCCESS)
        stopRecording();
    return true;
}
inline bool toggleSpeaker() {
    if (slot < 0)
        return false;
    auto change = speakerMuted ? pjsua_conf_connect : pjsua_conf_disconnect;
    if (change(slot, 0) != PJ_SUCCESS)
        return false;
    speakerMuted = !speakerMuted;
    return true;
}
inline bool mediaState(const pjsua_call_info &info) {
    if (info.media_status != PJSUA_CALL_MEDIA_ACTIVE) {
        slot = -1;
        return true;
    }
    if (slot == info.conf_slot)
        return true;
    slot = info.conf_slot;
    if ((!speakerMuted && pjsua_conf_connect(slot, 0) != PJ_SUCCESS) ||
        (!muted && pjsua_conf_connect(0, slot) != PJ_SUCCESS))
        return false;
    return recorder == -1 || connectRecorder();
}
inline bool tone(char digit) {
    if (slot < 0)
        return false;
    pj_str_t digits{&digit, 1};
    if (pjsua_call_dial_dtmf(call, &digits) == PJ_SUCCESS)
        return true;
    pjsua_call_send_dtmf_param param;
    pjsua_call_send_dtmf_param_default(&param);
    param.method = PJSUA_DTMF_METHOD_SIP_INFO;
    param.digits = digits;
    return pjsua_call_send_dtmf(call, &param) == PJ_SUCCESS;
}
inline void reset() {
    stopRecording();
    slot = call = -1;
    currentToken = 0;
    muted = speakerMuted = false;
}
} // namespace sip
