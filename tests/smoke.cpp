// Isolated test build only. Use a disposable Windows profile or Wine prefix.
#define TEST_NULL_AUDIO
#define wWinMain realMain
#include "../app.cpp"
#undef wWinMain
#include <cstdio>

void CALLBACK step(HWND, UINT, UINT_PTR, DWORD) {
    static int phase = 0, attempts = 0;
    if (++attempts > 100) {
        printf("timeout phase=%d status=%d call=%d\n", phase, sip::status(), sip::call);
        exit(1);
    }
    switch (phase) {
    case 0:
        label(402, L"127.0.0.1");
        label(403, L"15070");
        label(406, L"1001");
        label(407, L"test");
        label(409, L"*8#");
        if (page || item(208) || !IsWindowVisible(item(122)) || IsWindowVisible(item(124)))
            exit(6);
        command(22, 0);
        if (!IsWindowVisible(item(300)))
            exit(8);
        command(20, 0);
        command(23, 0);
        if (!IsWindowVisible(item(402)))
            exit(9);
        login(true);
        if (split(load(L"Account", true), L'\n').at(3) != L"test")
            exit(7);
        break;
    case 1:
        if (sip::status() != 200)
            return;
        command(123, 0);
        break;
    case 2:
        if (!connected || sip::slot < 0)
            return;
        command(126, 0);
        if (sip::recorder < 0)
            exit(2);
        command(125, 0);
        if (!sip::muted || !sip::tone('5'))
            exit(3);
        break;
    case 3:
        printf("input=%u output=%u\n", ui::input, ui::output);
        if (ui::input || !ui::output || !IsWindowVisible(item(124)))
            exit(10);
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
        if (sip::recorder != -1 || split(history.at(0), L'\t').back() != L"*8#")
            exit(5);
        if (ui::input || ui::output || !IsWindowVisible(item(122)))
            exit(11);
        printf("smoke OK\n");
        shutdownPhone();
        return;
    }
    phase++;
}
int WINAPI wWinMain(HINSTANCE app, HINSTANCE prev, PWSTR args, int show) {
    RegDeleteTree(HKEY_CURRENT_USER, key);
    SetTimer(nullptr, 0, 300, step);
    return realMain(app, prev, args, show);
}
