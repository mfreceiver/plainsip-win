// Run a disposable copy in an empty directory. This test renames its own executable.
#include "../update.h"
#include <cassert>
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
    using namespace update;
    Version a{}, b{};
    assert(parse(L"0.10.0", a) && parse(L"0.9.99", b) && a > b);
    for (auto bad : {L"1.2", L"1.2.3-rc1", L"1.02.3", L"65536.0.0", L"1.2.3/", L"1..3"})
        assert(!parse(bad, a));
    string sums = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  PlainSIP.exe\n";
    assert(verify("abc", sums));
    assert(!verify("abd", sums) && !verify("abc", sums + sums));
    if (argc == 2 && !wcscmp(argv[1], L"/network")) {
        wstring tag;
        string body;
        if (!get(wstring(releases) + L"latest", body, 0, &tag) || !parse(tag, a)) {
            printf("check failed %lu\n", GetLastError());
            return 1;
        }
        auto r = download(tag);
        printf("tag %ls download %zu bytes\n", tag.c_str(), r.data.size());
        return !r.error.empty();
    }
    wchar_t eventName[100];
    if (GetEnvironmentVariable(L"PLAINSIP_TEST_CHILD", eventName, 100)) {
        HANDLE done = OpenEvent(EVENT_MODIFY_STATE, FALSE, eventName);
        assert(done && SetEvent(done));
        CloseHandle(done);
        return 0;
    }
    Install install;
    assert(install.replace("test"));
    assert(!install.launch());
    assert(MoveFileEx(install.backup.c_str(), install.path.c_str(), MOVEFILE_REPLACE_EXISTING));
    FILE *source = _wfopen(install.path.c_str(), L"rb");
    assert(source);
    string image;
    for (int c; (c = fgetc(source)) != EOF;) image += char(c);
    fclose(source);
    swprintf(eventName, 100, L"PlainSIP-test-%lu", GetCurrentProcessId());
    HANDLE done = CreateEvent(nullptr, TRUE, FALSE, eventName);
    assert(done && SetEnvironmentVariable(L"PLAINSIP_TEST_CHILD", eventName));
    assert(install.replace(image) && install.launch());
    assert(WaitForSingleObject(done, 10000) == WAIT_OBJECT_0);
    CloseHandle(done);
    puts("update OK");
    return 0;
}
