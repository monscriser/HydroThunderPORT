// NativeXRenderer - small fix-ups to SPIR-V modules before DiligentCore reflects them (internal, D18).
//
// DiligentCore refuses a module without OpSource and binds resources by name. The SDK's translator emits
// names but no OpSource; the SDK's precompiled utility shaders (texture loading) are stripped of both.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace native_x_renderer::spirv {

// A resource to name: the variable decorated with this descriptor set and binding, or, with
// push_constants, the push constant block. The variable and its block type get the name (DiligentCore
// names buffers by their block type).
struct ResourceName {
  uint32_t set = 0, binding = 0;
  bool push_constants = false;
  std::string name;
};

// Returns the module with "OpSource Unknown 0" (if it has no OpSource) and OpName instructions for the
// resources listed, in the debug section.
std::vector<uint32_t> PrepareForDiligent(const uint32_t* words, size_t word_count,
                                         const std::vector<ResourceName>& names = {});

// The translator's textures and samplers of descriptor set `set` named by their place, for the game pipelines'
// one resource signature (D131): the image at binding b becomes "<prefix>t<b>", the sampler at binding T + j (the
// translator puts its samplers after its T images) "<prefix>s<j>"; each variable's own name is replaced. False, and
// the module unchanged, when the set holds more than `max_textures` images or `max_samplers` samplers, or bindings
// out of that order.
bool NamePositionally(std::vector<uint32_t>& module, uint32_t set, const std::string& prefix, uint32_t max_textures,
                      uint32_t max_samplers);

// The motion vertex shader of a translated guest vertex shader (D48): the same shader run twice, first
// with the last frame's float constants (a second uniform block, XeFloatConstantsPrevious, variable
// xe_uniform_float_constants_previous, in the float constants' descriptor set), then with this frame's.
// The fetch constants (XeFetchConstantsPrevious) are selected the same way: the first run can read other vertices.
// Its position output is this frame's; the two positions in clip space are also written to the vec4
// outputs at `previous_location` and `current_location`. Each load of a float constant becomes a select
// between the two blocks on a private flag, which the entry point sets around the two calls (the driver
// inlines them and folds the flag: each call reads one block).
// Returns an empty vector for a module this cannot patch: SPIR-V before 1.4 (a select with a scalar
// condition on vectors), no xe_uniform_float_constants, no position output, those locations in use, or a
// float constant pointer used other than by OpLoad.
std::vector<uint32_t> MakeMotionVertexShader(const uint32_t* words, size_t word_count, uint32_t previous_location,
                                             uint32_t current_location);

// The module with the values of some float constants written into it: each vec4 loaded from `place` in the packed block gets `values`
// in its components, but for those in `keep` (a bit each), which are still read. What a driver compiles from it has no trace of what a value of 0 turns off. Empty when nothing reads them.
struct KnownConstant {
  uint32_t place;
  float values[4];
  uint32_t keep = 0;
};
std::vector<uint32_t> FoldFloatConstants(const uint32_t* words, size_t word_count, const std::vector<KnownConstant>& known);

// What a translated pixel shader asks the draw's constants for every pixel, though the answer is the same for all of them: how
// each texture is signed and swizzled, its exponent and mip bias, the bools. One per word and the bits of it that are read.
struct AskedWord {
  enum Block : uint8_t { kSystem, kBoolLoop, kFetch } block;
  uint32_t word;  // of the block, in dwords
  uint32_t bits;
};
// The words `shader` asks, each once (those that are read whole or for these bits alone, and no address or size).
std::vector<AskedWord> AskedWords(const uint32_t* words, size_t word_count);
// The module with the answers written into it (a value for each of `asked`), so that a driver compiles only what the draw does.
// `implicit`: a texture read with the derivatives of its own coordinate and no bias becomes a plain read. Empty on failure.
std::vector<uint32_t> AnswerWords(const uint32_t* words, size_t word_count, const std::vector<AskedWord>& asked,
                                  const std::vector<uint32_t>& answers, bool implicit);

// The guest's multiplication, where 0 times anything is 0, written as the drivers know it: each operand 0 where the other is.
// The translator writes the product and then chooses 0 by the least of both (4 instructions of an AMD card, and half of all of a
// material's); of this form Mesa makes the one instruction the card has. `changed`: how many. Empty when none.
std::vector<uint32_t> KnownProducts(const uint32_t* words, size_t word_count, uint32_t& changed);

}  // namespace native_x_renderer::spirv
