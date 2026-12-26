#pragma once
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <array>
#include <string>
#include "version.h"

namespace update {
using std::wstring;
using std::string;
constexpr wchar_t current[] = L"" SIP_VERSION;
constexpr wchar_t releases[] = L"/mfreceiver/plainsip-win/releases/";
using Version = std::array<unsigned, 3>;

inline bool parse(const wstring &text, Version &out) {
    size_t i = 0;
    for (auto &part : out) {
        size_t start = i;
        part = 0;
        while (i < text.size() && text[i] >= L'0' && text[i] <= L'9') {
            part = part * 10 + (text[i++] - L'0');
            if (part > 65535) return false;
        }
        if (i == start || (i > start + 1 && text[start] == L'0')) return false;
        if (&part != &out.back() && (i == text.size() || text[i++] != L'.')) return false;
    }
    return i == text.size();
}

struct Internet {
    HINTERNET handle;
    ~Internet() { if (handle) WinHttpCloseHandle(handle); }
};

// Read the stable tag from GitHub's redirect. Only fetch assets by that
// exact tag, even if a new release appears during the download.
inline bool get(const wstring &path, string &body, size_t limit, wstring *tag = nullptr) {
    Internet session{WinHttpOpen(L"PlainSIP/" SIP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 nullptr, nullptr, 0)};
    if (!session.handle || !WinHttpSetTimeouts(session.handle, 5000, 5000, 10000, 15000)) return false;
    Internet host{WinHttpConnect(session.handle, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!host.handle) return false;
    Internet request{WinHttpOpenRequest(host.handle, L"GET", path.c_str(), nullptr, nullptr,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    auto h = request.handle;
    DWORD policy = tag ? WINHTTP_OPTION_REDIRECT_POLICY_NEVER :
                         WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!h || !WinHttpSetOption(h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) ||
        !WinHttpSendRequest(h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(h, nullptr))
        return false;
    DWORD code = 0, size = sizeof(code);
    if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                             &code, &size, nullptr)) return false;
    if (tag) {
        wchar_t location[512]{};
        size = sizeof(location);
        if (code != 302 || !WinHttpQueryHeaders(h, WINHTTP_QUERY_LOCATION, nullptr, location,
                                                &size, nullptr)) return false;
        wstring url(location), prefix = wstring(L"https://github.com") + releases + L"tag/v";
        if (url.compare(0, prefix.size(), prefix)) return false;
        *tag = url.substr(prefix.size());
        return true;
    }
    if (code != 200) return false;
    char buffer[32768];
    DWORD n;
    auto start = GetTickCount64();
    while (GetTickCount64() - start < 120000 && WinHttpReadData(h, buffer, sizeof(buffer), &n)) {
        if (!n) return !body.empty();
        if (body.size() + n > limit) return false;
        body.append(buffer, n);
    }
    return false;
}

inline bool verify(const string &data, const string &manifest) {
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) return false;
    BYTE hash[32];
    auto status = BCryptHash(alg, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), hash, sizeof(hash));
    BCryptCloseAlgorithmProvider(alg, 0);
    if (status) return false;
    string expected;
    const char digits[] = "0123456789abcdef";
    for (BYTE b : hash) {
        expected += digits[b >> 4];
        expected += digits[b & 15];
    }
    expected += "  PlainSIP.exe";
    return manifest == expected + "\n" || manifest == expected + "\r\n";
}

struct Result {
    wstring version;
    string data;
    wstring error;
};
inline Result check() {
    Result r;
    Version local{}, remote{};
    if (!get(wstring(releases) + L"latest", r.data, 0, &r.version) ||
        !parse(r.version, remote) || !parse(current, local))
        r.error = L"无法检查更新，请检查网络和 GitHub 连接后重试。";
    else if (remote <= local)
        r.version.clear();
    return r;
}
inline Result download(const wstring &version) {
    Result r{version};
    string manifest;
    auto path = wstring(releases) + L"download/v" + version + L"/";
    if (!get(path + L"SHA256SUMS", manifest, 512) ||
        !get(path + L"PlainSIP.exe", r.data, 32 * 1024 * 1024))
        r.error = L"下载失败，请稍后重新检查更新。";
    else if (!verify(r.data, manifest))
        r.error = L"更新文件校验失败，已取消安装。";
    return r;
}

struct Install {
    wstring path, backup;
    bool ready = false;

    bool replace(const string &data) {
        wchar_t exe[MAX_PATH];
        DWORD len = GetModuleFileName(nullptr, exe, MAX_PATH);
        if (!len || len >= MAX_PATH || data.empty()) return false;
        path = exe;
        backup = path + L".v" + current + L".bak";
        auto temp = path + L".new";
        HANDLE f = CreateFile(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        DWORD n;
        bool ok = WriteFile(f, data.data(), (DWORD)data.size(), &n, nullptr) &&
                  n == data.size() && FlushFileBuffers(f);
        CloseHandle(f);
        if (ok && MoveFile(path.c_str(), backup.c_str())) {
            if (MoveFile(temp.c_str(), path.c_str())) return ready = true;
            MoveFile(backup.c_str(), path.c_str());
        }
        DeleteFile(temp.c_str());
        return false;
    }
    bool launch() {
        STARTUPINFO si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (!CreateProcess(path.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
            return false;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    void restart() {
        if (launch()) return;
        if (MoveFileEx(backup.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) && launch())
            MessageBox(nullptr, L"新版启动失败，已恢复原版本。", L"PlainSIP", MB_ICONWARNING);
        else
            MessageBox(nullptr, L"启动失败，请检查程序目录中的原版本备份。", L"PlainSIP", MB_ICONERROR);
    }
};
}
