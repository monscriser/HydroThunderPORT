// Linux: who holds the memory of the game. LD_PRELOAD library that samples one allocation about every 256 KB and keeps its
// call stack until it is freed. When the file $HEAP_OUT.go appears, writes what is still alive to $HEAP_OUT.
// gcc -shared -fPIC -O2 heap_owner.c -o libheap_owner.so -ldl -lpthread
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <execinfo.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern void *__libc_malloc(size_t), *__libc_calloc(size_t, size_t), *__libc_realloc(void*, size_t), *__libc_memalign(size_t, size_t);
extern void __libc_free(void*);
enum { SLOTS = 1 << 18, DEPTH = 14, STEP = 256 << 10 };
typedef struct { _Atomic(uintptr_t) at; size_t weight; void* stack[DEPTH]; } Slot;
static Slot slots[SLOTS];
static __thread size_t since; static __thread int busy;
static size_t place(uintptr_t p) { return (p * 0x9E3779B97F4A7C15ull) >> 46; }
static void add(void* p, size_t n) {
  if (!p || busy || (since += n) < STEP) return;
  size_t w = since; since = 0; busy = 1;
  void* raw[DEPTH + 2]; int c = backtrace(raw, DEPTH + 2);
  for (size_t i = place((uintptr_t)p), k = 0; k < 64; ++k, i = (i + 1) % SLOTS) {
    uintptr_t empty = 0;
    if (atomic_compare_exchange_strong(&slots[i].at, &empty, 1)) {
      slots[i].weight = w; memset(slots[i].stack, 0, sizeof slots[i].stack);
      for (int j = 2; j < c; ++j) slots[i].stack[j - 2] = raw[j];
      atomic_store(&slots[i].at, (uintptr_t)p); break;
    }
  }
  busy = 0;
}
static void drop(void* p) {
  if (!p) return;
  for (size_t i = place((uintptr_t)p), k = 0; k < 64; ++k, i = (i + 1) % SLOTS) {
    uintptr_t own = (uintptr_t)p;
    if (atomic_compare_exchange_strong(&slots[i].at, &own, 0)) return;
  }
}
void* malloc(size_t n) { void* p = __libc_malloc(n); add(p, n); return p; }
void* calloc(size_t a, size_t b) { void* p = __libc_calloc(a, b); add(p, a * b); return p; }
void* realloc(void* o, size_t n) { drop(o); void* p = __libc_realloc(o, n); add(p, n); return p; }
void free(void* p) { drop(p); __libc_free(p); }
void* memalign(size_t a, size_t n) { void* p = __libc_memalign(a, n); add(p, n); return p; }
void* aligned_alloc(size_t a, size_t n) { return memalign(a, n); }
int posix_memalign(void** o, size_t a, size_t n) { *o = memalign(a, n); return *o ? 0 : ENOMEM; }
static void* writer(void* unused) {
  (void)unused; busy = 1;
  char go[512]; snprintf(go, sizeof go, "%s.go", getenv("HEAP_OUT"));
  for (;; usleep(200000)) {
    if (unlink(go)) continue;
    FILE* f = fopen(getenv("HEAP_OUT"), "w"); if (!f) continue;
    for (size_t i = 0; i < SLOTS; ++i) {
      if (atomic_load(&slots[i].at) < 2) continue;
      fprintf(f, "%zu", slots[i].weight);
      for (int j = 0; j < DEPTH && slots[i].stack[j]; ++j) {
        Dl_info d;
        if (dladdr(slots[i].stack[j], &d) && d.dli_fname) { const char* n = strrchr(d.dli_fname, '/'); fprintf(f, " %s+%zx", n ? n + 1 : d.dli_fname, (size_t)slots[i].stack[j] - (size_t)d.dli_fbase); }
      }
      fputc('\n', f);
    }
    fclose(f);
  }
  return 0;
}
__attribute__((constructor)) static void start(void) {
  if (!getenv("HEAP_OUT")) return;
  void* x[2]; busy = 1; backtrace(x, 2); busy = 0;
  pthread_t t; pthread_create(&t, 0, writer, 0);
}
