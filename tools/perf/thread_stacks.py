"""The call stacks of every thread of a running process (a hung game: where each thread waits), from its .pdb when it has one.

    python tools/perf/thread_stacks.py [<process name or id>]    (default: bt2-entry-probe.exe)

Each thread is suspended for the moment its stack is read, then resumed; nothing else of the process changes.
"""
import ctypes
import ctypes.wintypes as w
import sys

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
dbg = ctypes.WinDLL('dbghelp', use_last_error=True)

TH32CS_SNAPPROCESS, TH32CS_SNAPTHREAD = 0x2, 0x4
PROCESS_ALL = 0x0010 | 0x0400  # VM_READ | QUERY_INFORMATION
THREAD_ALL = 0x0002 | 0x0008 | 0x0010 | 0x0040  # SUSPEND_RESUME | GET_CONTEXT | QUERY_INFORMATION | QUERY_LIMITED
CONTEXT_FULL = 0x10000B


class PROCESSENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', w.DWORD), ('cntUsage', w.DWORD), ('th32ProcessID', w.DWORD), ('th32DefaultHeapID', ctypes.c_void_p),
                ('th32ModuleID', w.DWORD), ('cntThreads', w.DWORD), ('th32ParentProcessID', w.DWORD), ('pcPriClassBase', ctypes.c_long),
                ('dwFlags', w.DWORD), ('szExeFile', ctypes.c_char * 260)]


class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', w.DWORD), ('cntUsage', w.DWORD), ('th32ThreadID', w.DWORD), ('th32OwnerProcessID', w.DWORD),
                ('tpBasePri', ctypes.c_long), ('tpDeltaPri', ctypes.c_long), ('dwFlags', w.DWORD)]


class M128A(ctypes.Structure):
    _fields_ = [('Low', ctypes.c_ulonglong), ('High', ctypes.c_longlong)]


class CONTEXT(ctypes.Structure):
    _pack_ = 16
    _fields_ = [('P1Home', ctypes.c_ulonglong), ('P2Home', ctypes.c_ulonglong), ('P3Home', ctypes.c_ulonglong),
                ('P4Home', ctypes.c_ulonglong), ('P5Home', ctypes.c_ulonglong), ('P6Home', ctypes.c_ulonglong),
                ('ContextFlags', w.DWORD), ('MxCsr', w.DWORD), ('SegCs', w.WORD), ('SegDs', w.WORD), ('SegEs', w.WORD),
                ('SegFs', w.WORD), ('SegGs', w.WORD), ('SegSs', w.WORD), ('EFlags', w.DWORD)]
    _fields_ += [(n, ctypes.c_ulonglong) for n in ('Dr0', 'Dr1', 'Dr2', 'Dr3', 'Dr6', 'Dr7', 'Rax', 'Rcx', 'Rdx', 'Rbx', 'Rsp', 'Rbp',
                                                  'Rsi', 'Rdi', 'R8', 'R9', 'R10', 'R11', 'R12', 'R13', 'R14', 'R15', 'Rip')]
    _fields_ += [('FltSave', ctypes.c_byte * 512), ('VectorRegister', M128A * 26), ('VectorControl', ctypes.c_ulonglong),
                 ('DebugControl', ctypes.c_ulonglong), ('LastBranchToRip', ctypes.c_ulonglong),
                 ('LastBranchFromRip', ctypes.c_ulonglong), ('LastExceptionToRip', ctypes.c_ulonglong),
                 ('LastExceptionFromRip', ctypes.c_ulonglong)]


class ADDRESS64(ctypes.Structure):
    _fields_ = [('Offset', ctypes.c_ulonglong), ('Segment', w.WORD), ('Mode', w.DWORD)]


class STACKFRAME64(ctypes.Structure):
    _fields_ = [('AddrPC', ADDRESS64), ('AddrReturn', ADDRESS64), ('AddrFrame', ADDRESS64), ('AddrStack', ADDRESS64),
                ('AddrBStore', ADDRESS64), ('FuncTableEntry', ctypes.c_void_p), ('Params', ctypes.c_ulonglong * 4),
                ('Far', w.BOOL), ('Virtual', w.BOOL), ('Reserved', ctypes.c_ulonglong * 3), ('KdHelp', ctypes.c_byte * 112)]


class SYMBOL_INFO(ctypes.Structure):
    _fields_ = [('SizeOfStruct', w.ULONG), ('TypeIndex', w.ULONG), ('Reserved', ctypes.c_ulonglong * 2), ('Index', w.ULONG),
                ('Size', w.ULONG), ('ModBase', ctypes.c_ulonglong), ('Flags', w.ULONG), ('Value', ctypes.c_ulonglong),
                ('Address', ctypes.c_ulonglong), ('Register', w.ULONG), ('Scope', w.ULONG), ('Tag', w.ULONG),
                ('NameLen', w.ULONG), ('MaxNameLen', w.ULONG), ('Name', ctypes.c_char * 256)]


def find_process(name):
    if name.isdigit():
        return int(name)
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    entry = PROCESSENTRY32(dwSize=ctypes.sizeof(PROCESSENTRY32))
    ok = k32.Process32First(snap, ctypes.byref(entry))
    while ok:
        if entry.szExeFile.decode(errors='replace').lower() == name.lower():
            return entry.th32ProcessID
        ok = k32.Process32Next(snap, ctypes.byref(entry))
    raise SystemExit(f'No process {name}')


def threads(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    entry = THREADENTRY32(dwSize=ctypes.sizeof(THREADENTRY32))
    ok = k32.Thread32First(snap, ctypes.byref(entry))
    while ok:
        if entry.th32OwnerProcessID == pid:
            yield entry.th32ThreadID
        ok = k32.Thread32Next(snap, ctypes.byref(entry))


def main():
    pid = find_process(sys.argv[1] if len(sys.argv) > 1 else 'bt2-entry-probe.exe')
    k32.OpenProcess.restype = w.HANDLE
    k32.OpenThread.restype = w.HANDLE
    process = k32.OpenProcess(PROCESS_ALL, False, pid)
    dbg.SymSetOptions(0x2 | 0x10 | 0x4)  # UNDNAME | LOAD_LINES | DEFERRED_LOADS
    dbg.SymInitialize.argtypes = [w.HANDLE, ctypes.c_char_p, w.BOOL]
    dbg.SymFromAddr.argtypes = [w.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(ctypes.c_ulonglong), ctypes.POINTER(SYMBOL_INFO)]
    dbg.SymGetModuleBase64.argtypes = [w.HANDLE, ctypes.c_ulonglong]
    dbg.SymFunctionTableAccess64.argtypes = [w.HANDLE, ctypes.c_ulonglong]
    if not dbg.SymInitialize(process, None, True):
        print('SymInitialize failed', ctypes.get_last_error())
    dbg.SymFunctionTableAccess64.restype = ctypes.c_void_p
    dbg.SymGetModuleBase64.restype = ctypes.c_ulonglong
    access = ctypes.WINFUNCTYPE(ctypes.c_void_p, w.HANDLE, ctypes.c_ulonglong)(
        lambda h, a: dbg.SymFunctionTableAccess64(w.HANDLE(h), ctypes.c_ulonglong(a)))
    base = ctypes.WINFUNCTYPE(ctypes.c_ulonglong, w.HANDLE, ctypes.c_ulonglong)(
        lambda h, a: dbg.SymGetModuleBase64(w.HANDLE(h), ctypes.c_ulonglong(a)))
    for tid in threads(pid):
        thread = k32.OpenThread(THREAD_ALL, False, tid)
        if not thread:
            continue
        k32.SuspendThread(w.HANDLE(thread))
        try:
            context = CONTEXT()
            context.ContextFlags = CONTEXT_FULL
            if not k32.GetThreadContext(w.HANDLE(thread), ctypes.byref(context)):
                continue
            frame = STACKFRAME64()
            frame.AddrPC.Offset, frame.AddrPC.Mode = context.Rip, 3
            frame.AddrFrame.Offset, frame.AddrFrame.Mode = context.Rbp, 3
            frame.AddrStack.Offset, frame.AddrStack.Mode = context.Rsp, 3
            print(f'Thread {tid}:')
            for _ in range(32):
                if not dbg.StackWalk64(0x8664, w.HANDLE(process), w.HANDLE(thread), ctypes.byref(frame), ctypes.byref(context),
                                       None, access, base, None) or not frame.AddrPC.Offset:
                    break
                symbol = SYMBOL_INFO(SizeOfStruct=88, MaxNameLen=255)
                offset = ctypes.c_ulonglong()
                name = '?'
                if dbg.SymFromAddr(process, frame.AddrPC.Offset, ctypes.byref(offset), ctypes.byref(symbol)):
                    name = f'{symbol.Name.decode(errors="replace")}+0x{offset.value:x}'
                print(f'  {frame.AddrPC.Offset:#x} {name}')
        finally:
            k32.ResumeThread(w.HANDLE(thread))
            k32.CloseHandle(w.HANDLE(thread))


if __name__ == '__main__':
    main()
