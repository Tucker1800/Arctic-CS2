#pragma once
#include "XorStr.hpp"

// Module names a signature scan keys on. Each is decrypted once into a zero-filled
// buffer, so the plaintext never sits in .rdata.
namespace arctic::names {
template <std::size_t N, wchar_t K>
inline const wchar_t* Lazy(const XorWArr<N, K>& src) {
    static wchar_t buf[N];
    if (!buf[0]) Dec(src, buf);
    return buf;
}
inline const wchar_t* ClientDll() { static constexpr XorWArr<11, 'q'> k{ L"client.dll" }; return Lazy(k); }
inline const wchar_t* Tier0Dll() { static constexpr XorWArr<10, 'r'> k{ L"tier0.dll" }; return Lazy(k); }
inline const wchar_t* Sdl3() { static constexpr XorWArr<9, 's'> k{ L"SDL3.dll" }; return Lazy(k); }
}  // namespace arctic::names
