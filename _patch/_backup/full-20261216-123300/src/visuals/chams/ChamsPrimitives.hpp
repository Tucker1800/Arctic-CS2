#pragma once
#include "src/memory/LocalMemory.hpp"
#include <cstdint>
#include <cstddef>
#include <limits>

// src/visuals/chams/ChamsPrimitives.hpp
// Data structures and functions for manipulating the chams primitives buffer. The PrimitiveBuffer structure represents a
namespace chams {
struct PrimitiveBuffer {
    uintptr_t fixedData;
    int fixedCapacity, fixedCount, overflowCount;
    unsigned reserved;
    uintptr_t overflowData;
    int overflowCapacity;
    unsigned allocationFlags;
    int Count() const {
        if(fixedCapacity<0 || overflowCapacity<0 || fixedCount<0 || overflowCount<0 ||
           fixedCount>fixedCapacity || overflowCount>overflowCapacity ||
           fixedCount>65536 || overflowCount>65536 ||
           (fixedCount && !fixedData) || (overflowCount && !overflowData)) return -1;
        return fixedCount+overflowCount;
    }
    uintptr_t At(int index) const {
        if(index<0 || Count()<0 || index>=Count()) return 0;
        const uintptr_t base=index<fixedCount?fixedData:overflowData;
        const size_t offset=size_t(index<fixedCount?index:index-fixedCount)*0x70;
        return base>std::numeric_limits<uintptr_t>::max()-offset?0:base+offset;
    }
};
struct Primitive {
    std::byte pad0[0x18];
    uintptr_t scene,material,materialCopy;
    std::byte pad30[0x20];
    std::uint32_t colour;
    float opacity;
    std::byte tail[0x18];
};
static_assert(sizeof(PrimitiveBuffer)==0x28);
static_assert(offsetof(PrimitiveBuffer,overflowData)==0x18);
static_assert(sizeof(Primitive)==0x70);
static_assert(offsetof(Primitive,colour)==0x50);
inline int ReplaceNew(const PrimitiveBuffer& buffer,int before,uintptr_t scene,uintptr_t material,std::uint32_t colour,bool includeAttachments=false) {
    const int after=buffer.Count();
    if(!scene || !material || before<0 || after<before || after-before>4096) return 0;
    int replaced=0;
    for(int i=before;i<after;++i) {
        Primitive primitive{};
        const uintptr_t address=buffer.At(i);
        if(!address || !local_memory::Read(address,&primitive,sizeof(primitive)) || (!includeAttachments && primitive.scene!=scene)) continue;
        primitive.material=primitive.materialCopy=material;
        primitive.colour=colour;
        if(local_memory::Write(address,&primitive,sizeof(primitive))) ++replaced;
    }
    return replaced;
}
}
