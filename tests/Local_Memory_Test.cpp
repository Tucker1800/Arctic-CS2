#include "../src/memory/LocalMemory.hpp"
#include <cstdio>
int main() {
    auto page=static_cast<int*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!page) return 1;
    int value=47,out=0;
    if(!local_memory::Write(reinterpret_cast<uintptr_t>(page),&value,sizeof(value)) ||
       !local_memory::Read(reinterpret_cast<uintptr_t>(page),&out,sizeof(out)) || out!=47) return 2;
    DWORD previous;
    VirtualProtect(page,4096,PAGE_READONLY,&previous);
    if(local_memory::Write(reinterpret_cast<uintptr_t>(page),&value,sizeof(value))) return 3;
    VirtualProtect(page,4096,PAGE_NOACCESS,&previous);
    if(local_memory::Read(reinterpret_cast<uintptr_t>(page),&out,sizeof(out))) return 4;
    VirtualFree(page,0,MEM_RELEASE);
    if(local_memory::Read(reinterpret_cast<uintptr_t>(page),&out,sizeof(out)) || local_memory::Read(0,&out,sizeof(out))) return 5;
    std::puts("PASS: local read/write, read-only, inaccessible, freed and null memory");
}
