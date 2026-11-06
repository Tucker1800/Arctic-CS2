#pragma once
#include "patterns.hpp"
#include "../../src/memory/LocalMemory.hpp"
#include "../../src/memory/PatternCache.hpp"
#include <vector>
#include <sstream>
#include <cstdint>
namespace M {
// Unique matches only, restricted to committed PE executable sections.
inline std::uint8_t* ScanPattern(const char* module,const char* pattern) {
    auto base=reinterpret_cast<std::uint8_t*>(GetModuleHandleA(module));
    if(!base) return nullptr;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!local_memory::Read(reinterpret_cast<uintptr_t>(base),&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
       dos.e_lfanew<0 || dos.e_lfanew>4096 || !local_memory::Read(reinterpret_cast<uintptr_t>(base)+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE) return nullptr;
    std::vector<int> bytes;std::istringstream stream(pattern);std::string token;
    while(stream>>token) bytes.push_back(token.find('?')!=std::string::npos?-1:std::stoi(token,nullptr,16));
    if(bytes.empty()) return nullptr;
    std::uint8_t* found=nullptr;
    const auto sectionBase=reinterpret_cast<uintptr_t>(base)+dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
        IMAGE_SECTION_HEADER section{};
        if(!local_memory::Read(sectionBase+i*sizeof(section),&section,sizeof(section))) return nullptr;
        if(!(section.Characteristics&IMAGE_SCN_MEM_EXECUTE) || section.VirtualAddress>=nt.OptionalHeader.SizeOfImage) continue;
        const size_t size=std::min<size_t>(section.Misc.VirtualSize,nt.OptionalHeader.SizeOfImage-section.VirtualAddress);
        if(size<bytes.size()) continue;
        const auto data=base+section.VirtualAddress;
        for(size_t at=0;at<=size-bytes.size();++at) {
            size_t j=0;while(j<bytes.size() && (bytes[j]<0 || data[at+j]==bytes[j])) ++j;
            if(j==bytes.size()) {if(found) return nullptr;found=data+at;}
        }
    }
    return found;
}
inline std::uint8_t* FindPattern(const char* module,const char* pattern) {
    if(!module || !pattern)return nullptr;
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleA(module));
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!base || !local_memory::Read(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew<0 || dos.e_lfanew>4096 || !local_memory::Read(base+dos.e_lfanew,&nt,sizeof(nt)) ||
        nt.Signature!=IMAGE_NT_SIGNATURE)return nullptr;
    static pattern_cache::Cache cache;
    const auto value=cache.Resolve(base,nt.FileHeader.TimeDateStamp,nt.OptionalHeader.SizeOfImage,pattern,[&] {
        return reinterpret_cast<uintptr_t>(ScanPattern(module,pattern));
    });
    return reinterpret_cast<std::uint8_t*>(value);
}
}
class CEconItemSystem {
public:
    void* GetEconItemSchema() {uintptr_t schema=0;local_memory::Read(reinterpret_cast<uintptr_t>(this)+8,&schema,8);return reinterpret_cast<void*>(schema);}
};
class CSource2Client {
public:
    CEconItemSystem* GetEconItemSystem() {
        using Fn=CEconItemSystem*(__fastcall*)(void*);
        return reinterpret_cast<Fn>((*reinterpret_cast<void***>(this))[129])(this);
    }
};
namespace I {inline CSource2Client* Source2Client=nullptr;}
namespace Offsets {inline void MarkCovered(const char*) {}}
