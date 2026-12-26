#include <winsock2.h>
#include <windows.h>
#include <shlobj.h>
#include <vector>
#include "sip.h"
#include <sstream>
#include <ctime>
using namespace std;

HWND win;
NOTIFYICONDATA tray{};
constexpr UINT trayEvent = WM_APP + 2;
#ifdef TEST_NULL_AUDIO
const wchar_t *key = L"Software\\PlainSIPTest", *runKey = L"Software\\PlainSIPTest\\Run";
#else
const wchar_t *key = L"Software\\PlainSIP",
              *runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#endif
wstring pickup, folder, number, result;
vector<wstring> history;
bool connected = false, inTray = false;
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
void persist(const wchar_t *name, const vector<wstring> &rows) {
    wstring all;
    for (auto &row : rows)
        all += row + L"\n";
    if (!save(name, all))
        warn(L"本地保存失败。");
}
void startAtLogin(bool enabled) {
    if (enabled) {
        wchar_t path[MAX_PATH];
        if (GetModuleFileName(nullptr, path, MAX_PATH) >= MAX_PATH)
            return warn(L"程序路径过长。");
        wstring cmd = L"\"" + wstring(path) + L"\" /tray";
        if (RegSetKeyValue(HKEY_CURRENT_USER, runKey, L"PlainSIP", REG_SZ, cmd.c_str(),
                           (cmd.size() + 1) * 2))
            warn(L"无法设置开机自启。");
    } else {
        auto rc = RegDeleteKeyValue(HKEY_CURRENT_USER, runKey, L"PlainSIP");
        if (rc && rc != ERROR_FILE_NOT_FOUND)
            warn(L"无法关闭开机自启。");
    }
}
#include "ui.h"
void showActions() {
    bool active = sip::call != -1;
    for (int id = 122; id <= 126; id++) {
        bool visible = page == 0 && (id >= 124) == active;
        if (bool(GetWindowLong(item(id), GWL_STYLE) & WS_VISIBLE) != visible)
            ShowWindow(item(id), visible ? SW_SHOW : SW_HIDE);
    }
}
void showPage(int next) {
    page = next;
    ShowWindow(item(20), page ? SW_SHOW : SW_HIDE);
    for (int id : {22, 23})
        ShowWindow(item(id), page ? SW_HIDE : SW_SHOW);
    for (int group : {0, 2, 3})
        for (int id = 100 * (group + 1); id < 100 * (group + 1) + 30; id++)
            if (auto h = item(id))
                ShowWindow(h, group == page ? SW_SHOW : SW_HIDE);
    showActions();
    SetFocus(item(page == 0 ? 100 : page == 2 ? 300 : 402));
}
void login(bool update) {
    auto host = value(402), port = value(403), user = value(406), pass = value(407), code = value(409);
    if (!phone::validAccount(host, port, user) || (!code.empty() && !phone::validDial(code)))
        return warn(L"请检查地址、端口、用户名及抢接码。");
    if (update) {
        if (!save(L"Account", host + L"\n" + port + L"\n" + user + L"\n" + pass + L"\n" + code + L"\n.",
                  true))
            return warn(L"无法加密保存账号。");
        startAtLogin(IsDlgButtonChecked(win, 410) == BST_CHECKED);
    }
    pickup = code;
    if (!sip::login(host + L":" + port, user, pass))
        return warn(L"无法创建 SIP 账号。");
    showPage(0);
}
void refreshHistory() {
    send(300, LB_RESETCONTENT);
    HDC dc = GetDC(item(300));
    auto old = SelectObject(dc, ui::small);
    int width = 0;
    for (auto row : history) {
        replace(row.begin(), row.end(), L'\t', L' ');
        send(300, LB_ADDSTRING, 0, (LPARAM)row.c_str());
        SIZE size{};
        GetTextExtentPoint32(dc, row.c_str(), int(row.size()), &size);
        width = max(width, int(size.cx) + 8);
    }
    SelectObject(dc, old);
    ReleaseDC(item(300), dc);
    send(300, LB_SETHORIZONTALEXTENT, width);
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
void tick() {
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
    for (int id : {122, 123, 301})
        EnableWindow(item(id), ready);
    EnableWindow(item(413), !active && sip::account != -1);
    EnableWindow(item(412), !active && sip::started);
    EnableWindow(item(124), active);
    EnableWindow(item(101), !active);
    if (bool(GetWindowLong(item(100), GWL_STYLE) & ES_READONLY) != active)
        send(100, EM_SETREADONLY, active);
    if (active) {
        pjsua_call_info info;
        if (pjsua_call_get_info(sip::call, &info) == PJ_SUCCESS) {
            if (!sip::mediaState(info)) {
                result = L"音频或录音连接失败，已挂断";
                pjsua_call_hangup(sip::call, 0, nullptr, nullptr);
                label(102, result);
                return;
            }
            if (info.state == PJSIP_INV_STATE_CONFIRMED) {
                if (!connected) {
                    connected = true;
                    since = GetTickCount64();
                }
                result = (sip::slot < 0 ? L"等待音频  " : L"通话中  ") + duration();
            } else if (info.state == PJSIP_INV_STATE_EARLY)
                result = L"正在振铃…";
        }
    }
    wstring hint = !result.empty() ? result : code < 0 ? L"请在设置中注册分机" : L"输入分机号或功能码";
    if (hint != value(102))
        label(102, hint);
    ui::updateMeters();
    EnableWindow(item(125), connected && sip::slot >= 0);
    EnableWindow(item(126), connected && (sip::slot >= 0 || sip::recorder != -1));
    if (auto caption = sip::muted ? L"取消静音" : L"静音"; value(125) != caption)
        label(125, caption);
    if (auto caption = sip::recorder != -1 ? L"停止录音" : L"录音"; value(126) != caption)
        label(126, caption);
}
void dial(wstring dest) {
    if (sip::call != -1)
        return;
    if (!phone::validDial(dest))
        return warn(L"请输入有效号码或功能码。");
    if (!sip::dial(dest))
        return warn(L"呼叫失败，请检查注册和音频设备。");
    number = dest;
    result = L"正在呼叫…";
    label(100, dest);
    showPage(0);
    tick();
}
void finish(int code) {
    result = connected ? L"通话结束  " + duration() : L"未接通  " + to_wstring(code);
    sip::reset();
    connected = false;
    history.insert(history.begin(), stamp(L"%m-%d %H:%M") + L"    " + result + L"    \t" + number);
    if (history.size() > 200)
        history.resize(200);
    persist(L"History", history);
    refreshHistory();
    tick();
}
void command(int id, int event) {
    if (id == 20 || id == 22 || id == 23)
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
    case 100:
        if (event == EN_CHANGE && sip::call == -1)
            result.clear();
        break;
    case IDOK:
        if (page == 0 && IsWindowEnabled(item(122)))
            dial(value(100));
        break;
    case IDCANCEL:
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
        if (pickup.empty()) {
            showPage(3);
            SetFocus(item(409));
            warn(L"请先填写交换机抢接码并保存。");
        } else
            dial(pickup);
        break;
    case 124:
        if (sip::call != -1)
            pjsua_call_hangup(sip::call, 0, nullptr, nullptr);
        break;
    case 125:
        if (!sip::mute())
            warn(L"静音切换失败。");
        break;
    case 126:
        if (sip::recorder != -1)
            sip::stopRecording();
        else if (folder.empty() || !sip::record(folder + stamp(L"\\%Y%m%d-%H%M%S-") +
                                                to_wstring(GetTickCount64()) + L".wav"))
            warn(L"无法创建录音文件。");
        break;
    case 304:
        if (!folder.empty())
            ShellExecute(win, L"open", folder.c_str(), nullptr, nullptr, SW_SHOW);
        break;
    case 300:
        if (event != LBN_DBLCLK)
            break;
        [[fallthrough]];
    case 301: {
        int i = send(300, LB_GETCURSEL);
        if (i >= 0)
            dial(split(history[i], L'\t').back());
        break;
    }
    case 302:
        if (confirm(L"清空通话记录？录音文件将保留。")) {
            history.clear();
            persist(L"History", history);
            refreshHistory();
        }
        break;
    case 412:
        login(true);
        break;
    case 413:
        sip::logout();
        break;
    }
}
void restore() {
    ShowWindow(win, SW_RESTORE);
    SetForegroundWindow(win);
}
void addTray() {
    inTray = Shell_NotifyIcon(NIM_ADD, &tray);
    if (!inTray)
        restore();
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
    for (int id : {100, 406, 409})
        send(id, EM_SETLIMITTEXT, 64);
    send(403, EM_SETLIMITTEXT, 5);
    send(402, EM_SETLIMITTEXT, 253);
    send(407, EM_SETLIMITTEXT, 256);
    label(403, L"5060");
    DWORD bytes = 0;
    if (!RegGetValue(HKEY_CURRENT_USER, runKey, L"PlainSIP", RRF_RT_REG_SZ, nullptr, nullptr, &bytes))
        CheckDlgButton(win, 410, BST_CHECKED);
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPath(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path))) {
        folder = wstring(path) + L"\\PlainSIP\\Recordings";
        int rc = SHCreateDirectoryEx(win, folder.c_str(), nullptr);
        if (rc && rc != ERROR_ALREADY_EXISTS)
            folder.clear();
    }
    history = split(load(L"History"), L'\n');
    refreshHistory();
    showPage(0);
    if (!sip::start(win))
        warn(L"SIP 引擎启动失败。");
    else {
        auto p = split(load(L"Account", true), L'\n');
        if (p.size() == 6) {
            int fields[] = {402, 403, 406, 407, 409};
            for (int i = 0; i < 5; i++)
                label(fields[i], p[i]);
            login(false);
        }
    }
    SetTimer(win, 1, 70, nullptr);
    tick();
}
void shutdownPhone() {
    KillTimer(win, 1);
    Shell_NotifyIcon(NIM_DELETE, &tray);
    if (sip::started) {
        pjsua_call_hangup_all();
        sip::reset();
        pjsua_destroy();
        sip::started = false;
    }
    DestroyWindow(win);
}
INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (taskbar && msg == taskbar) {
        addTray();
        return TRUE;
    }
    switch (msg) {
    case WM_INITDIALOG:
        win = h;
        init();
        return FALSE;
    case WM_CTLCOLORDLG:
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w, GetDlgCtrlID((HWND)l) == 102 ? ui::soft : ui::ink);
        SetBkColor((HDC)w, ui::white);
        return (INT_PTR)GetStockObject(WHITE_BRUSH);
    case WM_DRAWITEM:
        ui::draw(*(DRAWITEMSTRUCT *)l);
        return TRUE;
    case WM_TIMER:
        tick();
        break;
    case WM_COMMAND:
        command(LOWORD(w), HIWORD(w));
        break;
    case sip::ended:
        if (sip::call == (int)w)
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
            AppendMenu(m, MF_STRING, 2, L"退出");
            SetForegroundWindow(win);
            int choice = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
            DestroyMenu(m);
            if (choice == 1)
                restore();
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
    if (!CreateDialog(app, MAKEINTRESOURCE(1), nullptr, dialog)) {
        MessageBox(nullptr, L"无法创建窗口。", L"PlainSIP", MB_ICONERROR);
        return 1;
    }
    if (!inTray || sip::account == -1 || wcscmp(args, L"/tray"))
        ShowWindow(win, SW_SHOW);
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        if (page == 0 && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == item(100)) {
            if (IsWindowEnabled(item(122)))
                command(122, 0);
            continue;
        }
        if (page == 0 && connected && msg.message == WM_CHAR &&
            ((msg.wParam >= '0' && msg.wParam <= '9') || msg.wParam == '*' || msg.wParam == '#')) {
            if (!sip::tone((char)msg.wParam))
                warn(L"未能发送 DTMF。");
            continue;
        }
        if (!IsDialogMessage(win, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(mutex);
    return 0;
}
