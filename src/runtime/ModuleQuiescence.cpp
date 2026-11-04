#include "src/runtime/ModuleQuiescence.hpp"
#include "src/memory/LocalMemory.hpp"
#include <tlhelp32.h>
#include <vector>
#include <algorithm>

namespace {
struct Image {uintptr_t base,end;std::vector<RUNTIME_FUNCTION> functions;};
bool Images(std::vector<Image>& images) {
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
    if(snap==INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W e{};e.dwSize=sizeof(e);
    if(Module32FirstW(snap,&e)) do {
        Image image{reinterpret_cast<uintptr_t>(e.modBaseAddr),reinterpret_cast<uintptr_t>(e.modBaseAddr)+e.modBaseSize,{}};
        IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
        if(!local_memory::Read(image.base,&dos,sizeof(dos)) || dos.e_lfanew<0 || dos.e_lfanew>4096 ||
           !local_memory::Read(image.base+dos.e_lfanew,&nt,sizeof(nt))) {CloseHandle(snap);return false;}
        const auto directory=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        if(directory.Size) {
            if(directory.Size>16*1024*1024 || directory.VirtualAddress>e.modBaseSize || directory.Size>e.modBaseSize-directory.VirtualAddress) {CloseHandle(snap);return false;}
            image.functions.resize(directory.Size/sizeof(RUNTIME_FUNCTION));
            if(!local_memory::Read(image.base+directory.VirtualAddress,image.functions.data(),image.functions.size()*sizeof(RUNTIME_FUNCTION))) {CloseHandle(snap);return false;}
        }
        images.push_back(std::move(image));
    } while(Module32NextW(snap,&e));
    CloseHandle(snap);return !images.empty();
}
// No symbol lookup, allocation, logging or locking while another thread is
// suspended. Unwind from cached PE exception tables; unknown JIT code fails shut.
__declspec(noinline) bool Step(CONTEXT* context,uintptr_t image,RUNTIME_FUNCTION* function) {
    __try {
        if(function) {
            void* handlerData=nullptr;DWORD64 frame=0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER,image,context->Rip,function,context,&handlerData,&frame,nullptr);
        } else {
            context->Rip=*reinterpret_cast<DWORD64*>(context->Rsp);
            context->Rsp+=sizeof(DWORD64);
        }
        return true;
    } __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
bool ThreadClear(HANDLE thread,const std::vector<Image>& images,uintptr_t begin,uintptr_t end) {
    CONTEXT context{};context.ContextFlags=CONTEXT_FULL;
    if(!GetThreadContext(thread,&context)) return false;
    for(int depth=0;depth<256;++depth) {
        if(!context.Rip) return true;
        if(context.Rip>=begin && context.Rip<end) return false;
        const Image* image=nullptr;
        for(const auto& item:images) if(context.Rip>=item.base && context.Rip<item.end) {image=&item;break;}
        if(!image) return false;
        const auto rva=DWORD(context.Rip-image->base);
        const auto it=std::upper_bound(image->functions.begin(),image->functions.end(),rva,
            [](DWORD pc,const RUNTIME_FUNCTION& fn){return pc<fn.BeginAddress;});
        RUNTIME_FUNCTION entry{};RUNTIME_FUNCTION* function=nullptr;
        if(it!=image->functions.begin() && (it-1)->EndAddress>rva) {entry=*(it-1);function=&entry;}
        const DWORD64 before=context.Rsp;
        if(!Step(&context,image->base,function) || context.Rsp<=before || context.Rsp-before>16*1024*1024) return false;
    }
    return false;
}
bool ClearPass(HMODULE module) {
    std::vector<Image> images;
    if(!Images(images)) return false;
    uintptr_t begin=reinterpret_cast<uintptr_t>(module),end=0;
    for(const auto& image:images) if(image.base==begin) {end=image.end;break;}
    if(!end) return false;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snap==INVALID_HANDLE_VALUE) return false;
    THREADENTRY32 e{};e.dwSize=sizeof(e);bool clear=true;
    if(Thread32First(snap,&e)) do {
        if(e.th32OwnerProcessID!=GetCurrentProcessId() || e.th32ThreadID==GetCurrentThreadId()) continue;
        HANDLE thread=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_LIMITED_INFORMATION,FALSE,e.th32ThreadID);
        if(!thread) {if(GetLastError()!=ERROR_INVALID_PARAMETER) clear=false;continue;}
        if(SuspendThread(thread)==DWORD(-1)) clear=false;
        else {
            const bool empty=ThreadClear(thread,images,begin,end);
            if(ResumeThread(thread)==DWORD(-1)) clear=false;
            if(!empty) clear=false;
        }
        CloseHandle(thread);
        if(!clear) break;
    } while(Thread32Next(snap,&e));
    else clear=false;
    CloseHandle(snap);return clear;
}
}
bool WaitForModuleCallbacks(HMODULE module,DWORD timeoutMs) {
    const auto until=GetTickCount64()+timeoutMs;
    do {if(ClearPass(module)) return true;Sleep(50);} while(GetTickCount64()<until);
    return false;
}
