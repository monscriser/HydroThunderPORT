// known_products <out folder> <in.spv ...>: spirv::KnownProducts over files, to weigh both with amd_cost.
// g++ -std=c++20 -I native/nxr/src known_products.cpp native/nxr/src/spirv_patch.cpp
#include <cstdio>
#include <fstream>
#include <iterator>
#include "spirv_patch.h"
int main(int argc, char** argv) {
  for (int i = 2; i < argc; ++i) {
    std::ifstream in(argv[i], std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), {});
    uint32_t changed = 0;
    auto out = native_x_renderer::spirv::KnownProducts(reinterpret_cast<const uint32_t*>(bytes.data()), bytes.size() / 4, changed);
    std::string name = argv[i]; name = name.substr(name.find_last_of('/') + 1);
    if (!out.empty()) bytes.assign(reinterpret_cast<const char*>(out.data()), out.size() * 4);
    std::ofstream(std::string(argv[1]) + "/" + name, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
    std::printf("%s %u\n", name.c_str(), changed);
  }
}
