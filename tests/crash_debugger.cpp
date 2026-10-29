#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <string>
#pragma comment(lib,"dbghelp.lib")
int wmain(int argc,wchar_t** argv) {
    if(argc!=3) return 2;
    std::wstring cmd=L"\""+std::wstring(argv[1])+L"\" \""+argv[2]+L"\"";
    STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
    if(!CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,FALSE,DEBUG_ONLY_THIS_PROCESS,nullptr,nullptr,&si,&pi)) return 3;
    SymSetOptions(SYMOPT_UNDNAME|SYMOPT_LOAD_LINES);
    SymInitialize(pi.hProcess,nullptr,FALSE);
    DEBUG_EVENT e{};
    while(WaitForDebugEvent(&e,15000)) {
        DWORD disposition=DBG_CONTINUE;
        if(e.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT) {
            SymLoadModuleEx(pi.hProcess,e.u.CreateProcessInfo.hFile,nullptr,nullptr,(DWORD64)e.u.CreateProcessInfo.lpBaseOfImage,0,nullptr,0);
            if(e.u.CreateProcessInfo.hFile) CloseHandle(e.u.CreateProcessInfo.hFile);
        }
        if(e.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT) {
            SymLoadModuleEx(pi.hProcess,e.u.LoadDll.hFile,nullptr,nullptr,(DWORD64)e.u.LoadDll.lpBaseOfDll,0,nullptr,0);
            if(e.u.LoadDll.hFile) CloseHandle(e.u.LoadDll.hFile);
        }
        if(e.dwDebugEventCode==EXCEPTION_DEBUG_EVENT) {
            const auto code=e.u.Exception.ExceptionRecord.ExceptionCode;
            if(code!=EXCEPTION_BREAKPOINT) disposition=DBG_EXCEPTION_NOT_HANDLED;
            if(code==EXCEPTION_STACK_OVERFLOW || !e.u.Exception.dwFirstChance) {
                std::printf("Exception %08lx at %p\n",code,e.u.Exception.ExceptionRecord.ExceptionAddress);
                HANDLE thread=OpenThread(THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,e.dwThreadId);
                CONTEXT ctx{};ctx.ContextFlags=CONTEXT_FULL;GetThreadContext(thread,&ctx);
                STACKFRAME64 frame{};frame.AddrPC={ctx.Rip,0,AddrModeFlat};frame.AddrStack={ctx.Rsp,0,AddrModeFlat};frame.AddrFrame={ctx.Rbp,0,AddrModeFlat};
                for(int i=0;i<30 && StackWalk64(IMAGE_FILE_MACHINE_AMD64,pi.hProcess,thread,&frame,&ctx,nullptr,SymFunctionTableAccess64,SymGetModuleBase64,nullptr);++i) {
                    alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO)+1024]{}; auto symbol=reinterpret_cast<SYMBOL_INFO*>(storage);
                    symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=1024;DWORD64 displacement=0;
                    if(SymFromAddr(pi.hProcess,frame.AddrPC.Offset,&displacement,symbol)) std::printf("%llx %s + %llu\n",frame.AddrPC.Offset,symbol->Name,displacement);
                    else std::printf("%llx\n",frame.AddrPC.Offset);
                }
                CloseHandle(thread);
                TerminateProcess(pi.hProcess,1);
            }
        }
        ContinueDebugEvent(e.dwProcessId,e.dwThreadId,disposition);
        if(e.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT) {std::printf("Exit %lu\n",e.u.ExitProcess.dwExitCode);break;}
    }
    SymCleanup(pi.hProcess);CloseHandle(pi.hProcess);CloseHandle(pi.hThread);
}
