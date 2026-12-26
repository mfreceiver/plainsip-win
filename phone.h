#pragma once
#include <string>
#include <algorithm>

namespace phone {
using std::wstring;
inline bool validDial(const wstring &s) {
    return !s.empty() && s.size() <= 64 &&
           s.find_first_not_of(L"0123456789*#", s[0] == L'+' ? 1 : 0) == wstring::npos &&
           (s[0] != L'+' || s.size() > 1);
}
inline bool validAccount(const wstring &host, const wstring &port, const wstring &user) {
    const wstring alpha = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if (host.empty() || host.size() > 253 || host.find_first_not_of(alpha + L".-") != wstring::npos ||
        user.empty() || user.size() > 64 || user.find_first_not_of(alpha + L"._-") != wstring::npos ||
        port.empty() || port.size() > 5 || port.find_first_not_of(L"0123456789") != wstring::npos)
        return false;
    for (size_t i = 0; i < host.size();) {
        auto end = std::min(host.find(L'.', i), host.size());
        if (end == i || end - i > 63 || host[i] == '-' || host[end - 1] == '-')
            return false;
        i = end + 1;
    }
    return host.back() != L'.' && std::stoi(port) > 0 && std::stoi(port) <= 65535;
}
inline wstring uri(wstring number, const wstring &remote) {
    for (size_t at = 0; (at = number.find(L'#', at)) != wstring::npos; at += 3)
        number.replace(at, 1, L"%23");
    return L"sip:" + number + L"@" + remote + L";transport=udp";
}
} // namespace phone
