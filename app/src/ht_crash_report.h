#pragma once
// One short text file when the game dies (A7): what failed, where (module and offset) and what the game's code was
// doing. The SDK uses faults for its memory tracking, so only a fault nobody handled gets here.
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <thread>

#include <rex/exception_handler.h>
#include <rex/system/thread_state.h>

#include "ht_version.h"
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <ucontext.h>
#include <unistd.h>
#endif

namespace ht::crash {
// Prepared by Install: nothing is allocated after the fault.
#if defined(_WIN32)
inline wchar_t g_file[1024];
#else
inline char g_file[4096];
#endif
inline std::atomic_flag g_reported = ATOMIC_FLAG_INIT;

class Note {
 public:
  Note() {
#if defined(_WIN32)
    file_ = CreateFileW(g_file, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
#else
    file_ = open(g_file, O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0600);
#endif
  }
  ~Note() {
#if defined(_WIN32)
    if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
#else
    if (file_ >= 0) close(file_);
#endif
  }
  __attribute__((format(printf, 2, 3))) void Line(const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    int size = std::vsnprintf(text, sizeof text - 1, format, args);
    va_end(args);
    if (size < 0) return;
    size = size > int(sizeof text) - 2 ? int(sizeof text) - 2 : size;
    text[size++] = '\n';
#if defined(_WIN32)
    DWORD written;
    WriteFile(file_, text, DWORD(size), &written, nullptr);
#else
    if (write(file_, text, size_t(size)) < 0) return;
#endif
  }
  void Address(int frame, uintptr_t pc) {
#if defined(_WIN32)
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(pc), &module))
      GetModuleFileNameA(module, path, MAX_PATH);
    const char* slash = std::strrchr(path, '\\');
    Line("%2d %s+0x%llX", frame, slash ? slash + 1 : path, static_cast<unsigned long long>(pc - uintptr_t(module)));
#else
    Dl_info info{};
    const bool known = dladdr(reinterpret_cast<void*>(pc), &info) && info.dli_fname;
    const char* slash = known ? std::strrchr(info.dli_fname, '/') : nullptr;
    Line("%2d %s+0x%llX", frame, slash ? slash + 1 : known ? info.dli_fname : "?",
         static_cast<unsigned long long>(pc - (known ? uintptr_t(info.dli_fbase) : 0)));
#endif
  }
  void Header(const char* what) {
    Line("HydroThunderPORT %s", HT_BUILD_STAMP);
    Line("%s", what);
    auto* state = rex::runtime::ThreadState::Get();
    if (!state || !state->context()) return;
    const auto& c = *state->context();
    // lr: the game's code right after its last call.
    Line("game thread=%u lr=%08X ctr=%08X r1=%08X r3=%08X r4=%08X r31=%08X", rex::runtime::ThreadState::GetThreadID(),
         unsigned(c.lr), unsigned(c.ctr.u32), c.r1.u32, c.r3.u32, c.r4.u32, c.r31.u32);
  }

 private:
#if defined(_WIN32)
  HANDLE file_;
#else
  int file_;
#endif
};

#if defined(_WIN32)
inline void Stack(Note& note, CONTEXT context) {
  for (int frame = 0; frame < 32 && context.Rip; ++frame) {
    note.Address(frame, uintptr_t(context.Rip));
    const auto sp = context.Rsp;
    DWORD64 base = 0, establisher = 0;
    if (auto* function = RtlLookupFunctionEntry(context.Rip, &base, nullptr)) {
      void* data = nullptr;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &data, &establisher, nullptr);
    } else {
      if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(context.Rsp), &context.Rip, 8, nullptr)) break;
      context.Rsp += 8;
    }
    if (context.Rsp <= sp) break;
  }
}
inline void Report(EXCEPTION_POINTERS* info) {
  if (!info || !info->ExceptionRecord || g_reported.test_and_set()) return;
  const auto& record = *info->ExceptionRecord;
  char what[160];
  if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2)
    std::snprintf(what, sizeof what, "access violation, %s of 0x%llX",
                  record.ExceptionInformation[0] == 8 ? "execute" : record.ExceptionInformation[0] ? "write" : "read",
                  static_cast<unsigned long long>(record.ExceptionInformation[1]));
  else std::snprintf(what, sizeof what, "exception 0x%08lX", record.ExceptionCode);
  Note note;
  note.Header(what);
  if (info->ContextRecord) Stack(note, *info->ContextRecord);
}
inline LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* info) {
  Report(info);
  return EXCEPTION_CONTINUE_SEARCH;  // Windows still keeps its own report
}
#else
inline void Stack(Note& note, uintptr_t pc) {
  void* frames[32];
  const int count = backtrace(frames, 32);
  int first = 0;
  // Start at the fault, not at this handler.
  for (int i = 0; pc && i < count; ++i)
    if (uintptr_t(frames[i]) == pc) first = i;
  if (pc && !first) note.Address(0, pc);
  for (int i = first; i < count; ++i) note.Address(i - first + (pc && !first), uintptr_t(frames[i]));
}
// The SDK returns from a fault nobody claimed, and the same instruction would fault forever: the game froze instead
// of closing. With the default action back, that second fault ends the process.
inline void EndOnNextFault() {
  for (const int number : {SIGSEGV, SIGILL, SIGBUS, SIGFPE}) std::signal(number, SIG_DFL);
}
inline bool OnFault(rex::arch::Exception* fault, void*) {
  // Last in the SDK's list, after the one that watches the console's memory.
  if (g_reported.test_and_set())
    for (;;) pause();  // another thread is writing the note and will end the process
  char what[160];
  if (fault->code() == rex::arch::Exception::Code::kAccessViolation)
    std::snprintf(what, sizeof what, "access violation, %s of 0x%llX",
                  fault->access_violation_operation() == rex::arch::Exception::AccessViolationOperation::kWrite ? "write" : "read",
                  static_cast<unsigned long long>(fault->fault_address()));
  else std::snprintf(what, sizeof what, "illegal instruction");
  Note note;
  note.Header(what);
  Stack(note, uintptr_t(fault->pc()));
  EndOnNextFault();
  return false;
}
inline void OnSignal(int number, siginfo_t*, void* context) {
  if (g_reported.test_and_set())
    for (;;) pause();
  Note note;
  note.Header(number == SIGFPE ? "arithmetic error" : "bus error");
  Stack(note, uintptr_t(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]));
  EndOnNextFault();
}
#endif

inline void OnAbort(int) {
  if (g_reported.test_and_set()) return;
  Note note;
  note.Header("abort");
#if defined(_WIN32)
  CONTEXT context{};
  RtlCaptureContext(&context);
  Stack(note, context);
#else
  Stack(note, 0);
#endif
}
[[noreturn]] inline void OnTerminate() {
  const char* what = "unknown";
  if (const auto error = std::current_exception()) {
    try { std::rethrow_exception(error); }
    catch (const std::exception& e) {
      what = typeid(e).name();  // the text may hold a path
    } catch (...) {}
  }
  if (!g_reported.test_and_set()) {
    char text[200];
    std::snprintf(text, sizeof text, "uncaught C++ exception (%s)", what);
    Note note;
    note.Header(text);
#if defined(_WIN32)
    CONTEXT context{};
    RtlCaptureContext(&context);
    Stack(note, context);
#else
    Stack(note, 0);
#endif
  }
  std::abort();
}

// Once the settings folder is known. On Linux, InstallFaults comes after the SDK's own handlers.
inline void Install(const std::filesystem::path& file) {
#if defined(_WIN32)
  if (file.native().size() >= std::size(g_file)) return;
  std::wcscpy(g_file, file.c_str());
  SetUnhandledExceptionFilter(OnUnhandled);
#else
  if (file.native().size() >= std::size(g_file)) return;
  std::strcpy(g_file, file.c_str());
  // This file is the report. The system's own would be a copy of all the memory, gigabytes that a handheld takes long to
  // write with the game stuck meanwhile. 1 and not 0: it is the value that also stops the ones sent to a program.
  const rlimit no_dump{1, 1};
  setrlimit(RLIMIT_CORE, &no_dump);
  void* frame;
  backtrace(&frame, 1);  // loads the unwinder now, not inside a handler
#endif
  std::signal(SIGABRT, OnAbort);
  std::set_terminate(OnTerminate);
}
inline void InstallFaults() {
#if !defined(_WIN32)
  rex::arch::ExceptionHandler::Install(OnFault, nullptr);
  struct sigaction action {};
  action.sa_sigaction = OnSignal;
  action.sa_flags = SA_SIGINFO;
  for (const int number : {SIGFPE, SIGBUS}) sigaction(number, &action, nullptr);
#endif
}

// HT_BOOT_TEST=1 with HT_TEST_CRASH=<read|abort|throw>:<seconds> fails on purpose; "guest" does it in
// the game's own thread, at its first input.
inline void TestCrash(bool guest = false) {
  const char *test = std::getenv("HT_BOOT_TEST"), *crash = std::getenv("HT_TEST_CRASH");
  if (!test || std::strcmp(test, "1") || !crash || (*crash == 'g') != guest) return;
  if (guest) *reinterpret_cast<volatile int*>(8) = 1;
  const char* colon = std::strchr(crash, ':');
  std::thread([kind = crash[0], seconds = colon ? std::atoi(colon + 1) : 1] {
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    if (kind == 'a') std::abort();
    if (kind == 't') throw std::runtime_error("test");
    *reinterpret_cast<volatile int*>(8) = 1;
  }).detach();
}
}  // namespace ht::crash
