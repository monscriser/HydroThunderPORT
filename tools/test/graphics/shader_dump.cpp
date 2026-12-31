// shader_dump <Base.apf> <new folder>: the 16 shader files of the game, unpacked, to read the names inside them.
#include <cstdio>
#include <fstream>
#include <string>
#include "../../../app/src/ht_mod_build.h"
int main(int, char** argv) {
  ht::pack::Files().Open(argv[1], "");
  for (const char* n : {"Blend", "BlendAlpha", "BoostMeter", "Collision", "FBEffect", "Generic", "GenericAlpha", "GenericVertexPaint", "LensWaterDroplet",
                        "LensWaterFade", "MiniMap", "PfxQuad", "PfxTrail", "SSAO", "SkyBox", "Water"}) {
    const auto d = ht::pack::Files().Read(std::string("AkShaderAsset/") + n);
    std::printf("%s %zu\n", n, d.size());
    if (!d.empty()) std::ofstream(std::string(argv[2]) + "/" + n + ".bin", std::ios::binary).write(reinterpret_cast<const char*>(d.data()), d.size());
  }
}
