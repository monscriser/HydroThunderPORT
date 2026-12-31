#!/usr/bin/env bash
# Offline bench build from an already prepared FidelityFX 1.1.4 tree and compiled shader headers.
set -euo pipefail
src=$(realpath "${1:?prepared directory containing src/ and shaders/}")
vk=$(realpath "${2:?Vulkan include directory}")
out=${3:?new output directory}
test -f "$src/src/compat/ufc_provider.cpp"
test -f "$vk/vulkan/vulkan.h"
mkdir "$out"
cd "$out"
cp -R "$src/src" "$src/shaders" .
# The Linux global abs(int) truncates values between -1 and 1 in both Lanczos filters.
# Edit the isolated copy only, keeping the prepared SDK intact.
for unit in fsr3upscaler frameinterpolation; do
  file="src/sdk/src/components/$unit/ffx_$unit.cpp"
  sed 's/return abs(value) < FFX_EPSILON/return std::abs(value) < FFX_EPSILON/' "$file" > "$file.patched"
  grep -q 'return std::abs(value) < FFX_EPSILON' "$file.patched"
  mv "$file" "$file.original"
  mv "$file.patched" "$file"
done
mkdir obj
if [[ ! -e src/sdk/include/FidelityFx ]]; then
  ln -s FidelityFX src/sdk/include/FidelityFx
fi
flags=(-std=c++17 -O2 -fPIC -fvisibility=hidden -fms-extensions -Werror=absolute-value -include src/compat/ufc_compat.h
       -DFFX_GCC -DFFX_BACKEND_VK=1 -DFFX_FSR3UPSCALER -DFFX_FI -DFFX_OF
       -DFFXDLL_VERSION_MAJOR=1 -DFFXDLL_VERSION_MINOR=0 -DFFXDLL_VERSION_PATCH=1 -DCI_PIPELINE_ID=0 -DNDEBUG
       -Isrc/compat -Isrc/api/include -Isrc/api/src -Isrc/sdk/include -Isrc/sdk/src/shared
       -Isrc/sdk/src/components -Isrc/sdk/src/backends/shared -Isrc/sdk/src/backends/shared/blob_accessors
       -Ishaders -I"$vk")
files=(src/compat/ufc_provider.cpp src/api/src/{ffx_api,backends,validation,ffx_provider_fsr3upscale,ffx_provider_framegeneration}.cpp
       src/sdk/src/shared/*.cpp src/sdk/src/components/{fsr3upscaler,frameinterpolation,opticalflow}/*.cpp
       src/sdk/src/backends/vk/ffx_vk.cpp src/sdk/src/backends/shared/ffx_shader_blobs.cpp
       src/sdk/src/backends/shared/blob_accessors/ffx_{fsr3upscaler,frameinterpolation,opticalflow}_shaderblobs.cpp)
for i in "${!files[@]}"; do
  clang++-19 "${flags[@]}" -c "${files[$i]}" -o "obj/$i.o"
done
clang++-19 -shared -o libamd_fidelityfx_vk.so obj/*.o -l:libvulkan.so.1 -static-libstdc++ -static-libgcc -Wl,--no-undefined -Wl,-s
sha256sum libamd_fidelityfx_vk.so
