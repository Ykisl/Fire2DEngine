#pragma once

// Отчёт о падении тестового exe (Windows): код исключения и стек адресов
// относительно модуля - перевод в строки исходников:
//   addr2line -f -C -e RenderTests.exe 0x<адрес>
// Без отладчика на машине, где тесты упали молча (segfault, вывод потерян).

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <cstdio>

namespace Test {

inline LONG WINAPI CrashReportFilter(EXCEPTION_POINTERS* info) {
    const auto base = reinterpret_cast<DWORD64>(GetModuleHandleW(nullptr));
    std::fprintf(stderr, "\n*** crash: exception 0x%08lX at 0x%llx (module +0x%llx)\n",
                 info->ExceptionRecord->ExceptionCode,
                 static_cast<unsigned long long>(info->ContextRecord->Rip),
                 static_cast<unsigned long long>(info->ContextRecord->Rip - base));
    CONTEXT ctx = *info->ContextRecord;
    for (int frame = 0; frame < 32 && ctx.Rip; ++frame) {
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr);
        std::fprintf(stderr, "  #%-2d +0x%llx%s\n", frame,
                     static_cast<unsigned long long>(ctx.Rip - (imageBase ? imageBase : base)),
                     imageBase == base ? "" : " (other module)");
        if (!fn) {   // leaf-функция: адрес возврата на вершине стека
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
            continue;
        }
        void*   handlerData = nullptr;
        DWORD64 frameBase   = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fn, &ctx, &handlerData, &frameBase, nullptr);
    }
    std::fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}

inline void InstallCrashReport() { SetUnhandledExceptionFilter(&CrashReportFilter); }

} // namespace Test
#else
namespace Test { inline void InstallCrashReport() {} }
#endif
