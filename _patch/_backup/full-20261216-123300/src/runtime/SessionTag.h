#pragma once

#include <windows.h>
#include <cstddef>
#include <cwchar>

inline const wchar_t* SessionTag() {
    static const wchar_t* const session = [] {
        static wchar_t tag[9]{};
        const auto pid = GetCurrentProcessId();
        const auto value = ((GetTickCount64() ^ (pid * 0x9E3779B1ull)) *
                            0x2545F4914F6CDD1Dull) & 0xFFFFFFFFull;
        swprintf_s(tag, L"%08llx", value);
        return tag;
    }();
    return session;
}

inline void SessionName(wchar_t* out, std::size_t cap, const wchar_t* prefix,
                        const wchar_t* ext) {
    swprintf_s(out, cap, L"%s%s%s", prefix, SessionTag(), ext);
}
