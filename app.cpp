#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>
#include <shlobj.h>
#include <vector>
#include <future>
#include <commctrl.h>
#include <windowsx.h>
#include "sip.h"
#include "update.h"
#include <sstream>
#include <ctime>
using namespace std;

HWND win, aboutPanel;
NOTIFYICONDATA tray{};
constexpr UINT trayEvent = WM_APP + 3;
#ifdef TEST_NULL_AUDIO
const wchar_t *key = L"Software\\PlainSIPTest", *runKey = L"Software\\PlainSIPTest\\Run";
#else
const wchar_t *key = L"Software\\PlainSIP",
              *runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#endif
wstring speedDial, folder, number, result;
vector<wstring> history;
bool connected = false, inTray = false;
bool incomingCall = false, ringing = false, rejected = false;
constexpr wchar_t unknownCaller[] = L"未知号码";
int page = 0;
UINT taskbar;
ULONGLONG since;

HWND item(int id) {
    return GetDlgItem(win, id);
}
void label(int id, const wstring &s) {
    SetDlgItemText(win, id, s.c_str());
}
wstring value(int id) {
    wstring s(GetWindowTextLength(item(id)) + 1, 0);
    s.resize(GetDlgItemText(win, id, s.data(), s.size()));
    return s;
}
void warn(const wstring &msg) {
    MessageBox(win, msg.c_str(), L"PlainSIP", MB_ICONWARNING);
}
bool confirm(const wchar_t *msg) {
    return MessageBox(win, msg, L"PlainSIP", MB_YESNO | MB_DEFBUTTON2) == IDYES;
}
LRESULT send(int id, UINT msg, WPARAM arg = 0, LPARAM data = 0) {
    return SendDlgItemMessage(win, id, msg, arg, data);
}
vector<wstring> split(const wstring &s, wchar_t sep) {
    wistringstream stream(s);
    vector<wstring> parts;
    for (wstring line; getline(stream, line, sep);)
        parts.push_back(line);
    return parts;
}
bool save(const wchar_t *name, const wstring &data, bool protect = false) {
    DATA_BLOB input{DWORD(data.size() * sizeof(wchar_t)), (BYTE *)data.data()}, encrypted{};
    if (protect && !CryptProtectData(&input, nullptr, nullptr, nullptr, nullptr,
                                     CRYPTPROTECT_UI_FORBIDDEN, &encrypted))
        return false;
    auto &blob = protect ? encrypted : input;
    auto rc = RegSetKeyValue(HKEY_CURRENT_USER, key, name, REG_BINARY, blob.pbData, blob.cbData);
    LocalFree(encrypted.pbData);
    return rc == ERROR_SUCCESS;
}
wstring load(const wchar_t *name, bool protect = false) {
    DWORD n = 0;
    if (RegGetValue(HKEY_CURRENT_USER, key, name, RRF_RT_REG_BINARY, nullptr, nullptr, &n) || !n ||
        n > 4000000)
        return {};
    vector<BYTE> bytes(n);
    if (RegGetValue(HKEY_CURRENT_USER, key, name, RRF_RT_REG_BINARY, nullptr, bytes.data(), &n))
        return {};
    DATA_BLOB input{n, bytes.data()}, plain{};
    if (protect && !CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                                       CRYPTPROTECT_UI_FORBIDDEN, &plain))
        return {};
    auto &blob = protect ? plain : input;
    wstring s((wchar_t *)blob.pbData, blob.cbData / sizeof(wchar_t));
    if (protect)
        SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return s;
}
bool writeText(const wstring &path, const wstring &text) {
    auto temp = path + L".tmp";
    auto data = sip::utf8(text);
    if (path.empty() || (!text.empty() && data.empty()))
        return false;
    HANDLE file = CreateFile(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) &&
              written == data.size() && FlushFileBuffers(file);
    CloseHandle(file);
    ok = ok && MoveFileEx(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok)
        DeleteFile(temp.c_str());
    return ok;
}

wstring recentsPath;
bool historyReadable = false;
bool saveHistory(const vector<wstring> &rows) {
    wstring text;
    for (const auto &row : rows)
        text += row + L"\r\n";
    return historyReadable && writeText(recentsPath, text);
}
bool parseHistory(const wstring &text) {
    vector<wstring> rows;
    wistringstream stream(text);
    for (wstring row; getline(stream, row);) {
        if (!row.empty() && row.back() == L'\r')
            row.pop_back();
        if (row.empty())
            continue;
        auto fields = split(row, L'\t');
        if (fields.size() < 2 || fields.size() > 3 ||
            (fields[1] != unknownCaller && !phone::validDial(fields[1])) ||
            row.find(L'\0') != wstring::npos)
            return false;
        rows.push_back(row);
        if (rows.size() == 200)
            break;
    }
    history = move(rows);
    return true;
}
bool loadHistory() {
    if (recentsPath.empty())
        return false;
    HANDLE file = CreateFile(recentsPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
            return false;
        // Import only when the file is absent. An empty file means the user cleared the list.
        DWORD size = 0;
        auto rc = RegGetValue(HKEY_CURRENT_USER, key, L"History", RRF_RT_REG_BINARY, nullptr, nullptr, &size);
        if (rc == ERROR_FILE_NOT_FOUND)
            return true;
        if (rc || size % sizeof(wchar_t))
            return false;
        auto legacy = load(L"History");
        if (legacy.size() * sizeof(wchar_t) != size || !parseHistory(legacy))
            return false;
        if (!writeText(recentsPath, legacy))
            return false;
        if (RegDeleteKeyValue(HKEY_CURRENT_USER, key, L"History"))
            warn(L"记录已迁移，但未能删除注册表中的旧记录。");
        return true;
    }
    DWORD size = GetFileSize(file, nullptr), count = 0;
    string bytes;
    if (size <= 4000000)
        bytes.resize(size);
    bool ok = size == bytes.size() && ReadFile(file, bytes.data(), size, &count, nullptr) && count == size;
    CloseHandle(file);
    if (!ok)
        return false;
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0)
        bytes.erase(0, 3);
    wstring text(bytes.size(), 0);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), bytes.size(),
                                text.data(), text.size());
    if (!n && !bytes.empty())
        return false;
    text.resize(n);
    return parseHistory(text);
}
bool startAtLogin(bool enabled) {
    if (!enabled) {
        auto rc = RegDeleteKeyValue(HKEY_CURRENT_USER, runKey, L"PlainSIP");
        return !rc || rc == ERROR_FILE_NOT_FOUND;
    }
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileName(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH)
        return false;
    wstring cmd = L"\"" + wstring(path) + L"\" /tray";
    return !RegSetKeyValue(HKEY_CURRENT_USER, runKey, L"PlainSIP", REG_SZ, cmd.c_str(),
                           (cmd.size() + 1) * sizeof(wchar_t));
}
bool pinned = false, automatic = false, pendingRecord = false;
bool editing = false, dirty = false;
wstring callId, callStamp, noteId;
vector<future<void>> jobs;
void convertRecording(wstring base);
bool ensureFolder() {
    if (folder.empty())
        return false;
    if (CreateDirectory(folder.c_str(), nullptr))
        return true;
    auto attr = GetFileAttributes(folder.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}
wstring basePath(const wstring &id) {
    return folder + L"\\" + id;
}
bool exists(const wstring &path) {
    auto a = GetFileAttributes(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
wstring uniqueTime(const SYSTEMTIME &t) {
    wchar_t text[48];
    swprintf(text, 48, L"%04d%02d%02d-%02d%02d%02d-%03d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
             t.wSecond, t.wMilliseconds);
    wstring name = text;
    for (int n = 1;; n++) {
        auto path = basePath(name);
        // A missed call has a history row even when no files exist.
        bool used = false;
        for (const auto &row : history) {
            auto parts = split(row, L'\t');
            if (parts.size() == 3 && parts[2] == name) {
                used = true;
                break;
            }
        }
        if (!used && !exists(path + L".wav") && !exists(path + L".m4a") && !exists(path + L".txt"))
            return name;
        name = wstring(text) + L"-" + to_wstring(n);
    }
}
wstring uniqueTime() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return uniqueTime(t);
}
bool saveNote() {
    KillTimer(win, 2);
    if (!dirty)
        return true;
    auto path = basePath(noteId) + L".txt";
    auto text = value(128);
    bool ok = (text.empty() && !exists(path)) || (ensureFolder() && writeText(path, text));
    dirty = !ok;
    label(129, ok ? L"备注已保存" : L"保存失败，请检查目录权限或复制备注");
    return ok;
}
void startRecording() {
    pendingRecord = false;
    if (ensureFolder() && sip::record(basePath(callId) + L".wav"))
        return;
    label(102, L"录音失败");
    warn(L"录音启动失败，请检查程序目录下 Recordings 文件夹的写入权限和磁盘空间。");
}
// Version 0.1.0 rows only contain a summary and a number.
wstring historyPath(const wstring &row) {
    auto parts = split(row, L'\t');
    if (folder.empty() || parts.size() != 3 || parts[2].size() < 19 ||
        parts[2].find_first_not_of(L"0123456789-") != wstring::npos)
        return {};
    return basePath(parts[2]);
}
wstring audioFor(const wstring &row) {
    auto base = historyPath(row);
    if (!base.empty())
        for (auto ext : {L".m4a", L".wav"})
            if (exists(base + ext))
                return base + ext;
    return {};
}
wstring noteFor(const wstring &row) {
    auto base = historyPath(row);
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!base.empty() && GetFileAttributesEx((base + L".txt").c_str(), GetFileExInfoStandard, &info) &&
        info.nFileSizeLow)
        return base + L".txt";
    return {};
}
void reveal(const wstring &row) {
    auto file = audioFor(row);
    if (file.empty())
        return warn(L"未找到录音文件。");
    auto path = ILCreateFromPath(file.c_str());
    auto directory = ILCreateFromPath(folder.c_str());
    PCUITEMID_CHILD child = path ? ILFindLastID(path) : nullptr;
    bool ok = directory && child && SUCCEEDED(SHOpenFolderAndSelectItems(directory, 1, &child, 0));
    ILFree(directory);
    ILFree(path);
    if (!ok)
        warn(L"无法在资源管理器中定位录音文件。");
}
#include "ui.h"
void dial(wstring dest);
void minimizeToTray();
void historyAction(int index, bool open) {
    if (index < 0 || size_t(index) >= history.size())
        return;
    if (open)
        return reveal(history[index]);
    if (sip::call != -1 || sip::status() != 200)
        return warn(L"请先注册并结束当前通话。");
    auto parts = split(history[index], L'\t');
    if (parts.size() > 1 && phone::validDial(parts[1]))
        dial(parts[1]);
}
LRESULT CALLBACK listProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
        DWORD hit = SendMessage(h, LB_ITEMFROMPOINT, 0, l);
        int index = LOWORD(hit);
        RECT rect{};
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (!HIWORD(hit) && size_t(index) < history.size() &&
            SendMessage(h, LB_GETITEMRECT, index, (LPARAM)&rect) != LB_ERR && PtInRect(&rect, pt)) {
            int x = rect.right - pt.x;
            int step = ui::actionWidth();
            auto &row = history[index];
            if (x <= step || (x <= 2 * step && !audioFor(row).empty())) {
                if (msg == WM_LBUTTONDOWN)
                    historyAction(index, x > step);
                return 0;
            }
            int noteX = audioFor(row).empty() ? step : 2 * step;
            if (x > noteX && x <= noteX + step && !noteFor(row).empty()) {
                if (msg == WM_LBUTTONDOWN && (INT_PTR)ShellExecute(win, L"open", noteFor(row).c_str(),
                                                                   nullptr, nullptr, SW_SHOW) <= 32)
                    warn(L"无法打开备注文件。");
                return 0;
            }
        }
    }
    return DefSubclassProc(h, msg, w, l);
}

void editNote(bool show) {
    editing = show;
    for (int i = 110; i <= 121; i++)
        ShowWindow(item(i), page == 0 && !show ? SW_SHOW : SW_HIDE);
    for (int i : {128, 129})
        ShowWindow(item(i), page == 0 && show ? SW_SHOW : SW_HIDE);
    label(127, show ? L"拨号盘" : L"备注");
    if (page == 0)
        SetFocus(item(show ? 128 : 100));
}
void showActions() {
    bool active = sip::call != -1;
    bool retry = editing && !active;
    if (bool(GetWindowLong(item(22), GWL_STYLE) & WS_VISIBLE) != (page == 0 && !active))
        ShowWindow(item(22), page == 0 && !active ? SW_SHOW : SW_HIDE);
    for (int id : {122, 123, 124, 127, 130}) {
        bool visible = page == 0 && (retry ? id == 127
                                     : !active ? id == 122 || id == 123
                                     : id == 124 || id == (ringing ? 130 : 127));
        if (bool(GetWindowLong(item(id), GWL_STYLE) & WS_VISIBLE) != visible)
            ShowWindow(item(id), visible ? SW_SHOW : SW_HIDE);
    }
}
WORD speedKey = 0;
int hotkeyId = 0;
bool registerSpeedKey(int id, WORD chord) {
    UINT keyCode = LOBYTE(chord), flags = HIBYTE(chord);
    UINT mods = (flags & HOTKEYF_CONTROL ? MOD_CONTROL : 0) |
                (flags & HOTKEYF_ALT ? MOD_ALT : 0) | (flags & HOTKEYF_SHIFT ? MOD_SHIFT : 0);
    if (!keyCode || (!(mods & (MOD_CONTROL | MOD_ALT)) && (keyCode < VK_F1 || keyCode > VK_F11)))
        return false;
    return RegisterHotKey(win, id, mods | MOD_NOREPEAT, keyCode);
}
void updateSpeedButtons() {
    WORD chord = send(416, HKM_GETHOTKEY);
    EnableWindow(item(418), chord != 0);
    EnableWindow(item(415), value(409) != speedDial || chord != speedKey || (speedKey && !hotkeyId));
}
void saveSpeedDial() {
    auto dest = value(409);
    WORD chord = send(416, HKM_GETHOTKEY);
    if (!dest.empty() && !phone::validDial(dest))
        return warn(L"请输入有效的快速拨号号码或功能码。");
    if (dest.empty() && chord)
        return warn(L"请填写快速拨号号码，或先清除快捷键。");
    // Reserve the replacement first so a conflict cannot break the existing binding.
    int next = chord ? hotkeyId : 0;
    if (chord && (!hotkeyId || chord != speedKey)) {
        next = hotkeyId == 1 ? 2 : 1;
        if (!registerSpeedKey(next, chord))
            return warn(L"快捷键已被占用或不可用。请换用 Ctrl 或 Alt 组合键，或 F1 至 F11。");
    }
    if (!save(L"SpeedDial", dest + L"\n" + to_wstring(chord), true)) {
        if (next && next != hotkeyId)
            UnregisterHotKey(win, next);
        return warn(L"快速拨号保存失败。");
    }
    if (hotkeyId && next != hotkeyId)
        UnregisterHotKey(win, hotkeyId);
    hotkeyId = next;
    speedKey = chord;
    speedDial = dest;
    updateSpeedButtons();
}
void loadSpeedDial() {
    auto saved = split(load(L"SpeedDial", true), L'\n');
    if (saved.size() == 2) {
        speedDial = saved[0];
        auto keyValue = wcstoul(saved[1].c_str(), nullptr, 10);
        speedKey = keyValue <= 0xffff ? WORD(keyValue) : 0;
    } else {
        // Earlier versions stored the number separately or inside the SIP account.
        auto legacy = load(L"Pickup", true);
        auto fields = split(load(L"Account", true), L'\n');
        speedDial = legacy.empty() ? (fields.size() == 6 ? fields[4] : L"") : legacy.substr(1);
    }
    if (speedKey && phone::validDial(speedDial)) {
        if (registerSpeedKey(1, speedKey))
            hotkeyId = 1;
        else
            warn(L"快速拨号快捷键不可用，请在设置中重新保存或更换快捷键。");
    }
}
void restoreFields() {
    auto fields = split(load(L"Account", true), L'\n');
    if (fields.size() != 6 && fields.size() != 5)
        fields = {L"", L"5060", L"", L"", L"."};
    label(402, fields[0]);
    label(403, fields[1]);
    label(406, fields[2]);
    label(407, fields[3]);
    label(409, speedDial);
    send(416, HKM_SETHOTKEY, speedKey);
    updateSpeedButtons();
}
void showPage(int next, bool interrupted = false) {
    if (editing && !interrupted && !saveNote())
        return;
    if (page == 3 && next != 3 && !interrupted)
        restoreFields();
    page = next;
    ShowWindow(item(20), page ? SW_SHOW : SW_HIDE);
    ShowWindow(item(10), page ? SW_HIDE : SW_SHOW);
    label(20, page == 2 ? L"通话记录" : L"设置");
    for (int group : {0, 2, 3})
        for (int id = 100 * (group + 1); id < 100 * (group + 1) + 30; id++)
            if (auto h = item(id))
                ShowWindow(h, group == page ? SW_SHOW : SW_HIDE);
    ShowWindow(item(303), page == 2 && history.empty() ? SW_SHOW : SW_HIDE);
    ShowWindow(item(300), page == 2 && !history.empty() ? SW_SHOW : SW_HIDE);
    editNote(false);
    showActions();
    SetFocus(item(page == 0 ? 100 : page == 2 ? (history.empty() ? 20 : 300) : 402));
}
void login(bool update) {
    auto host = value(402), port = value(403), user = value(406), pass = value(407);
    if (!phone::validAccount(host, port, user))
        return warn(L"请检查地址、端口及用户名。");
    if (update) {
        if (!speedDial.empty() && load(L"SpeedDial", true).empty() &&
            !save(L"SpeedDial", speedDial + L"\n0", true))
            return warn(L"旧快速拨号号码迁移失败，账号未更新。");
        if (!save(L"Account", host + L"\n" + port + L"\n" + user + L"\n" + pass + L"\n.", true))
            return warn(L"无法加密保存账号。");
    }
    if (!sip::login(host + L":" + port, user, pass))
        warn(L"无法创建 SIP 账号。");
}
void refreshHistory() {
    send(300, LB_RESETCONTENT);
    for (auto &row : history)
        send(300, LB_ADDSTRING, 0, (LPARAM)row.c_str());
    ShowWindow(item(303), page == 2 && history.empty() ? SW_SHOW : SW_HIDE);
    ShowWindow(item(300), page == 2 && !history.empty() ? SW_SHOW : SW_HIDE);
}
wstring stamp(const wchar_t *fmt) {
    time_t now = time(nullptr);
    wchar_t buf[64];
    wcsftime(buf, 64, fmt, localtime(&now));
    return buf;
}
wstring duration() {
    auto sec = (GetTickCount64() - since) / 1000;
    return to_wstring(sec / 60) + L":" + (sec % 60 < 10 ? L"0" : L"") + to_wstring(sec % 60);
}
void markConnected(ULONGLONG when) {
    if (!connected) {
        connected = true;
        since = when;
    }
}
void tick() {
    for (auto it = jobs.begin(); it != jobs.end();) {
        if (it->wait_for(chrono::seconds(0)) == future_status::ready) {
            it = jobs.erase(it);
            InvalidateRect(item(300), nullptr, FALSE);
        } else
            ++it;
    }
    int code = sip::status();
    wstring status = code < 0      ? L"未注册"
                     : code == 200 ? L"已注册"
                     : code < 200  ? L"正在注册…"
                                   : L"注册失败 " + to_wstring(code);
    if (value(11) != status || ui::registration != code) {
        ui::registration = code;
        label(11, status);
        InvalidateRect(item(11), nullptr, FALSE);
        auto tip = L"PlainSIP · " + status;
        lstrcpyn(tray.szTip, tip.c_str(), 128);
        if (inTray)
            Shell_NotifyIcon(NIM_MODIFY, &tray);
    }
    bool active = sip::call != -1;
    bool ready = !active && code == 200;
    showActions();
    for (int id : {122, 123})
        EnableWindow(item(id), ready);
    EnableWindow(item(413), !active && sip::account != -1);
    EnableWindow(item(412), !active && sip::started);
    EnableWindow(item(124), active);
    EnableWindow(item(101), !active);
    if (bool(GetWindowLong(item(100), GWL_STYLE) & ES_READONLY) != active)
        send(100, EM_SETREADONLY, active);
    if (active) {
        pjsua_call_info info;
        if (sip::callInfo(info)) {
            if (!ringing && !rejected && !sip::mediaState(info)) {
                result = L"音频或录音连接失败，已挂断";
                sip::hangup();
                label(102, result);
                return;
            }
            if (info.state == PJSIP_INV_STATE_CONFIRMED) {
                markConnected(GetTickCount64());
                if (pendingRecord && sip::slot >= 0) {
                    startRecording();
                    if (sip::call == -1)
                        return;
                }
                result = (sip::slot < 0 ? L"等待音频  " : L"通话中  ") + duration();
            } else if (!incomingCall && info.state == PJSIP_INV_STATE_EARLY)
                result = L"正在振铃…";
        }
    }
    bool dot = sip::recorder >= 0 && (GetTickCount64() - since) % 1000 < 500;
    if (ui::recordingDot != dot) {
        ui::recordingDot = dot;
        InvalidateRect(item(102), nullptr, FALSE);
    }
    if (result != value(102))
        label(102, result);
    ui::updateMeters();
    for (int id : {103, 104}) {
        EnableWindow(item(id), connected && sip::slot >= 0);
        auto caption = id == 103 ? (sip::muted ? L"恢复麦克风" : L"麦克风静音")
                                 : (sip::speakerMuted ? L"恢复扬声器" : L"屏蔽扬声器");
        if (value(id) != caption) {
            label(id, caption);
            InvalidateRect(item(id), nullptr, FALSE);
        }
    }
}
void ringOnce() {
#ifndef TEST_NULL_AUDIO
    PlaySound(L"SystemAsterisk", nullptr, SND_ALIAS | SND_ASYNC);
#endif
}
void stopRinging() {
    if (!ringing)
        return;
    ringing = false;
    KillTimer(win, 4);
#ifndef TEST_NULL_AUDIO
    PlaySound(nullptr, nullptr, 0);
#endif
    label(124, L"挂机");
}
INT_PTR CALLBACK panelProc(HWND, UINT, WPARAM, LPARAM);
namespace updates {
HWND panel;
bool resume;
}
void beginCall(const wstring &dest, bool inbound) {
    if (updates::panel && IsWindowVisible(updates::panel)) {
        ShowWindow(updates::panel, SW_HIDE);
        updates::resume = true;
    }
    if (aboutPanel && IsWindowVisible(aboutPanel))
        ShowWindow(aboutPanel, SW_HIDE);
    incomingCall = ringing = inbound;
    rejected = false;
    callId = uniqueTime();
    callStamp = stamp(L"%m-%d %H:%M");
    // A failed write from a previous call must not block an incoming call
    // or attach the unsaved text to the new caller.
    if (saveNote()) {
        noteId = callId;
        label(128, L"");
        dirty = false;
        label(129, L"通话备注 · 自动保存");
    }
    EnableWindow(item(127), noteId == callId);
    pendingRecord = automatic;
    number = dest;
    result = inbound ? L"来电" : L"正在呼叫…";
    label(100, dest);
    if (inbound) {
        label(124, L"拒接");
        ringOnce();
        SetTimer(win, 4, 2500, nullptr);
    }
    showPage(0, inbound);
    tick();
}
void dial(wstring dest) {
    if (sip::call != -1)
        return;
    if (!phone::validDial(dest))
        return warn(L"请输入有效号码或功能码。");
    if (!saveNote())
        return warn(L"上次备注尚未保存，请先复制或保存备注。");
    if (!sip::dial(dest))
        return warn(L"呼叫失败，请检查注册和音频设备。");
    beginCall(dest, false);
}
void addHistory(const wstring &row) {
    history.insert(history.begin(), row);
    if (history.size() > 200)
        history.resize(200);
    if (!saveHistory(history))
        warn(L"通话记录未保存，请检查程序目录权限和 Recents.txt。");
    refreshHistory();
}
void finish(int code) {
    stopRinging();
    wstring summary;
    if (connected)
        summary = (incomingCall ? L"来电通话  " : L"通话结束  ") + duration();
    else if (incomingCall)
        summary = rejected ? L"已拒接" : L"未接来电";
    else
        summary = L"未接通  " + to_wstring(code);
    incomingCall = rejected = false;
    bool recorded = sip::recorder != -1;
    sip::reset();
    connected = false;
    EnableWindow(item(127), TRUE);
    editNote(!saveNote());
    if (editing)
        label(127, L"重试保存");
    wstring row = callStamp + L"    " + summary + L"\t" + number + L"\t" + callId;
    if (recorded) {
        try {
            jobs.push_back(async(launch::async, convertRecording, basePath(callId)));
        } catch (const system_error &) {
            // The WAV remains available if a worker cannot start.
        }
    }
    number.clear();
    label(100, L"");
    pendingRecord = false;
    result = summary;
    if (page == 0 && !editing)
        SetFocus(item(100));
    addHistory(row);
    tick();
}
void command(int id, int event) {
    if (ringing && ((id >= 110 && id <= 123) || id == 127 || id == 22))
        return;
    if (id == 20 || id == 22)
        return showPage(id - 20);
    if (id >= 110 && id <= 121) {
        auto digit = value(id);
        if (sip::call != -1) {
            if (!sip::tone((char)digit[0]))
                warn(L"未能发送 DTMF。");
        } else {
            send(100, EM_REPLACESEL, TRUE, (LPARAM)digit.c_str());
            SetFocus(item(100));
        }
        return;
    }
    switch (id) {
    case 24:
        if (SetWindowPos(win, pinned ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
            pinned = !pinned;
            label(24, pinned ? L"取消置顶" : L"置顶");
            InvalidateRect(item(24), nullptr, FALSE);
        }
        break;
    case 25:
        minimizeToTray();
        break;
    case 100:
        if (event == EN_SETFOCUS)
            HideCaret(item(100));
        if (event == EN_CHANGE && sip::call == -1)
            result.clear();
        break;
    case IDOK:
        if (page == 0 && IsWindowEnabled(item(122)))
            dial(value(100));
        break;
    case IDCANCEL:
        if (editing) {
            if (saveNote())
                editNote(false);
            return;
        }
        if (page)
            return showPage(0);
        SendMessage(win, WM_CLOSE, 0, 0);
        break;
    case 101:
        send(100, WM_CHAR, VK_BACK);
        SetFocus(item(100));
        break;
    case 122:
        if (page == 0 && IsWindowEnabled(item(122)))
            dial(value(100));
        break;
    case 123:
        if (speedDial.empty())
            return warn(L"请右键点击托盘图标，进入设置并保存快速拨号号码。");
        dial(speedDial);
        break;
    case 130:
        if (ringing) {
            if (!sip::answer())
                return warn(L"接听失败，请检查通话状态和音频设备。");
            stopRinging();
            result = L"正在接通…";
            tick();
        }
        break;
    case 124:
        if (ringing) {
            if (!sip::reject())
                return warn(L"拒接失败，请检查通话状态。");
            rejected = true;
            stopRinging();
            tick();
        } else if (sip::call != -1)
            sip::hangup();
        break;
    case 103:
    case 104:
        if (connected && sip::slot >= 0) {
            if (!(id == 103 ? sip::mute() : sip::toggleSpeaker()))
                warn(L"静音切换失败。");
            tick();
        }
        break;
    case 127:
        if (!editing || saveNote())
            editNote(!editing);
        break;
    case 128:
        if (event == EN_CHANGE && editing) {
            dirty = true;
            label(129, L"正在保存备注…");
            SetTimer(win, 2, 450, nullptr);
        }
        break;
    case 304:
        if (!ensureFolder() ||
            (INT_PTR)ShellExecute(win, L"open", folder.c_str(), nullptr, nullptr, SW_SHOW) <= 32)
            warn(L"无法打开录音目录。");
        break;
    case 300:
        if (event == LBN_DBLCLK)
            historyAction(send(300, LB_GETCURSEL), false);
        break;
    case 302:
        if (confirm(L"清空通话记录？录音与备注文件将保留。")) {
            if (!saveHistory({}))
                return warn(L"无法写入 Recents.txt，未清空通话记录。");
            history.clear();
            refreshHistory();
        }
        break;
    case 409:
    case 416:
        if (event == EN_CHANGE)
            updateSpeedButtons();
        break;
    case 418:
        send(416, HKM_SETHOTKEY, 0);
        updateSpeedButtons();
        break;
    case 415:
        saveSpeedDial();
        break;
    case 410:
    case 414: {
        if (event != BN_CLICKED)
            break;
        bool enabled = IsDlgButtonChecked(win, id) == BST_CHECKED;
        if (id == 410 ? !startAtLogin(enabled) : !save(L"Automatic", enabled ? L"1" : L"0")) {
            CheckDlgButton(win, id, enabled ? BST_UNCHECKED : BST_CHECKED);
            return warn(id == 410 ? L"自启设置保存失败。" : L"自动录音设置保存失败。");
        }
        if (id == 414)
            automatic = enabled;
        break;
    }
    case 412:
        login(true);
        break;
    case 413:
        sip::logout();
        break;
    }
}
void savePosition() {
    RECT r;
    if (IsIconic(win) || IsZoomed(win) || !GetWindowRect(win, &r))
        return;
    POINT pos{r.left, r.top};
    RegSetKeyValue(HKEY_CURRENT_USER, key, L"WindowPosition", REG_BINARY, &pos, sizeof(pos));
}
void restorePosition() {
    POINT pos{};
    DWORD size = sizeof(pos);
    RECT r;
    if (RegGetValue(HKEY_CURRENT_USER, key, L"WindowPosition", RRF_RT_REG_BINARY, nullptr, &pos, &size) ||
        size != sizeof(pos) || !GetWindowRect(win, &r))
        return;
    MONITORINFO monitor{sizeof(MONITORINFO)};
    if (!GetMonitorInfo(MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    const auto &work = monitor.rcWork;
    auto x = max(work.left, min(pos.x, work.right - (r.right - r.left)));
    auto y = max(work.top, min(pos.y, work.bottom - (r.bottom - r.top)));
    SetWindowPos(win, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
void restore() {
    ShowWindow(win, SW_RESTORE);
    SetForegroundWindow(win);
}
// The window never owns a taskbar button, so a minimized window could not be
// reached again. Hiding is safe even without a tray icon: addTray() restores
// the window while it keeps retrying.
void minimizeToTray() {
    ShowWindow(win, SW_HIDE);
}
void openSettings() {
    if (sip::call != -1)
        return;
    restore();
    showPage(3);
}
void addTray() {
    inTray = Shell_NotifyIcon(NIM_ADD, &tray);
    if (inTray)
        KillTimer(win, 3);
    else {
        SetTimer(win, 3, 3000, nullptr);
        if (!IsWindowVisible(win))
            restore();
    }
}
void init() {
    taskbar = RegisterWindowMessage(L"TaskbarCreated");
    tray.cbSize = sizeof(tray);
    tray.hWnd = win;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.uCallbackMessage = trayEvent;
    tray.hIcon = LoadIcon(GetModuleHandle(nullptr), MAKEINTRESOURCE(2));
    SendMessage(win, WM_SETICON, ICON_BIG, (LPARAM)tray.hIcon);
    SendMessage(win, WM_SETICON, ICON_SMALL, (LPARAM)tray.hIcon);
    wcscpy(tray.szTip, L"PlainSIP");
    addTray();
    ui::initFonts();
    HWND tips = CreateWindowEx(
        WS_EX_TOPMOST, TOOLTIPS_CLASS, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, win, nullptr, GetModuleHandle(nullptr), nullptr);
    for (int id : {22, 24, 25, 101, 122, 123}) {
        TOOLINFO tool{};
        tool.cbSize = sizeof(tool);
        tool.hwnd = win;
        tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        tool.uId = (UINT_PTR)item(id);
        auto text = id == 24 ? L"切换窗口置顶" : value(id);
        tool.lpszText = text.data();
        SendMessage(tips, TTM_ADDTOOL, 0, (LPARAM)&tool);
    }
    for (int id : {100, 406, 409})
        send(id, EM_SETLIMITTEXT, 64);
    send(128, EM_SETLIMITTEXT, 32000);
    send(403, EM_SETLIMITTEXT, 5);
    send(402, EM_SETLIMITTEXT, 253);
    send(407, EM_SETLIMITTEXT, 256);
    loadSpeedDial();
    restoreFields();
    DWORD bytes = 0;
    if (!RegGetValue(HKEY_CURRENT_USER, runKey, L"PlainSIP", RRF_RT_REG_SZ, nullptr, nullptr, &bytes))
        CheckDlgButton(win, 410, BST_CHECKED);
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileName(nullptr, path, MAX_PATH);
    if (len && len < MAX_PATH) {
        auto dir = wstring(path).substr(0, wstring(path).find_last_of(L'\\') + 1);
        folder = dir + L"Recordings";
        recentsPath = dir + L"Recents.txt";
    }
    automatic = load(L"Automatic") == L"1";
    CheckDlgButton(win, 414, automatic ? BST_CHECKED : BST_UNCHECKED);
    SetWindowSubclass(item(300), listProc, 1, 0);
    send(300, LB_SETITEMHEIGHT, 0, MulDiv(56, GetDpiForWindow(win), 96));
    historyReadable = loadHistory();
    if (!historyReadable)
        warn(L"无法读取或迁移通话记录。请检查 Recents.txt 格式和程序目录权限后重启。");
    refreshHistory();
    showPage(0);
    if (!sip::start(win))
        warn(L"SIP 引擎启动失败。");
    else if (!value(402).empty())
        login(false);
    SetTimer(win, 1, 70, nullptr);
    tick();
}
void shutdownPhone() {
    if (!saveNote() && !confirm(L"备注未保存，仍要退出？"))
        return;
    if (hotkeyId)
        UnregisterHotKey(win, hotkeyId);
    hotkeyId = 0;
    KillTimer(win, 1);
    Shell_NotifyIcon(NIM_DELETE, &tray);
    if (sip::started) {
        pjsua_call_hangup_all();
        if (sip::call != -1)
            finish(487);
        pjsua_destroy();
        sip::started = false;
    }
    DestroyWindow(win);
}
namespace updates {
// True from a manual check until the user closes the panel; results that
// arrive afterwards are discarded instead of re-opening the panel.
bool manual;
future<update::Result> worker;
update::Result result;
update::Install installer;
enum class Stage { idle, checking, available, downloading, ready };
Stage stage = Stage::idle;
wstring message;

// The panel hugs its text; the action button, when offered, keeps its place.
void say(const wstring &s) {
    SetDlgItemText(panel, 501, s.c_str());
    RECT r{0, 32, 164, 8};
    MapDialogRect(panel, &r);
    RECT text{0, 0, r.right, 0};
    HDC dc = GetDC(panel);
    auto old = SelectObject(dc, ui::small);
    DrawText(dc, s.c_str(), -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(panel, dc);
    int height = r.top + text.bottom + r.bottom;
    if (IsWindowVisible(GetDlgItem(panel, 502))) {
        RECT full{0, 105, 0, 0};
        MapDialogRect(panel, &full);
        height = full.top;
    }
    RECT outer{}, client{};
    GetWindowRect(panel, &outer);
    GetClientRect(panel, &client);
    int size = height + outer.bottom - outer.top - client.bottom;
    SetWindowPos(panel, nullptr, 0, outer.top + (outer.bottom - outer.top - size) / 2,
                 outer.right - outer.left, size, SWP_NOZORDER | SWP_NOACTIVATE);
}
void show() {
    if (!panel)
        panel = CreateDialog(GetModuleHandle(nullptr), MAKEINTRESOURCE(2), win, panelProc);
    SetDlgItemText(panel, 502, stage == Stage::ready ? L"安装并重启" : L"下载更新");
    ShowWindow(GetDlgItem(panel, 502), stage == Stage::available || stage == Stage::ready ? SW_SHOW : SW_HIDE);
    say(message);
    ShowWindow(panel, SW_SHOW);
    SetForegroundWindow(panel);
}
// Closing the panel drops a pending offer; a running check finishes silently.
void dismiss() {
    manual = false;
    if (stage == Stage::available || stage == Stage::ready) {
        result = {};
        stage = Stage::idle;
    }
}
// The action button downloads an offered release or installs a verified one.
void activate() {
    if (sip::call != -1 || (sip::started && pjsua_call_get_count() != 0))
        return say(L"当前有通话，请在挂机后重试。");
    if (stage == Stage::available) {
        try {
            worker = async(launch::async, update::download, result.version);
        } catch (const exception &) {
            return say(L"无法启动下载，请稍后重试。");
        }
        stage = Stage::downloading;
        manual = true;
        message = L"正在下载并校验更新…";
        ShowWindow(GetDlgItem(panel, 502), SW_HIDE);
        say(message);
    } else if (stage == Stage::ready) {
        if (!saveNote() || !installer.replace(result.data))
            return say(L"无法安装，请检查备注保存状态、目录权限和已有的 .new 或 .bak 文件。");
        shutdownPhone();
    }
}
void check() {
    if (sip::call != -1) return;
    manual = true;
    if (stage == Stage::idle) {
        stage = Stage::checking;
        message = L"正在检查更新…";
        try {
            worker = async(launch::async, update::check);
        } catch (const exception &) {
            stage = Stage::idle;
            message = L"无法启动检查，请稍后重试。";
        }
    }
    show();
}
void poll() {
    if (sip::call != -1) return;
    if (resume) {
        resume = false;
        show();
    }
    if (!worker.valid() || worker.wait_for(chrono::seconds(0)) != future_status::ready) return;
    try {
        result = worker.get();
    } catch (const exception &) {
        result = {};
        result.error = L"更新失败，请稍后重试。";
    }
    stage = Stage::idle;
    if (!result.error.empty()) {
        message = result.error;
        result = {};
    } else if (result.version.empty()) {
        message = wstring(L"已是最新版本 v") + update::current + L"。";
    } else if (result.data.empty()) {
        stage = Stage::available;
        message = wstring(L"发现新版本 v") + result.version + L"。当前版本 v" +
                  update::current + L"。\r\n从 GitHub 下载更新？";
    } else {
        stage = Stage::ready;
        message = L"v" + result.version + L" 校验通过。安装将重启 PlainSIP，请先保存设置。";
    }
    if (manual) {
        show();
    } else {
        result = {};
        stage = Stage::idle;
    }
}
} // namespace updates
INT_PTR closePanel(HWND h) {
    ShowWindow(h, SW_HIDE);
    if (h == updates::panel)
        updates::dismiss();
    return TRUE;
}
// Shared by the update and about panels: title drag, close button and links.
INT_PTR CALLBACK panelProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_INITDIALOG:
        for (HWND child = GetWindow(h, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SendMessage(child, WM_SETFONT, (WPARAM)ui::small, TRUE);
        return FALSE;
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (HIWORD(w) == STN_CLICKED && id >= 512 && id <= 514) {
            constexpr wchar_t project[] = L"https://github.com/mfreceiver/plainsip-win";
            auto path = id == 513 ? L"/blob/main/LICENSE" : id == 514 ? L"/blob/main/THIRD_PARTY.md" : L"";
            auto url = wstring(project) + path;
            if ((INT_PTR)ShellExecute(h, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
                MessageBox(h, L"无法打开链接，请手动访问项目主页。", L"PlainSIP", MB_ICONWARNING);
        }
        if (id == 502 && h == updates::panel)
            updates::activate();
        if (id == IDOK || id == IDCANCEL || id == 503)
            return closePanel(h);
        return TRUE;
    }
    case WM_CLOSE:
        return closePanel(h);
    case WM_SETCURSOR: {
        int id = GetDlgCtrlID((HWND)w);
        if (id >= 512 && id <= 514) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        RECT top{0, 0, 0, 27};
        MapDialogRect(h, &top);
        if (GET_Y_LPARAM(l) < top.bottom) {
            SendMessage(h, WM_NCLBUTTONDOWN, HTCAPTION, GetMessagePos());
            return TRUE;
        }
        return FALSE;
    }
    case WM_CTLCOLORDLG:
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w, ui::ink);
        SetBkColor((HDC)w, ui::white);
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_DRAWITEM:
        ui::draw(*(DRAWITEMSTRUCT *)l);
        return TRUE;
    }
    return FALSE;
}
void showAbout() {
    if (!aboutPanel) {
        aboutPanel = CreateDialog(GetModuleHandle(nullptr), MAKEINTRESOURCE(3), win, panelProc);
        SetDlgItemText(aboutPanel, 511, (wstring(L"版本 ") + update::current).c_str());
    }
    ShowWindow(aboutPanel, SW_SHOW);
    SetForegroundWindow(aboutPanel);
}
INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (taskbar && msg == taskbar) {
        addTray();
        return TRUE;
    }
    switch (msg) {
    case WM_INITDIALOG:
        win = h;
        restorePosition();
        SetWindowText(h, L"PlainSIP");
        init();
        return FALSE;
    case WM_EXITSIZEMOVE:
        savePosition();
        return FALSE;
    case WM_HOTKEY:
        if (hotkeyId && w == WPARAM(hotkeyId) && IsWindowEnabled(win) &&
            !(page == 3 && IsWindowVisible(win)) && !editing && sip::call == -1 && sip::status() == 200) {
            restore();
            dial(speedDial);
        }
        return TRUE;
    case WM_MEASUREITEM:
        if (w != 300)
            return FALSE;
        ((MEASUREITEMSTRUCT *)l)->itemHeight = MulDiv(56, GetDpiForWindow(h), 96);
        return TRUE;
    case WM_LBUTTONDOWN: {
        RECT top{0, 0, 0, 27};
        MapDialogRect(h, &top);
        if (GET_Y_LPARAM(l) < top.bottom) {
            SendMessage(h, WM_NCLBUTTONDOWN, HTCAPTION, GetMessagePos());
            return TRUE;
        }
        return FALSE;
    }
    case WM_CTLCOLORDLG:
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w, ui::ink);
        SetBkColor((HDC)w, ui::white);
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_DRAWITEM:
        if (w == 300)
            ui::drawRow(*(DRAWITEMSTRUCT *)l);
        else
            ui::draw(*(DRAWITEMSTRUCT *)l);
        return TRUE;
    case WM_SYSCOMMAND:
        // Win+Down and Show Desktop would otherwise leave a minimized tool window.
        if ((w & 0xfff0) == SC_MINIMIZE) {
            minimizeToTray();
            return TRUE;
        }
        return FALSE;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED)
            minimizeToTray();
        return FALSE;
    case WM_TIMER:
        if (w == 4) {
            if (ringing)
                ringOnce();
        } else if (w == 3) {
            if (!inTray)
                addTray();
        } else if (w == 2)
            saveNote();
        else {
            tick();
            updates::poll();
        }
        break;
    case WM_COMMAND:
        command(LOWORD(w), HIWORD(w));
        break;
    case sip::offered: {
        wstring caller;
        auto offer = sip::acceptOffer((int)l, w, caller);
        if (caller.empty())
            caller = unknownCaller;
        if (offer == sip::OfferResult::missed)
            addHistory(stamp(L"%m-%d %H:%M") + L"    未接来电\t" + caller + L"\t" + uniqueTime());
        if (offer == sip::OfferResult::ringing) {
            beginCall(caller, true);
            restore();
        }
        return TRUE;
    }
    case sip::confirmed:
        if (w && w == sip::currentToken)
            markConnected((ULONGLONG)l);
        return TRUE;
    case sip::ended:
        if (w && w == sip::currentToken)
            finish((int)l);
        break;
    case WM_CLOSE:
        if (inTray)
            ShowWindow(win, SW_HIDE);
        else
            shutdownPhone();
        break;
    case WM_ENDSESSION:
        if (w)
            shutdownPhone();
        break;
    case WM_DESTROY:
        savePosition();
        for (auto f : {ui::numberFont, ui::digits, ui::textFont, ui::small})
            DeleteObject(f);
        PostQuitMessage(0);
        break;
    case trayEvent:
        if (l == WM_LBUTTONUP)
            restore();
        if (l == WM_RBUTTONUP) {
            POINT pt;
            GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenu(m, MF_STRING, 1, L"打开 PlainSIP");
            AppendMenu(m, MF_STRING | (sip::call != -1 ? MF_GRAYED : 0), 3, L"设置");
            AppendMenu(m, MF_STRING | (sip::call != -1 ? MF_GRAYED : 0), 4, L"检查更新");
            AppendMenu(m, MF_SEPARATOR, 0, nullptr);
            AppendMenu(m, MF_STRING, 6, L"关于 PlainSIP");
            AppendMenu(m, MF_STRING, 2, L"退出");
            SetForegroundWindow(win);
            int choice = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
            DestroyMenu(m);
            if (choice == 1)
                restore();
            if (choice == 3)
                openSettings();
            if (choice == 4)
                updates::check();
            if (choice == 6)
                showAbout();
            if (choice == 2 && (sip::call == -1 || confirm(L"挂断并退出？")))
                shutdownPhone();
        }
        break;
    default:
        return FALSE;
    }
    return TRUE;
}
int WINAPI wWinMain(HINSTANCE app, HINSTANCE, PWSTR args, int) {
    HANDLE mutex = CreateMutex(nullptr, FALSE, L"Local\\PlainSIP.Windows.Single");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND prev = FindWindow(L"#32770", L"PlainSIP")) {
            ShowWindow(prev, SW_RESTORE);
            SetForegroundWindow(prev);
        }
        return 0;
    }
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        return 1;
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_HOTKEY_CLASS};
    if (!InitCommonControlsEx(&controls))
        return 1;
    if (!CreateDialog(app, MAKEINTRESOURCE(1), nullptr, dialog)) {
        MessageBox(nullptr, L"无法创建窗口。", L"PlainSIP", MB_ICONERROR);
        return 1;
    }
    if (!inTray || sip::account == -1 || wcscmp(args, L"/tray"))
        ShowWindow(win, SW_SHOW);
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        if (page == 2 && msg.hwnd == item(300) && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            historyAction(send(300, LB_GETCURSEL), GetKeyState(VK_CONTROL) < 0);
            continue;
        }
        if (page == 0 && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == item(100)) {
            if (IsWindowEnabled(item(122)))
                command(122, 0);
            continue;
        }
        if (page == 0 && !editing && connected && msg.message == WM_CHAR &&
            ((msg.wParam >= '0' && msg.wParam <= '9') || msg.wParam == '*' || msg.wParam == '#')) {
            if (!sip::tone((char)msg.wParam))
                warn(L"未能发送 DTMF。");
            continue;
        }
        auto owned = [&](HWND p) { return p && (msg.hwnd == p || IsChild(p, msg.hwnd)); };
        HWND panel = owned(updates::panel) ? updates::panel : owned(aboutPanel) ? aboutPanel : nullptr;
        if (panel && IsDialogMessage(panel, &msg)) continue;
        if (!IsDialogMessage(win, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    jobs.clear();
    if (SUCCEEDED(com))
        CoUninitialize();
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(mutex);
    if (updates::installer.ready) updates::installer.restart();
    return 0;
}
