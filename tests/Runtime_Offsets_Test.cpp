#include "src/memory/RuntimeOffsetCore.hpp"
#include <cassert>
#include <iostream>
#include <map>

using namespace runtime_offsets::core;
namespace {
std::map<uintptr_t, std::vector<std::uint8_t>> memory;
template<class T> void Put(uintptr_t address, T value) {
    auto& bytes = memory[address]; bytes.resize(sizeof(value));
    std::memcpy(bytes.data(), &value, sizeof(value));
}
void Text(uintptr_t address, const char* value) {
    memory[address] = std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}
bool ReadMemory(uintptr_t address, void* output, std::size_t size) {
    auto it = memory.upper_bound(address);
    if (it == memory.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size() || size > it->second.size() - offset) return false;
    std::memcpy(output, it->second.data()+offset, size); return true;
}
}
int main() {
    assert(!Parse("")); assert(!Parse("? ??")); assert(!Parse("GG")); assert(!Parse("100"));
    assert(Parse("48 8b ?? ? FF")->size() == 5);
    // RIP displacement is signed; target precedes the matching instruction.
    std::vector<Section> sections{{0x1000, {0x48,0x8b,0x05,0,0,0,0,0xc3}}};
    std::int32_t displacement = -0x107;
    std::memcpy(sections[0].bytes.data()+3, &displacement, sizeof(displacement));
    Pattern p{"test", "48 8B 05 ? ? ? ? C3", {}, {}, 3, 7, 4, 0, true};
    assert(Resolve(sections, 0x3000, p) == 0xf00);
    auto ambiguous = sections; ambiguous.push_back({0x2000, sections[0].bytes});
    assert(!Resolve(ambiguous, 0x3000, p));
    assert(!Resolve(sections, 0x100, p));
    p.offset = 6; assert(!Resolve(sections, 0x3000, p));
    p.offset = -1; assert(!Resolve(sections, 0x3000, p));
    p.address = true; p.offset = 0; p.size = 0;
    assert(Resolve(sections, 0x3000, p) == 0x1000);
    assert(!Resolve(ambiguous, 0x3000, p));
    assert(!Unique({{0,{0x48}}}, "48 8B"));
    assert(Unique({{0,{0x48}}}, "48"));

    // Synthetic schema metadata: a real field at offset zero is distinguishable
    // from a missing field, and corrupt counts/cycles terminate safely.
    constexpr uintptr_t root=0x100000,list=0x200000,scope=0x300000,node=0x400000,data=0x500000,fields=0x600000;
    Put(root+0x190,std::int32_t(1)); Put(root+0x198,list); Put(list,scope);
    Text(scope+8,"client.dll"); Put(scope+0x560+0x0c,std::int32_t(1));
    Put(scope+0x560+0x60+0x10,node); Put(node+8,uintptr_t(0)); Put(node+0x10,data);
    Put(data+8,uintptr_t(0x700000)); Text(0x700000,"C_BaseEntity");
    Put(data+0x24,std::int16_t(1)); Put(data+0x30,fields);
    Put(fields,uintptr_t(0x800000)); Text(0x800000,"m_iHealth"); Put(fields+0x10,std::int32_t(0));
    const std::set<std::string> wanted{"C_BaseEntity::m_iHealth"};
    auto found = Schemas(ReadMemory,root,wanted);
    assert(found.count("C_BaseEntity::m_iHealth") && found.at("C_BaseEntity::m_iHealth") == 0);
    Put(node+8,node); assert(Schemas(ReadMemory,root,wanted).size()==1);
    Put(fields+0x10,std::int32_t(-1)); assert(Schemas(ReadMemory,root,wanted).empty());
    Put(root+0x190,std::int32_t(129)); assert(Schemas(ReadMemory,root,wanted).empty());
    std::cout << "Runtime offset scanner/schema checks passed\n";
}
