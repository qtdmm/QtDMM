// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Windows only: a test that crashes says where. ctest shows no more than
// "SegFault", and the CI has no debugger. The test is linked with its
// debug info (/DEBUG), so its frames come with function and line. The
// stack walked is that of the fault, not of this handler; stdout is
// unbuffered, so the test's last lines are not lost.

#include <windows.h>
#include <dbghelp.h>

#include <cstdio>
#include <cstring>

namespace
{
LONG WINAPI sayWhere(EXCEPTION_POINTERS *info)
{
  const HANDLE process = GetCurrentProcess();
  std::fprintf(stderr, "CRASH: exception %08lx at %p, thread %lu\n", info->ExceptionRecord->ExceptionCode,
               info->ExceptionRecord->ExceptionAddress, GetCurrentThreadId());
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
  SymInitialize(process, nullptr, TRUE);
  CONTEXT context = *info->ContextRecord;
  STACKFRAME64 frame{};
  frame.AddrPC.Offset = context.Rip;
  frame.AddrPC.Mode = AddrModeFlat;
  frame.AddrFrame.Offset = context.Rbp;
  frame.AddrFrame.Mode = AddrModeFlat;
  frame.AddrStack.Offset = context.Rsp;
  frame.AddrStack.Mode = AddrModeFlat;
  for (int i = 0; i < 48 && frame.AddrPC.Offset != 0; ++i)
  {
    const DWORD64 pc = frame.AddrPC.Offset;
    char module[MAX_PATH] = "?";
    HMODULE at = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<const char *>(pc), &at))
      GetModuleFileNameA(at, module, MAX_PATH);
    const char *base = std::strrchr(module, '\\');
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512] = {};
    auto *symbol = reinterpret_cast<SYMBOL_INFO *>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 off = 0;
    const bool named = SymFromAddr(process, pc, &off, symbol) != FALSE;
    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof(line);
    DWORD column = 0;
    const bool lined = SymGetLineFromAddr64(process, pc, &column, &line) != FALSE;
    std::fprintf(stderr, "  %s+0x%llx %s %s:%lu\n", base ? base + 1 : module,
                 static_cast<unsigned long long>(pc - reinterpret_cast<DWORD64>(at)), named ? symbol->Name : "",
                 lined ? line.FileName : "", lined ? line.LineNumber : 0UL);
    if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr,
                     SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
      break;
  }
  std::fflush(stderr);
  return EXCEPTION_CONTINUE_SEARCH;
}

bool install()
{
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  SetUnhandledExceptionFilter(sayWhere);
  return true;
}

[[maybe_unused]] const bool installed = install();
}   // namespace
