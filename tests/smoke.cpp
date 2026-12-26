// Isolated test build only. Use a disposable Windows profile or Wine prefix.
#define TEST_NULL_AUDIO
#define wWinMain realMain
#include "../app.cpp"
#undef wWinMain
#include <cstdio>

bool notesOnly = false, manual = false;
void CALLBACK step(HWND, UINT, UINT_PTR, DWORD) {
    static int phase = 0, attempts = 0;
    if (++attempts > 100) {
        printf("timeout phase=%d status=%d call=%d\n", phase, sip::status(), sip::call);
        exit(1);
    }
    switch (phase) {
    case 0: {
        if (page || item(208) || !IsWindowVisible(item(122)) || IsWindowVisible(item(124)))
            exit(6);
        if (!historyReadable || history != vector<wstring>{L"旧记录\t1001"} ||
            !load(L"History").empty() || !exists(recentsPath))
            exit(23);
        if (!saveHistory({}) || !loadHistory() || !history.empty())
            exit(24);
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
        if (notesOnly || manual)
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
        if (automatic == (notesOnly || manual) || load(L"Automatic") != (automatic ? L"1" : L"0"))
            exit(13);
        if (split(load(L"Account", true), L'\n').at(3) != L"test")
            exit(7);
        break;
    }
    case 1: {
        if (sip::status() != 200)
            return;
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
        if (manual || notesOnly)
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
        if (manual)
            command(126, 0);
        command(125, 0);
        if (!sip::muted || !sip::tone('5'))
            exit(3);
        break;
    case 3:
        printf("input=%u output=%u\n", ui::input, ui::output);
        if (ui::input || !ui::output || !IsWindowVisible(item(124)))
            exit(10);
        if (!notesOnly) {
            command(126, 0);
            tick();
            if (sip::recorder < 0 || IsWindowEnabled(item(126)))
                exit(14);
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
        command(125, 0);
        if (sip::muted)
            exit(4);
        break;
    case 6:
        command(124, 0);
        break;
    case 7:
        if (sip::call != -1)
            return;
        if (sip::recorder != -1 || split(history.at(0), L'\t').at(1) != L"*8#")
            exit(5);
        if (ui::input || ui::output || !IsWindowVisible(item(122)))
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
    manual = !wcscmp(args, L"/manual");
    RegDeleteTree(HKEY_CURRENT_USER, key);
    wchar_t path[MAX_PATH];
    if (GetModuleFileName(nullptr, path, MAX_PATH) >= MAX_PATH)
        return 26;
    auto file = wstring(path).substr(0, wstring(path).find_last_of(L'\\') + 1) + L"Recents.txt";
    if (exists(file) || !save(L"History", L"旧记录\t1001\n"))
        return 27;
    SetTimer(nullptr, 0, 300, step);
    return realMain(app, prev, args, show);
}
