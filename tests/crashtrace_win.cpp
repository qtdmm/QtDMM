// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Windows only: a test that crashes says where. ctest shows no more than
// "SegFault", and the CI has no debugger. The names are those the DLLs
// export (Qt, the runtime); in the test itself it is the offset.

#include <windows.h>
#include <dbghelp.h>

#include <cstdio>

namespace
{
LONG WINAPI sayWhere(EXCEPTION_POINTERS *info)
{
  const HANDLE process = GetCurrentProcess();
  std::fprintf(stderr, "CRASH: exception %08lx at %p, thread %lu\n", info->ExceptionRecord->ExceptionCode,
               info->ExceptionRecord->ExceptionAddress, GetCurrentThreadId());
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  void *frames[48];
  const USHORT count = RtlCaptureStackBackTrace(0, 48, frames, nullptr);
  for (USHORT i = 0; i < count; ++i)
  {
    char module[MAX_PATH] = "?";
    HMODULE at = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<const char *>(frames[i]), &at))
      GetModuleFileNameA(at, module, MAX_PATH);
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512] = {};
    auto *symbol = reinterpret_cast<SYMBOL_INFO *>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 off = 0;
    const bool named = SymFromAddr(process, reinterpret_cast<DWORD64>(frames[i]), &off, symbol) != FALSE;
    std::fprintf(stderr, "  %s+0x%llx %s\n", module,
                 static_cast<unsigned long long>(static_cast<const char *>(frames[i]) - reinterpret_cast<const char *>(at)),
                 named ? symbol->Name : "");
  }
  std::fflush(stderr);
  return EXCEPTION_CONTINUE_SEARCH;
}

[[maybe_unused]] const auto installed = SetUnhandledExceptionFilter(sayWhere);
}   // namespace
