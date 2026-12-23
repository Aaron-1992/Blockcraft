#include "platform/crash.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>

#include "core/files.h"
#include "core/log.h"
#include "core/version.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__GLIBC__)
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace bc {
namespace {

std::string logFile;

void whatWasThrown() {
    if (const std::exception_ptr e = std::current_exception()) {
        try { std::rethrow_exception(e); }
        catch (const std::exception& x) { logf("Uncaught exception: %s", x.what()); }
        catch (...) { logf("Uncaught exception of an unknown kind"); }
    }
}

#ifdef _WIN32

// Addresses are relative to the start of the program, the same in every run; tools/where.py finds the functions.
void logStack(CONTEXT at) {
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    for (int depth = 0; depth < 40 && at.Rip; ++depth) {
        wchar_t module[MAX_PATH] = L"?";
        HMODULE owner = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(at.Rip), &owner)) GetModuleFileNameW(owner, module, MAX_PATH);
        const wchar_t* name = wcsrchr(module, L'\\');
        const auto from = reinterpret_cast<uintptr_t>(owner);
        logf("  %2d  %s%ls+0x%llx", depth, from == base ? "* " : "  ", name ? name + 1 : module, static_cast<unsigned long long>(at.Rip - from));
        DWORD64 image = 0, frame = 0;
        void* data = nullptr;
        if (const PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(at.Rip, &image, nullptr)) RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, at.Rip, f, &at, &data, &frame, nullptr);
        else {   // a function without a frame: the way back lies on the stack
            if (IsBadReadPtr(reinterpret_cast<void*>(at.Rsp), 8)) break;
            at.Rip = *reinterpret_cast<DWORD64*>(at.Rsp);
            at.Rsp += 8;
        }
    }
}

void tell() { showError("Blockcraft has crashed, sorry. What happened is written in\n\n" + logFile); }

LONG WINAPI onCrash(EXCEPTION_POINTERS* e) {
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    logf("Crash 0x%08lX in Blockcraft %s, thread %lu", e->ExceptionRecord->ExceptionCode, kVersionName, GetCurrentThreadId());
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e->ExceptionRecord->NumberParameters >= 2) logf("  %s address 0x%llx", e->ExceptionRecord->ExceptionInformation[0] ? "writing to" : "reading from", static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
    logStack(*e->ContextRecord);
    tell();
    return EXCEPTION_EXECUTE_HANDLER;
}
[[noreturn]] void onTerminate() {
    whatWasThrown();
    CONTEXT here;
    RtlCaptureContext(&here);
    logStack(here);
    tell();
    std::_Exit(3);
}

#elif defined(__GLIBC__)

void onSignal(int number) {
    void* frames[40];
    logf("Crash by signal %d in Blockcraft %s", number, kVersionName);
    backtrace_symbols_fd(frames, backtrace(frames, 40), STDERR_FILENO);
    signal(number, SIG_DFL);
    raise(number);
}
[[noreturn]] void onTerminate() { whatWasThrown(); std::abort(); }

#else
[[noreturn]] void onTerminate() { whatWasThrown(); std::abort(); }
#endif

}  // namespace

void watchForCrashes(const std::filesystem::path& log) {
    logFile = utf8(log);
    std::set_terminate(onTerminate);
#ifdef _WIN32
    SetUnhandledExceptionFilter(onCrash);
#elif defined(__GLIBC__)
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) signal(s, onSignal);
#endif
}

void showError(const std::string& text) {
    std::fprintf(stderr, "%s\n", text.c_str());
#ifdef _WIN32
    MessageBoxA(nullptr, text.c_str(), "Blockcraft", MB_ICONERROR | MB_SETFOREGROUND);
#endif
}

}  // namespace bc
