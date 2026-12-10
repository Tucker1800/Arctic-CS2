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
    const bool complete = GetLastError() == ERROR_NO_MORE_FILES;
    CloseHandle(snap);return complete && !images.empty();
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
bool ThreadClear(HANDLE thread,const std::vector<Image>& images,uintptr_t begin,uintptr_t end,ModuleDrainDiagnostic& diagnostic) {
    CONTEXT context{};context.ContextFlags=CONTEXT_FULL;
    if(!GetThreadContext(thread,&context)) {diagnostic.reason="GetThreadContext failed";diagnostic.error=GetLastError();return false;}
    for(int depth=0;depth<256;++depth) {
        diagnostic.depth=depth;diagnostic.instruction=context.Rip;diagnostic.stack=context.Rsp;
        if(!context.Rip) return true;
        if(context.Rip>=begin && context.Rip<end) {diagnostic.reason="DLL frame remains";return false;}
        const Image* image=nullptr;
        for(const auto& item:images) if(context.Rip>=item.base && context.Rip<item.end) {image=&item;break;}
        if(!image) {diagnostic.reason="instruction outside cached module images";return false;}
        const auto rva=DWORD(context.Rip-image->base);
        const auto it=std::upper_bound(image->functions.begin(),image->functions.end(),rva,
            [](DWORD pc,const RUNTIME_FUNCTION& fn){return pc<fn.BeginAddress;});
        RUNTIME_FUNCTION entry{};RUNTIME_FUNCTION* function=nullptr;
        if(it!=image->functions.begin() && (it-1)->EndAddress>rva) {entry=*(it-1);function=&entry;}
        const DWORD64 before=context.Rsp;
        if(!Step(&context,image->base,function)) {diagnostic.reason="unwind memory fault";return false;}
        if(context.Rsp<=before || context.Rsp-before>16*1024*1024) {diagnostic.reason="unwind stack did not progress within bounds";return false;}
    }
    diagnostic.reason="unwind depth limit";return false;
}
bool ClearPass(HMODULE module,ModuleDrainDiagnostic& diagnostic) {
    std::vector<Image> images;
    if(!Images(images)) {diagnostic.reason="module snapshot or PE read failed";return false;}
    uintptr_t begin=reinterpret_cast<uintptr_t>(module),end=0;
    for(const auto& image:images) if(image.base==begin) {end=image.end;break;}
    if(!end) {
        // A manually mapped image is absent from the Toolhelp snapshot and its
        // headers may be erased by the mapper, so walk the allocation instead.
        // Only the containment test needs the range: an RIP already inside the
        // DLL fails the pass outright, so nothing here unwinds through a frame.
        MEMORY_BASIC_INFORMATION mbi{};
        uintptr_t cursor=begin;
        if(VirtualQuery(reinterpret_cast<void*>(begin),&mbi,sizeof(mbi)) &&
           mbi.AllocationBase==reinterpret_cast<void*>(begin)) {
            while(VirtualQuery(reinterpret_cast<void*>(cursor),&mbi,sizeof(mbi)) &&
                  mbi.AllocationBase==reinterpret_cast<void*>(begin) && mbi.State==MEM_COMMIT &&
                  mbi.RegionSize && cursor+mbi.RegionSize>cursor) {
                cursor+=mbi.RegionSize;
                if(cursor-begin>64*1024*1024) break;
            }
            end=cursor;
            diagnostic.reason="mapped image: range from allocation";
        }
        if(!end) {diagnostic.reason="target DLL missing from snapshot and allocation";return false;}
    }
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if(snap==INVALID_HANDLE_VALUE) {diagnostic.reason="thread snapshot failed";diagnostic.error=GetLastError();return false;}
    THREADENTRY32 e{};e.dwSize=sizeof(e);bool clear=true;
    if(Thread32First(snap,&e)) do {
        if(e.th32OwnerProcessID!=GetCurrentProcessId() || e.th32ThreadID==GetCurrentThreadId()) continue;
        diagnostic.threadId=e.th32ThreadID;
        HANDLE thread=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_LIMITED_INFORMATION,FALSE,e.th32ThreadID);
        if(!thread) {const auto error=GetLastError();if(error==ERROR_INVALID_PARAMETER) continue;diagnostic.reason="OpenThread failed";diagnostic.error=error;clear=false;break;}
        if(SuspendThread(thread)==DWORD(-1)) {diagnostic.reason="SuspendThread failed";diagnostic.error=GetLastError();clear=false;}
        else {
            const bool empty=ThreadClear(thread,images,begin,end,diagnostic);
            if(ResumeThread(thread)==DWORD(-1)) {diagnostic.reason="ResumeThread failed";diagnostic.error=GetLastError();clear=false;}
            if(!empty) clear=false;
        }
        CloseHandle(thread);
        if(!clear) break;
    } while(Thread32Next(snap,&e));
    else {diagnostic.reason="Thread32First failed";diagnostic.error=GetLastError();clear=false;}
    // A partial enumeration is not evidence that every thread is clear.
    if(clear && GetLastError()!=ERROR_NO_MORE_FILES) {diagnostic.reason="Thread32Next failed";diagnostic.error=GetLastError();clear=false;}
    CloseHandle(snap);return clear;
}
}
bool WaitForModuleCallbacks(HMODULE module,DWORD timeoutMs,ModuleDrainDiagnostic* diagnostic) {
    const auto until=GetTickCount64()+timeoutMs;
    DWORD attempts=0;
    do {
        ModuleDrainDiagnostic current;
        current.attempts=++attempts;
        const bool clear=ClearPass(module,current);
        if(clear) {current.reason="all other thread stacks clear";current.threadId=0;current.instruction=current.stack=0;}
        if(diagnostic)*diagnostic=current;
        if(clear)return true;
        Sleep(50);
    } while(GetTickCount64()<until);
    return false;
}
