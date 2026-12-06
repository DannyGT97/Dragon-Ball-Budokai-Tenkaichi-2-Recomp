// A crash of the runtime program (an access violation, ...): its code, address and the function it was in (from the program's .pdb
// next to it, when there is one), and the calls that led there, written to the error output (a player's run: user/last-run.log), so
// a failure seen by a player names its place.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>

namespace crash_report {
inline void describe(DWORD64 address) {
    const HANDLE process=GetCurrentProcess();
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO)+256]{};
    auto* symbol=reinterpret_cast<SYMBOL_INFO*>(buffer);symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=255;
    DWORD64 offset=0;IMAGEHLP_LINE64 line{};line.SizeOfStruct=sizeof line;DWORD column=0;
    HMODULE module=nullptr;GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(address),&module);
    char name[MAX_PATH]="?";if(module)GetModuleFileNameA(module,name,MAX_PATH);
    const char* file=name;for(const char* c=name;*c;++c)if(*c=='\\' || *c=='/')file=c+1;
    std::fprintf(stderr,"  %s+0x%llx",file,(unsigned long long)(address-reinterpret_cast<DWORD64>(module)));
    if(SymFromAddr(process,address,&offset,symbol))std::fprintf(stderr," %s+0x%llx",symbol->Name,(unsigned long long)offset);
    if(SymGetLineFromAddr64(process,address,&column,&line))std::fprintf(stderr," (%s:%lu)",line.FileName,line.LineNumber);
    std::fprintf(stderr,"\n");
}
inline LONG WINAPI report(EXCEPTION_POINTERS* info) {
    std::fprintf(stderr,"Crash: exception 0x%08lX at 0x%p",info->ExceptionRecord->ExceptionCode,info->ExceptionRecord->ExceptionAddress);
    if(info->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters>=2)
        std::fprintf(stderr," (%s 0x%llx)",info->ExceptionRecord->ExceptionInformation[0]?"writing":"reading",(unsigned long long)info->ExceptionRecord->ExceptionInformation[1]);
    std::fprintf(stderr,"\n");
    SymSetOptions(SYMOPT_DEFERRED_LOADS|SYMOPT_LOAD_LINES|SYMOPT_UNDNAME);
    SymInitialize(GetCurrentProcess(),nullptr,TRUE);
    CONTEXT context=*info->ContextRecord;STACKFRAME64 frame{};
    frame.AddrPC.Offset=context.Rip;frame.AddrPC.Mode=AddrModeFlat;frame.AddrFrame.Offset=context.Rbp;frame.AddrFrame.Mode=AddrModeFlat;
    frame.AddrStack.Offset=context.Rsp;frame.AddrStack.Mode=AddrModeFlat;
    for(int depth=0;depth<24 && StackWalk64(IMAGE_FILE_MACHINE_AMD64,GetCurrentProcess(),GetCurrentThread(),&frame,&context,nullptr,
            SymFunctionTableAccess64,SymGetModuleBase64,nullptr) && frame.AddrPC.Offset;++depth)
        describe(frame.AddrPC.Offset);
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
inline void install() {SetUnhandledExceptionFilter(report);}
}
#else
namespace crash_report {inline void install() {}}
#endif
