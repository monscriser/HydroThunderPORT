// LD_PRELOAD: a kernel without AF_ALG.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <sys/socket.h>
int socket(int d, int t, int p) {
  if (d == AF_ALG) { errno = EAFNOSUPPORT; return -1; }
  return ((int (*)(int, int, int))dlsym(RTLD_NEXT, "socket"))(d, t, p);
}
