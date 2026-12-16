#pragma once
#include <windows.h>
#include <bcrypt.h>
#ifdef _MSC_VER
#pragma comment(lib, "bcrypt.lib")
#endif
#include <array>
#include <filesystem>
#include <fstream>
#include <string>

namespace arctic {
inline std::string Sha256(const std::filesystem::path& path) {
    struct Hash {
        BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
        ~Hash(){if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}
    } h;
    if(BCryptOpenAlgorithmProvider(&h.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
    if(BCryptCreateHash(h.algorithm,&h.hash,nullptr,0,nullptr,0,0)<0)return {};
    std::ifstream file(path,std::ios::binary);
    if(!file)return {};
    std::array<char,65536> buffer{};
    while(file) {
        file.read(buffer.data(),buffer.size());
        const auto bytes=file.gcount();
        if(bytes && BCryptHashData(h.hash,reinterpret_cast<PUCHAR>(buffer.data()),static_cast<ULONG>(bytes),0)<0)return {};
    }
    if(!file.eof())return {};
    std::array<unsigned char,32> digest{};
    if(BCryptFinishHash(h.hash,digest.data(),static_cast<ULONG>(digest.size()),0)<0)return {};
    const char* hex="0123456789abcdef";std::string result;
    for(auto b:digest){result+=hex[b>>4];result+=hex[b&15];}
    return result;
}
}
