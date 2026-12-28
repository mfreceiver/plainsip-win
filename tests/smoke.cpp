// Isolated test build only. Use a disposable Windows profile or Wine prefix.
#define TEST_NULL_AUDIO
#define wWinMain realMain
#include "../app.cpp"
#undef wWinMain
#include <cstdio>

bool notesOnly = false;
bool routed(int from, int to) {
    pjsua_conf_port_info info{};
    if (pjsua_conf_get_port_info(from, &info) != PJ_SUCCESS)
        exit(40);
    for (unsigned i = 0; i < info.listener_cnt; ++i)
        if (info.listeners[i] == to)
            return true;
    return false;
}
// The control socket makes each incoming scenario independent of timer timing.
SOCKET peer = INVALID_SOCKET;
void peerCommand(const char *text) {
    if (peer == INVALID_SOCKET) {
        peer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (peer == INVALID_SOCKET)
            exit(50);
        u_long nonblocking = 1;
        ioctlsocket(peer, FIONBIO, &nonblocking);
    }
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(15071);
    dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (sendto(peer, text, (int)strlen(text), 0, (sockaddr *)&dest, sizeof(dest)) < 0)
        exit(51);
}
bool peerEvent(const char *expected) {
    char buf[128];
    int n = recv(peer, buf, sizeof(buf) - 1, 0);
    if (n < 0) {
        if (WSAGetLastError() == WSAEWOULDBLOCK)
            return false;
        exit(52);
    }
    buf[n] = 0;
    if (strcmp(buf, expected)) {
        printf("unexpected PBX event: %s, expected %s\n", buf, expected);
        exit(53);
    }
    return true;
}
// Keep the UI from dispatching messages until the SIP worker has finished
// the exchange. This forces both races without relying on timer alignment.
void awaitPeer(const char *event) {
    auto deadline = GetTickCount64() + 4000;
    while (!peerEvent(event)) {
        if (GetTickCount64() >= deadline)
            exit(64);
        Sleep(5);
    }
}
bool incomingTests() {
    static int stage = 0;
    switch (stage) {
    case 0:
        if (sip::status() != 200) return false;
        ShowWindow(win, SW_HIDE);
        peerCommand("reject");
        break;
    case 1:
        if (!peerEvent("reject:180")) return false;
        break;
    case 2:
        if (!ringing || number != L"2001") return false;
        if (!IsWindowVisible(win) || !IsWindowVisible(item(130)) || !IsWindowVisible(item(124)))
            exit(54);
        if (sip::slot >= 0 || sip::recorder >= 0 || value(124) != L"拒接")
            exit(61);
        updates::check();
        if (updates::stage != updates::Stage::idle || IsWindowVisible(updates::panel))
            exit(79);
        updates::stage = updates::Stage::ready;
        updates::show();
        if (!IsWindowVisible(updates::panel)) exit(70);
        SendDlgItemMessage(updates::panel, 502, BM_CLICK, 0, 0);
        wchar_t status[128];
        GetDlgItemText(updates::panel, 501, status, 128);
        if (!wcsstr(status, L"通话") || updates::installer.ready) exit(71);
        SendMessage(updates::panel, WM_CLOSE, 0, 0);
        if (updates::stage != updates::Stage::idle || IsWindowVisible(updates::panel)) exit(72);
        peerCommand("waiting");
        break;
    case 3:
        if (!peerEvent("waiting:486")) return false;
        if (!ringing || number != L"2001") exit(65);
        send(124, BM_CLICK);
        break;
    case 4:
        if (!peerEvent("reject:486")) return false;
        break;
    case 5:
        if (sip::call != -1 || history.empty()) return false;
        if (history.front().find(L"已拒接") == wstring::npos ||
            split(history.front(), L'\t').at(1) != L"2001") exit(55);
        peerCommand("cancel");
        break;
    case 6:
        if (!peerEvent("cancel:180")) return false;
        break;
    case 7:
        if (!ringing || number != L"2002") return false;
        peerCommand("send-cancel");
        break;
    case 8:
        if (!peerEvent("cancel:487")) return false;
        break;
    case 9:
        if (sip::call != -1 || history.size() < 2) return false;
        if (history.front().find(L"未接来电") == wstring::npos ||
            split(history.front(), L'\t').at(1) != L"2002") exit(56);
        peerCommand("answer");
        break;
    case 10:
        if (!peerEvent("answer:180")) return false;
        break;
    case 11:
        if (!ringing || number != L"2003") return false;
        send(130, BM_CLICK);
        break;
    case 12:
        if (!peerEvent("answer:200")) return false;
        break;
    case 13:
        if (!connected || sip::slot < 0) return false;
        if (ringing || !routed(0, sip::slot) || !routed(sip::slot, 0)) exit(57);
        if ((sip::recorder >= 0) != automatic)
            exit(62);
        command(127, 0);
        send(128, EM_REPLACESEL, TRUE, (LPARAM)L"来电备注");
        command(127, 0);
        peerCommand("busy");
        break;
    case 14:
        if (!peerEvent("busy:486")) return false;
        if (!connected || number != L"2003" || history.size() != 2) exit(58);
        peerCommand("replace");
        break;
    case 15:
        if (!peerEvent("replace:486")) return false;
        if (!connected || number != L"2003") exit(66);
        peerCommand("bye");
        break;
    case 16:
        if (!peerEvent("answer:bye")) return false;
        break;
    case 17:
        if (sip::call != -1 || history.size() < 3 || !jobs.empty()) return false;
        if (history.front().find(L"来电通话") == wstring::npos ||
            split(history.front(), L'\t').at(1) != L"2003") exit(59);
        if (audioFor(history.front()).empty() != notesOnly || noteFor(history.front()).empty() ||
            !loadHistory() || history.size() != 3)
            exit(63);
        peerCommand("early");
        awaitPeer("early:487");
        break;
    case 18:
        if (history.size() != 4 || ringing || sip::call != -1 ||
            history.front().find(L"未接来电\t2006") == wstring::npos) exit(67);
        peerCommand("short");
        break;
    case 19:
        if (!peerEvent("short:180")) return false;
        send(130, BM_CLICK);
        awaitPeer("short:200");
        peerCommand("end-short");
        awaitPeer("short:bye");
        break;
    case 20:
        if (history.size() != 5 || sip::call != -1 ||
            history.front().find(L"来电通话") == wstring::npos ||
            split(history.front(), L'\t').at(1) != L"2007") exit(68);
        if (!saveHistory({}) || !loadHistory() || !history.empty()) exit(60);
        refreshHistory();
        closesocket(peer);
        return true;
    }
    ++stage;
    return false;
}
void CALLBACK step(HWND, UINT, UINT_PTR, DWORD) {
    static bool sawDot = false, sawGap = false;
    static int phase = 0, attempts = 0;
    if (++attempts > 180) {
        printf("timeout phase=%d status=%d call=%d\n", phase, sip::status(), sip::call);
        exit(1);
    }
    if (connected && phase >= 2 && phase <= 6) {
        sawDot |= ui::recordingDot;
        sawGap |= !ui::recordingDot;
    }
    switch (phase) {
    case 0: {
        RECT r;
        if (!GetWindowRect(win, &r) || r.left != 32 || r.top != 48)
            exit(41);
        SetWindowPos(win, nullptr, 60, 70, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SendMessage(win, WM_EXITSIZEMOVE, 0, 0);
        SetWindowPos(win, nullptr, 10, 10, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        restorePosition();
        if (!GetWindowRect(win, &r) || r.left != 60 || r.top != 70)
            exit(42);
        POINT missing{-30000, -30000};
        RegSetKeyValue(HKEY_CURRENT_USER, key, L"WindowPosition", REG_BINARY, &missing, sizeof(missing));
        restorePosition();
        GetWindowRect(win, &r);
        if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL))
            exit(43);
        // No taskbar button: the window is a tool window and every minimize hides it.
        if (!(GetWindowLong(win, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) || !IsWindowVisible(win))
            exit(73);
        command(25, 0);
        if (IsWindowVisible(win))
            exit(74);
        restore();
        SendMessage(win, WM_SYSCOMMAND, SC_MINIMIZE, 0);
        if (IsWindowVisible(win) || IsIconic(win))
            exit(74);
        restore();
        ShowWindow(win, SW_MINIMIZE);
        if (IsWindowVisible(win))
            exit(74);
        restore();
        if (!IsWindowVisible(win) || IsIconic(win) || GetWindowLong(win, GWL_EXSTYLE) & WS_EX_APPWINDOW)
            exit(75);
        // Updates are checked on request only: a result is shown while the panel
        // is open and discarded once the user has closed it.
        auto found = [] { update::Result r; r.version = L"9.9.9"; return r; };
        updates::worker = async(launch::async, found);
        updates::worker.wait();
        updates::stage = updates::Stage::checking;
        updates::manual = true;
        updates::poll();
        wchar_t status[128];
        GetDlgItemText(updates::panel, 501, status, 128);
        RECT offered{}, plain{};
        GetClientRect(updates::panel, &offered);
        if (updates::stage != updates::Stage::available || !IsWindowVisible(updates::panel) ||
            !wcsstr(status, L"9.9.9") || !IsWindowVisible(GetDlgItem(updates::panel, 502)))
            exit(76);
        SendDlgItemMessage(updates::panel, 503, BM_CLICK, 0, 0);
        if (updates::stage != updates::Stage::idle || IsWindowVisible(updates::panel) || updates::manual)
            exit(77);
        updates::worker = async(launch::async, found);
        updates::worker.wait();
        updates::stage = updates::Stage::checking;
        updates::poll();
        if (updates::stage != updates::Stage::idle || IsWindowVisible(updates::panel))
            exit(78);
        // Without an action the panel shrinks to its message; Esc closes it.
        updates::message = L"已是最新版本。";
        updates::show();
        GetClientRect(updates::panel, &plain);
        if (IsWindowVisible(GetDlgItem(updates::panel, 502)) || plain.bottom >= offered.bottom)
            exit(80);
        SendMessage(updates::panel, WM_COMMAND, IDCANCEL, 0);
        if (IsWindowVisible(updates::panel))
            exit(81);
        showAbout();
        wchar_t version[64];
        GetDlgItemText(aboutPanel, 511, version, 64);
        if (!IsWindowVisible(aboutPanel) || !wcsstr(version, update::current) ||
            !IsWindowVisible(GetDlgItem(aboutPanel, 512)))
            exit(82);
        SendDlgItemMessage(aboutPanel, 503, BM_CLICK, 0, 0);
        if (IsWindowVisible(aboutPanel))
            exit(83);
        if (page || item(208) || !IsWindowVisible(item(122)) || IsWindowVisible(item(124)))
            exit(6);
        if (!historyReadable || history != vector<wstring>{L"旧记录\t1001"} ||
            !load(L"History").empty() || !exists(recentsPath))
            exit(23);
        if (!saveHistory({}) || !loadHistory() || !history.empty())
            exit(24);
        SYSTEMTIME fixed = {2026, 12, 0, 27, 10, 11, 12, 123};
        auto missed = uniqueTime(fixed);
        history.push_back(L"未接来电\t2006\t" + missed);
        if (uniqueTime(fixed) == missed) exit(69);
        history.clear();
        refreshHistory();
        command(22, 0);
        if (!IsWindowVisible(item(303)))
            exit(8);
        command(20, 0);
        if (item(23) || item(12) || !value(102).empty())
            exit(28);
        openSettings();
        if (!IsWindowVisible(item(402)) || automatic)
            exit(9);
        send(410, BM_CLICK);
        DWORD bytes = 0;
        if (RegGetValue(HKEY_CURRENT_USER, runKey, L"PlainSIP", RRF_RT_REG_SZ, nullptr, nullptr, &bytes))
            exit(29);
        send(410, BM_CLICK);
        send(414, BM_CLICK);
        if (notesOnly)
            send(414, BM_CLICK);
        if (!load(L"Account", true).empty() || sip::account != -1)
            exit(30);
        label(402, L"127.0.0.1");
        label(403, L"15070");
        label(406, L"1001");
        label(407, L"test");
        if (!save(L"Pickup", L".1002", true))
            exit(40);
        loadSpeedDial();
        if (speedDial != L"1002" || speedKey)
            exit(41);
        label(409, L"*8#");
        command(412, 0);
        if (speedDial != L"1002" || page != 3 || !IsWindowEnabled(item(415)))
            exit(31);
        if (automatic == notesOnly || load(L"Automatic") != (automatic ? L"1" : L"0"))
            exit(13);
        if (split(load(L"Account", true), L'\n').at(3) != L"test")
            exit(7);
        break;
    }
    case 1: {
        if (!incomingTests())
            return;
        openSettings();
        label(402, L"");
        WORD chord = MAKEWORD(VK_F8, HOTKEYF_CONTROL | HOTKEYF_ALT);
        send(416, HKM_SETHOTKEY, chord);
        command(415, 0);
        if (!hotkeyId || speedKey != chord)
            exit(35);
        SendMessage(win, WM_HOTKEY, hotkeyId, 0);
        if (sip::call != -1)
            exit(36);
        command(418, 0);
        command(415, 0);
        if (hotkeyId || speedKey || !IsWindowEnabled(item(123)))
            exit(37);
        SetFocus(item(416));
        send(416, WM_KEYDOWN, VK_F8);
        send(416, WM_KEYUP, VK_F8);
        if (!IsWindowEnabled(item(415)) || !send(416, HKM_GETHOTKEY))
            exit(42);
        send(416, HKM_SETHOTKEY, chord);
        if (!IsWindowEnabled(item(415)))
            exit(38);
        command(415, 0);
        if (IsWindowEnabled(item(415)) || speedDial != L"*8#")
            exit(32);
        UnregisterHotKey(win, hotkeyId);
        hotkeyId = speedKey = 0;
        speedDial.clear();
        loadSpeedDial();
        if (!hotkeyId || speedKey != chord || speedDial != L"*8#")
            exit(39);
        label(409, L"123");
        command(20, 0);
        if (value(409) != L"*8#" || value(402) != L"127.0.0.1" || sip::status() != 200)
            exit(33);
        if (notesOnly)
            command(123, 0);
        else {
            ShowWindow(win, SW_HIDE);
            keybd_event(VK_CONTROL, 0, 0, 0);
            keybd_event(VK_MENU, 0, 0, 0);
            keybd_event(VK_F8, 0, 0, 0);
            keybd_event(VK_F8, 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
        }
        break;
    }
    case 2:
        if (!connected || sip::slot < 0)
            return;
        openSettings();
        if (page != 0 || !IsWindowVisible(win))
            exit(34);
        if ((sip::recorder >= 0) != automatic)
            exit(2);
        if (item(125) || item(126) || !IsWindowVisible(item(127)))
            exit(14);
        send(103, BM_CLICK);
        if (!sip::muted || !sip::tone('5'))
            exit(3);
        break;
    case 3:
        printf("input=%u output=%u\n", ui::input, ui::output);
        if (ui::input || !ui::output || !IsWindowVisible(item(124)))
            exit(10);
        {
            RECT left, right;
            GetWindowRect(item(124), &left);
            GetWindowRect(item(127), &right);
            if (left.right >= right.left || left.right - left.left != right.right - right.left)
                exit(47);
        }
        command(127, 0);
        if (!editing || !IsWindowVisible(item(128)))
            exit(15);
        send(128, EM_REPLACESEL, TRUE, (LPARAM)L"测试备注 1001 #*");
        if (!dirty)
            exit(20);
        command(127, 0);
        if (editing || dirty || !exists(basePath(callId) + L".txt"))
            exit(21);
        command(127, 0);
        send(128, EM_SETSEL, 0, -1);
        send(128, EM_REPLACESEL, TRUE, (LPARAM)L"通话备注 1001 #*\r\n第二行");
        send(104, BM_CLICK);
        if (!sip::muted || !sip::speakerMuted || ui::output)
            exit(4);
        send(103, BM_CLICK);
        break;
    case 4:
        if (sip::muted || !routed(0, sip::slot) || routed(sip::slot, 0) || ui::output)
            exit(44);
        if (!notesOnly && !routed(sip::slot, pjsua_recorder_get_conf_port(sip::recorder)))
            exit(45);
        send(104, BM_CLICK);
        break;
    case 5:
        if (sip::speakerMuted || !routed(sip::slot, 0) || !ui::output)
            exit(46);
        send(104, BM_CLICK);
        send(103, BM_CLICK);
        break;
    case 6:
        if (sawDot != automatic || !sawGap)
            exit(48);
        command(124, 0);
        break;
    case 7:
        if (sip::call != -1)
            return;
        if (sip::recorder != -1 || split(history.at(0), L'\t').at(1) != L"*8#")
            exit(5);
        if (ui::recordingDot || sip::muted || sip::speakerMuted || ui::input || ui::output || !IsWindowVisible(item(122)))
            exit(11);
        if (!value(100).empty())
            exit(16);
        if (!jobs.empty())
            return;
        auto row = history.at(0);
        history.clear();
        if (!loadHistory() || history != vector<wstring>{row} || !load(L"History").empty())
            exit(25);
        auto file = audioFor(history.front());
        if (noteFor(row) != basePath(callId) + L".txt" || dirty || editing || file.empty() != notesOnly)
            exit(17);
        printf("recording %s\n", sip::utf8(file).c_str());
        if (!notesOnly && file != basePath(callId) + L".m4a")
            exit(18);
        if (!audioFor(L"old\t1001").empty() || !noteFor(L"old\t1001").empty())
            exit(22);
        command(22, 0);
        if (!IsWindowVisible(item(300)))
            exit(19);
        printf("smoke OK\n");
        shutdownPhone();
        return;
    }
    phase++;
}
int WINAPI wWinMain(HINSTANCE app, HINSTANCE prev, PWSTR args, int show) {
    notesOnly = !wcscmp(args, L"/notes");
    RegDeleteTree(HKEY_CURRENT_USER, key);
    POINT pos{32, 48};
    RegSetKeyValue(HKEY_CURRENT_USER, key, L"WindowPosition", REG_BINARY, &pos, sizeof(pos));
    wchar_t path[MAX_PATH];
    if (GetModuleFileName(nullptr, path, MAX_PATH) >= MAX_PATH)
        return 26;
    auto file = wstring(path).substr(0, wstring(path).find_last_of(L'\\') + 1) + L"Recents.txt";
    if (exists(file) || !save(L"History", L"旧记录\t1001\n"))
        return 27;
    SetTimer(nullptr, 0, 300, step);
    return realMain(app, prev, args, show);
}
