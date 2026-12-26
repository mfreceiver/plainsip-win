#include "../phone.h"
#include <cassert>
using namespace phone;
int main() {
    assert(validAccount(L"pbx.lan", L"5060", L"1001"));
    assert(validAccount(L"10.1.1.1", L"65535", L"desk-1"));
    for (auto port : {L"0", L"65536", L"-1", L"5060;foo"})
        assert(!validAccount(L"pbx", port, L"1"));
    for (auto host : {L"@pbx", L"a..b", L".local", L"pbx:5060", L"pbx;lr"})
        assert(!validAccount(host, L"5060", L"1"));
    for (auto s : {L"*8", L"##", L"*21*1001#", L"+123", L"001"})
        assert(validDial(s));
    for (auto s : {L"", L"+", L"100@pbx", L"1\n", L"12;lr", L"1+2"})
        assert(!validDial(s));
    assert(uri(L"*8##", L"pbx:5060") == L"sip:*8%23%23@pbx:5060;transport=udp");
}
