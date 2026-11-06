#pragma once
#include <cstddef>

// Compile-time XOR literals. Declare at namespace scope as `constexpr` so the
// only emitted bytes are the ciphertext; the plaintext survives solely as a
// template argument. Always decrypt into a buffer sized exactly N, then pass it.

template<std::size_t N, char K>
struct XorArr {
    char d[N]{};
    constexpr XorArr(const char(&s)[N]) {
        for (std::size_t i = 0; i < N; ++i) d[i] = static_cast<char>(s[i] ^ (K + i * 37u));
    }
};
template<std::size_t N, char K>
void Dec(const XorArr<N, K>& a, char(&out)[N]) {
    for (std::size_t i = 0; i < N; ++i) out[i] = static_cast<char>(a.d[i] ^ (K + i * 37u));
}

template<std::size_t N, wchar_t K>
struct XorWArr {
    wchar_t d[N]{};
    constexpr XorWArr(const wchar_t(&s)[N]) {
        for (std::size_t i = 0; i < N; ++i) d[i] = static_cast<wchar_t>(s[i] ^ (K + i * 37u));
    }
};
template<std::size_t N, wchar_t K>
void Dec(const XorWArr<N, K>& a, wchar_t(&out)[N]) {
    for (std::size_t i = 0; i < N; ++i) out[i] = static_cast<wchar_t>(a.d[i] ^ (K + i * 37u));
}