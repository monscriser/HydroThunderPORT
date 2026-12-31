// NativeXRenderer - the few MSVC runtime functions NVIDIA's static NGX library needs (nvsdk_ngx_s.lib), for builds with
// MinGW's runtime (internal, UFC3MONS).
//
// The library is made with MSVC; its C interface links with any compiler, but its code calls MSVC's own runtime helpers.
// They are given here with the names MSVC gives them. Built with native thread-local storage (-fno-emulated-tls), as
// that code reads _Init_thread_epoch.

#if defined(__MINGW32__) && defined(__x86_64__)

#include <windows.h>

#include <climits>
#include <cstdint>
#include <cstdlib>

extern "C" {

int _fltused = 0x9875;

// Buffer overrun checks (/GS): the cookie is compared when a function returns, a broken stack ends the process.
uintptr_t __security_cookie = 0x00002B992DDFA232ull;
__attribute__((naked)) void __security_check_cookie(uintptr_t) {
  __asm__(
      "cmpq __security_cookie(%rip), %rcx\n"
      "jne 1f\n"
      "ret\n"
      "1: movl $2, %ecx\n"
      "int $0x29\n");
}
// The exception handlers of the functions with such a check: the search goes on.
EXCEPTION_DISPOSITION __GSHandlerCheck(void*, void*, void*, void*) { return ExceptionContinueSearch; }
EXCEPTION_DISPOSITION __GSHandlerCheck_EH(void*, void*, void*, void*) { return ExceptionContinueSearch; }

// Statics made once, whichever thread comes first: 0 not made, -1 being made, otherwise the epoch it was made in.
__thread int _Init_thread_epoch = INT_MIN;
static int g_epoch = INT_MIN;
static SRWLOCK g_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE g_done = CONDITION_VARIABLE_INIT;
void _Init_thread_header(int* guard) {
  AcquireSRWLockExclusive(&g_lock);
  while (*guard == -1) SleepConditionVariableSRW(&g_done, &g_lock, INFINITE, 0);
  if (*guard == 0) {
    *guard = -1;
  } else {
    _Init_thread_epoch = g_epoch;
  }
  ReleaseSRWLockExclusive(&g_lock);
}
void _Init_thread_footer(int* guard) {
  AcquireSRWLockExclusive(&g_lock);
  *guard = ++g_epoch;
  _Init_thread_epoch = g_epoch;
  ReleaseSRWLockExclusive(&g_lock);
  WakeAllConditionVariable(&g_done);
}

void* MsvcNew(size_t size) __asm__("??2@YAPEAX_K@Z");
void* MsvcNew(size_t size) {
  void* p = std::malloc(size ? size : 1);
  if (!p) std::abort();
  return p;
}
void MsvcDelete(void* p) __asm__("??3@YAXPEAX@Z");
void MsvcDelete(void* p) { std::free(p); }
void MsvcLengthError(const char*) __asm__("?_Xlength_error@std@@YAXPEBD@Z");
void MsvcLengthError(const char*) { std::abort(); }
void MsvcBadAlloc() __asm__("?_Xbad_alloc@std@@YAXXZ");
void MsvcBadAlloc() { std::abort(); }

}  // extern "C"

#endif
