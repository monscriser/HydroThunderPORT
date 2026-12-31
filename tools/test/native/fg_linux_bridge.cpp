// Check one Linux plugin per process, before launching a benchmark.
// Loading two renderer libraries together would register their cvars twice.
#include "ht_native_bridge.h"

#include <cstdio>
#include <dlfcn.h>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s /path/to/librexgpu-native.so\n", argv[0]);
    return 2;
  }
  void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!module) {
    std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
    return 3;
  }
  auto get = reinterpret_cast<ht_native::GetBridgeFn>(dlsym(module, ht_native::kGetBridgeSymbol));
  if (!get) {
    std::fprintf(stderr, "missing %s\n", ht_native::kGetBridgeSymbol);
    return 4;
  }
  const auto* bridge = get();
  if (!bridge || bridge->version != ht_native::kBridgeVersion) {
    std::fprintf(stderr, "expected v%u, found v%u\n", ht_native::kBridgeVersion, bridge ? bridge->version : 0);
    return 5;
  }
  if (!bridge->initialize || !bridge->hooks_active || !bridge->enter || !bridge->leave ||
      !bridge->request_capture) {
    std::fprintf(stderr, "incomplete bridge v%u\n", bridge->version);
    return 6;
  }
  std::printf("bridge v%u ready\n", bridge->version);
  return 0;
}
