// NativeXRenderer - see spirv_patch.h.

#include "spirv_patch.h"

#include <algorithm>
#include <bit>
#include <initializer_list>
#include <string>
#include <unordered_map>

namespace native_x_renderer::spirv {

namespace {

constexpr uint32_t kHeaderWords = 5;

// Opcodes and operands used here (SPIR-V 1.0 specification).
constexpr uint32_t kOpSource = 3, kOpName = 5, kOpExtension = 10, kOpExtInstImport = 11, kOpMemoryModel = 14,
                   kOpEntryPoint = 15, kOpExecutionMode = 16, kOpCapability = 17, kOpTypePointer = 32,
                   kOpVariable = 59, kOpDecorate = 71, kOpExecutionModeId = 331;
constexpr uint32_t kDecorationBinding = 33, kDecorationDescriptorSet = 34;
constexpr uint32_t kStorageClassPushConstant = 9;

void AppendName(std::vector<uint32_t>& out, uint32_t id, const std::string& name) {
  // The literal string is nul-terminated and padded to whole words.
  uint32_t string_words = uint32_t(name.size() / 4 + 1);
  out.push_back(((2 + string_words) << 16) | kOpName);
  out.push_back(id);
  size_t first = out.size();
  out.resize(first + string_words, 0);
  for (size_t i = 0; i < name.size(); ++i) {
    out[first + i / 4] |= uint32_t(uint8_t(name[i])) << (8 * (i % 4));
  }
}

}  // namespace

std::vector<uint32_t> PrepareForDiligent(const uint32_t* words, size_t word_count,
                                         const std::vector<ResourceName>& names) {
  std::vector<uint32_t> module(words, words + word_count);
  if (word_count < kHeaderWords) return module;

  // One pass: where debug instructions go, whether there is an OpSource, and what to name.
  size_t debug_position = 0;
  bool has_source = false;
  std::unordered_map<uint32_t, uint32_t> sets, bindings;  // variable id -> decoration
  std::unordered_map<uint32_t, uint32_t> pointee;         // pointer type id -> pointee type id
  struct Variable {
    uint32_t id, pointer_type, storage_class;
  };
  std::vector<Variable> variables;
  for (size_t i = kHeaderWords; i < word_count;) {
    uint32_t opcode = words[i] & 0xFFFF, count = words[i] >> 16;
    if (!count || i + count > word_count) break;
    const uint32_t* op = words + i + 1;
    bool preamble = opcode == kOpCapability || opcode == kOpExtension || opcode == kOpExtInstImport ||
                    opcode == kOpMemoryModel || opcode == kOpEntryPoint || opcode == kOpExecutionMode ||
                    opcode == kOpExecutionModeId;
    if (!preamble && !debug_position) debug_position = i;
    if (opcode == kOpSource) has_source = true;
    if (opcode == kOpDecorate && count >= 4) {
      if (op[1] == kDecorationDescriptorSet) sets[op[0]] = op[2];
      if (op[1] == kDecorationBinding) bindings[op[0]] = op[2];
    }
    if (opcode == kOpTypePointer && count >= 4) pointee[op[0]] = op[2];
    if (opcode == kOpVariable && count >= 4) variables.push_back({op[1], op[0], op[2]});
    i += count;
  }
  if (!debug_position) debug_position = word_count;

  std::vector<uint32_t> inserted;
  if (!has_source) {
    inserted.insert(inserted.end(), {(3u << 16) | kOpSource, 0 /* SourceLanguageUnknown */, 0 /* version */});
  }
  for (const ResourceName& resource : names) {
    for (const Variable& variable : variables) {
      bool match;
      if (resource.push_constants) {
        match = variable.storage_class == kStorageClassPushConstant;
      } else {
        auto set = sets.find(variable.id);
        auto binding = bindings.find(variable.id);
        match = set != sets.end() && binding != bindings.end() && set->second == resource.set &&
                binding->second == resource.binding;
      }
      if (!match) continue;
      AppendName(inserted, variable.id, resource.name);
      auto type = pointee.find(variable.pointer_type);
      if (type != pointee.end()) AppendName(inserted, type->second, resource.name);
    }
  }
  // Debug instructions come in three groups: OpString/OpSource..., then OpName/OpMemberName, then
  // OpModuleProcessed. Inserting before the first non-preamble instruction keeps that order for the two
  // kinds of modules here: the translator's (names, no OpSource; only OpSource is added) and the stripped
  // utility shaders (no debug instructions at all).
  module.insert(module.begin() + debug_position, inserted.begin(), inserted.end());
  return module;
}

bool NamePositionally(std::vector<uint32_t>& module, uint32_t set, const std::string& prefix, uint32_t max_textures,
                      uint32_t max_samplers) {
  constexpr uint32_t kOpTypeImage = 25, kOpTypeSampler = 26;
  const size_t word_count = module.size();
  if (word_count < kHeaderWords) return false;
  std::unordered_map<uint32_t, uint32_t> sets, bindings, pointee, kinds;  // kinds: type id -> opcode
  std::unordered_map<uint32_t, size_t> name_at;                          // id -> its OpName's word
  std::vector<std::pair<uint32_t, uint32_t>> variables;                   // id, pointer type
  size_t first_name = 0;
  for (size_t i = kHeaderWords; i < word_count;) {
    uint32_t opcode = module[i] & 0xFFFF, count = module[i] >> 16;
    if (!count || i + count > word_count) return false;
    const uint32_t* op = module.data() + i + 1;
    if (opcode == kOpName && count >= 3) {
      name_at[op[0]] = i;
      if (!first_name) first_name = i;
    }
    if (opcode == kOpDecorate && count >= 4) {
      if (op[1] == kDecorationDescriptorSet) sets[op[0]] = op[2];
      if (op[1] == kDecorationBinding) bindings[op[0]] = op[2];
    }
    if (opcode == kOpTypePointer && count >= 4) pointee[op[0]] = op[2];
    if ((opcode == kOpTypeImage || opcode == kOpTypeSampler) && count >= 2) kinds[op[0]] = opcode;
    if (opcode == kOpVariable && count >= 4) variables.push_back({op[1], op[0]});
    i += count;
  }
  struct Resource {
    uint32_t id, binding;
    bool image;
  };
  std::vector<Resource> resources;
  uint32_t images = 0;
  for (const auto& [id, pointer] : variables) {
    auto s = sets.find(id);
    auto b = bindings.find(id);
    auto type = pointee.find(pointer);
    if (s == sets.end() || s->second != set || b == bindings.end() || type == pointee.end()) continue;
    auto kind = kinds.find(type->second);
    if (kind == kinds.end()) return false;  // something else in that set: left as it is
    bool image = kind->second == kOpTypeImage;
    resources.push_back({id, b->second, image});
    images += image;
  }
  uint32_t samplers = uint32_t(resources.size()) - images;
  if (images > max_textures || samplers > max_samplers) return false;
  for (const Resource& r : resources) {
    if (r.image ? r.binding >= images : (r.binding < images || r.binding - images >= samplers)) return false;
  }
  // Every variable's OpName replaced where it is (the translator names them all), or added before the first name.
  std::vector<uint32_t> out;
  out.reserve(word_count + resources.size() * 4);
  std::unordered_map<size_t, std::string> replace;  // OpName word -> new name
  std::vector<uint32_t> added;
  for (const Resource& r : resources) {
    std::string name = prefix + (r.image ? "t" + std::to_string(r.binding) : "s" + std::to_string(r.binding - images));
    auto at = name_at.find(r.id);
    if (at != name_at.end()) {
      replace[at->second] = name;
    } else {
      AppendName(added, r.id, name);
    }
  }
  for (size_t i = 0; i < word_count;) {
    if (i < kHeaderWords) {
      out.push_back(module[i++]);
      continue;
    }
    uint32_t count = module[i] >> 16;
    if (i == first_name) out.insert(out.end(), added.begin(), added.end());
    auto r = replace.find(i);
    if (r != replace.end()) {
      AppendName(out, module[i + 1], r->second);
    } else {
      out.insert(out.end(), module.begin() + i, module.begin() + i + count);
    }
    i += count;
  }
  if (!first_name) return false;  // no debug names at all: not the translator's module
  module = std::move(out);
  return true;
}

namespace {

// More of the specification, for the motion vertex shader.
constexpr uint32_t kOpSourceContinued = 2, kOpSourceExtension = 4, kOpMemberName = 6, kOpString = 7,
                   kOpTypeVoid = 19, kOpTypeBool = 20, kOpTypeInt = 21, kOpTypeFloat = 22, kOpTypeVector = 23,
                   kOpTypeStruct = 30, kOpConstantTrue = 41, kOpConstantFalse = 42, kOpConstant = 43,
                   kOpFunction = 54, kOpFunctionEnd = 56, kOpFunctionCall = 57, kOpLoad = 61, kOpStore = 62,
                   kOpAccessChain = 65, kOpInBoundsAccessChain = 66, kOpMemberDecorate = 72, kOpDecorationGroup = 73,
                   kOpGroupDecorate = 74, kOpGroupMemberDecorate = 75, kOpSelect = 169, kOpLabel = 248,
                   kOpReturn = 253, kOpModuleProcessed = 330, kOpDecorateId = 332, kOpDecorateString = 5632,
                   kOpMemberDecorateString = 5633;
constexpr uint32_t kDecorationBlock = 2, kDecorationBuiltIn = 11, kDecorationLocation = 30, kDecorationOffset = 35;
constexpr uint32_t kBuiltInPosition = 0;
constexpr uint32_t kStorageClassUniform = 2, kStorageClassOutput = 3, kStorageClassPrivate = 6;

void Append(std::vector<uint32_t>& out, uint32_t opcode, std::initializer_list<uint32_t> operands) {
  out.push_back((uint32_t(operands.size() + 1) << 16) | opcode);
  out.insert(out.end(), operands);
}

// A literal string operand, up to its nul.
std::string ReadString(const uint32_t* operand, size_t words) {
  std::string string;
  for (size_t i = 0; i < words * 4; ++i) {
    char c = char((operand[i / 4] >> (8 * (i % 4))) & 0xFF);
    if (!c) break;
    string += c;
  }
  return string;
}

}  // namespace

std::vector<uint32_t> MakeMotionVertexShader(const uint32_t* words, size_t word_count, uint32_t previous_location,
                                             uint32_t current_location) {
  if (word_count < kHeaderWords || words[1] < 0x00010400) return {};
  uint32_t bound = words[3];

  // What the patch needs, in one pass.
  uint32_t float_constants = 0, fetch_constants = 0, main_function = 0, main_type = 0;
  uint32_t type_void = 0, type_bool = 0, type_float = 0, type_vec4 = 0, type_int = 0;
  uint32_t position_struct = 0, position_member = 0;
  std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> pointers;  // pointer type -> storage class, pointee
  std::unordered_map<uint32_t, uint32_t> variables;                      // variable -> pointer type
  std::unordered_map<uint32_t, std::vector<uint32_t>> structs;           // struct type -> member types
  std::unordered_map<uint32_t, uint32_t> sets, bindings, locations;      // variable -> decoration
  for (size_t i = kHeaderWords; i < word_count;) {
    uint32_t opcode = words[i] & 0xFFFF, count = words[i] >> 16;
    if (!count || i + count > word_count) return {};
    const uint32_t* op = words + i + 1;
    switch (opcode) {
      case kOpName:
        if (count >= 3 && ReadString(op + 1, count - 2) == "xe_uniform_float_constants") float_constants = op[0];
        if (count >= 3 && ReadString(op + 1, count - 2) == "xe_uniform_fetch_constants") fetch_constants = op[0];
        break;
      case kOpEntryPoint:
        if (count >= 3) main_function = op[1];
        break;
      case kOpTypeVoid: type_void = op[0]; break;
      case kOpTypeBool: type_bool = op[0]; break;
      case kOpTypeFloat:
        if (op[1] == 32) type_float = op[0];
        break;
      case kOpTypeInt:
        if (op[1] == 32 && !type_int) type_int = op[0];
        break;
      case kOpTypeVector:
        if (type_float && op[1] == type_float && op[2] == 4) type_vec4 = op[0];
        break;
      case kOpTypeStruct: structs[op[0]].assign(op + 1, op + count - 1); break;
      case kOpTypePointer:
        if (count >= 4) pointers[op[0]] = {op[1], op[2]};
        break;
      case kOpVariable:
        if (count >= 4) variables[op[1]] = op[0];
        break;
      case kOpDecorate:
        if (count >= 4 && op[1] == kDecorationDescriptorSet) sets[op[0]] = op[2];
        if (count >= 4 && op[1] == kDecorationBinding) bindings[op[0]] = op[2];
        if (count >= 4 && op[1] == kDecorationLocation) locations[op[0]] = op[2];
        break;
      case kOpMemberDecorate:
        if (count >= 5 && op[2] == kDecorationBuiltIn && op[3] == kBuiltInPosition) {
          position_struct = op[0];
          position_member = op[1];
        }
        break;
      case kOpFunction:
        if (count >= 5 && op[1] == main_function) main_type = op[3];
        break;
      default: break;
    }
    i += count;
  }
  auto pointee = [&](uint32_t variable, uint32_t storage_class) -> uint32_t {
    auto type = variables.find(variable);
    if (type == variables.end()) return 0;
    auto pointer = pointers.find(type->second);
    return pointer != pointers.end() && pointer->second.first == storage_class ? pointer->second.second : 0;
  };
  uint32_t float_constants_struct = pointee(float_constants, kStorageClassUniform);
  auto float_constants_members = structs.find(float_constants_struct);
  // UFC3MONS: the fetch constants too, for vertices the CPU rewrote in place (cloth); a module without them has none.
  uint32_t fetch_constants_struct = pointee(fetch_constants, kStorageClassUniform);
  auto fetch_constants_members = structs.find(fetch_constants_struct);
  const bool fetch = fetch_constants_struct && fetch_constants_members != structs.end() &&
                     fetch_constants_members->second.size() == 1 && sets.count(fetch_constants);
  uint32_t position_variable = 0;
  for (const auto& [variable, type] : variables) {
    uint32_t output = pointee(variable, kStorageClassOutput);
    if (position_struct && output == position_struct) position_variable = variable;
    auto location = locations.find(variable);
    if (output && location != locations.end() &&
        (location->second == previous_location || location->second == current_location)) {
      return {};
    }
  }
  if (!float_constants_struct || float_constants_members == structs.end() ||
      float_constants_members->second.size() != 1 || !sets.count(float_constants) || !position_variable ||
      !main_function || !main_type || !type_void || !type_bool || !type_vec4 || !type_int) {
    return {};
  }
  // A binding of its own in the float constants' set (DiligentCore assigns its own when it creates the
  // pipeline; the module's only has to be unique).
  uint32_t set = sets[float_constants], binding = 0;
  for (const auto& [variable, variable_set] : sets) {
    auto variable_binding = bindings.find(variable);
    if (variable_set == set && variable_binding != bindings.end()) {
      binding = std::max(binding, variable_binding->second + 1);
    }
  }

  uint32_t struct_previous = bound++, pointer_previous = bound++, variable_previous = bound++;
  uint32_t pointer_bool = bound++, constant_true = bound++, constant_false = bound++, flag = bound++;
  uint32_t pointer_output = bound++, output_previous = bound++, output_current = bound++, constant_member = bound++;
  uint32_t new_main = bound++;
  uint32_t struct_fetch = bound++, pointer_fetch = bound++, variable_fetch = bound++, fetch_binding = 0;
  if (fetch) {
    fetch_binding = sets[fetch_constants] == set ? binding + 1 : 0;
    for (const auto& [variable, variable_set] : sets) {
      auto variable_binding = bindings.find(variable);
      if (variable_set == sets[fetch_constants] && variable_binding != bindings.end()) {
        fetch_binding = std::max(fetch_binding, variable_binding->second + 1 + (variable_set == set));
      }
    }
  }

  // The module again, by section (SPIR-V specification, 2.4), with the loads of float constants turned
  // into selects.
  std::vector<uint32_t> preamble, debug, processed, annotations, globals, functions;
  // A pointer into the float constants -> the same pointer into the previous block.
  std::unordered_map<uint32_t, uint32_t> previous_chains;
  bool in_functions = false;
  for (size_t i = kHeaderWords; i < word_count;) {
    uint32_t opcode = words[i] & 0xFFFF, count = words[i] >> 16;
    const uint32_t* instruction = words + i;
    const uint32_t* op = instruction + 1;
    i += count;
    if (opcode == kOpFunction) in_functions = true;
    if (in_functions) {
      if ((opcode == kOpAccessChain || opcode == kOpInBoundsAccessChain) && count >= 4 &&
          (op[2] == float_constants || (fetch && op[2] == fetch_constants))) {
        uint32_t previous = bound++;
        functions.insert(functions.end(), instruction, instruction + count);
        functions.insert(functions.end(), instruction, instruction + count);
        functions[functions.size() - count + 2] = previous;
        functions[functions.size() - count + 3] = op[2] == float_constants ? variable_previous : variable_fetch;
        previous_chains[op[1]] = previous;
        continue;
      }
      if (opcode == kOpLoad && count >= 4 && previous_chains.count(op[2])) {
        uint32_t current = bound++, previous = bound++, use_previous = bound++;
        functions.push_back(instruction[0]);
        functions.insert(functions.end(), {op[0], current, op[2]});
        functions.insert(functions.end(), op + 3, op + count - 1);  // memory operands
        functions.push_back(instruction[0]);
        functions.insert(functions.end(), {op[0], previous, previous_chains[op[2]]});
        functions.insert(functions.end(), op + 3, op + count - 1);
        Append(functions, kOpLoad, {type_bool, use_previous, flag});
        Append(functions, kOpSelect, {op[0], op[1], use_previous, previous, current});
        continue;
      }
      // Any other use of the float constants or of a pointer into them (or a literal operand with the
      // same value): the shader gets no motion, which is safe.
      for (uint32_t k = 0; k + 1 < count; ++k) {
        if (op[k] == float_constants || (fetch && op[k] == fetch_constants) || previous_chains.count(op[k])) return {};
      }
      functions.insert(functions.end(), instruction, instruction + count);
      continue;
    }
    switch (opcode) {
      case kOpCapability: case kOpExtension: case kOpExtInstImport: case kOpMemoryModel:
        preamble.insert(preamble.end(), instruction, instruction + count);
        break;
      case kOpEntryPoint: {
        // The new entry point, with the new variables in its interface (since SPIR-V 1.4, every global
        // variable it uses).
        size_t start = preamble.size();
        preamble.insert(preamble.end(), instruction, instruction + count);
        preamble[start + 2] = new_main;
        preamble.insert(preamble.end(), {variable_previous, flag, output_previous, output_current});
        if (fetch) preamble.push_back(variable_fetch);
        preamble[start] = (uint32_t(preamble.size() - start) << 16) | kOpEntryPoint;
        break;
      }
      case kOpExecutionMode: case kOpExecutionModeId: {
        size_t start = preamble.size();
        preamble.insert(preamble.end(), instruction, instruction + count);
        if (preamble[start + 1] == main_function) preamble[start + 1] = new_main;
        break;
      }
      case kOpSourceContinued: case kOpSource: case kOpSourceExtension: case kOpName: case kOpMemberName:
      case kOpString:
        debug.insert(debug.end(), instruction, instruction + count);
        break;
      case kOpModuleProcessed:
        processed.insert(processed.end(), instruction, instruction + count);
        break;
      case kOpDecorate: case kOpMemberDecorate: case kOpDecorationGroup: case kOpGroupDecorate:
      case kOpGroupMemberDecorate: case kOpDecorateId: case kOpDecorateString: case kOpMemberDecorateString:
        annotations.insert(annotations.end(), instruction, instruction + count);
        break;
      default:
        globals.insert(globals.end(), instruction, instruction + count);
        break;
    }
  }
  if (previous_chains.empty()) return {};

  // The previous block: the layout of XeFloatConstants (its array type, with its stride, is shared).
  AppendName(debug, struct_previous, "XeFloatConstantsPrevious");
  AppendName(debug, variable_previous, "xe_uniform_float_constants_previous");
  AppendName(debug, output_previous, "xe_out_motion_previous");
  AppendName(debug, output_current, "xe_out_motion_current");
  Append(annotations, kOpDecorate, {struct_previous, kDecorationBlock});
  Append(annotations, kOpMemberDecorate, {struct_previous, 0, kDecorationOffset, 0});
  Append(annotations, kOpDecorate, {variable_previous, kDecorationDescriptorSet, set});
  Append(annotations, kOpDecorate, {variable_previous, kDecorationBinding, binding});
  Append(annotations, kOpDecorate, {output_previous, kDecorationLocation, previous_location});
  Append(annotations, kOpDecorate, {output_current, kDecorationLocation, current_location});
  Append(globals, kOpTypeStruct, {struct_previous, float_constants_members->second[0]});
  Append(globals, kOpTypePointer, {pointer_previous, kStorageClassUniform, struct_previous});
  Append(globals, kOpVariable, {pointer_previous, variable_previous, kStorageClassUniform});
  if (fetch) {
    AppendName(debug, struct_fetch, "XeFetchConstantsPrevious");
    AppendName(debug, variable_fetch, "xe_uniform_fetch_constants_previous");
    Append(annotations, kOpDecorate, {struct_fetch, kDecorationBlock});
    Append(annotations, kOpMemberDecorate, {struct_fetch, 0, kDecorationOffset, 0});
    Append(annotations, kOpDecorate, {variable_fetch, kDecorationDescriptorSet, sets[fetch_constants]});
    Append(annotations, kOpDecorate, {variable_fetch, kDecorationBinding, fetch_binding});
    Append(globals, kOpTypeStruct, {struct_fetch, fetch_constants_members->second[0]});
    Append(globals, kOpTypePointer, {pointer_fetch, kStorageClassUniform, struct_fetch});
    Append(globals, kOpVariable, {pointer_fetch, variable_fetch, kStorageClassUniform});
  }
  Append(globals, kOpTypePointer, {pointer_bool, kStorageClassPrivate, type_bool});
  Append(globals, kOpConstantTrue, {type_bool, constant_true});
  Append(globals, kOpConstantFalse, {type_bool, constant_false});
  Append(globals, kOpVariable, {pointer_bool, flag, kStorageClassPrivate, constant_false});
  Append(globals, kOpTypePointer, {pointer_output, kStorageClassOutput, type_vec4});
  Append(globals, kOpVariable, {pointer_output, output_previous, kStorageClassOutput});
  Append(globals, kOpVariable, {pointer_output, output_current, kStorageClassOutput});
  Append(globals, kOpConstant, {type_int, constant_member, position_member});

  // The entry point: the shader with the last frame's constants, its position kept, then with this frame's.
  uint32_t label = bound++, call_previous = bound++, call_current = bound++, position_pointer = bound++;
  uint32_t position_previous = bound++, position_current = bound++;
  Append(functions, kOpFunction, {type_void, new_main, 0 /* FunctionControlMaskNone */, main_type});
  Append(functions, kOpLabel, {label});
  Append(functions, kOpStore, {flag, constant_true});
  Append(functions, kOpFunctionCall, {type_void, call_previous, main_function});
  Append(functions, kOpAccessChain, {pointer_output, position_pointer, position_variable, constant_member});
  Append(functions, kOpLoad, {type_vec4, position_previous, position_pointer});
  Append(functions, kOpStore, {output_previous, position_previous});
  Append(functions, kOpStore, {flag, constant_false});
  Append(functions, kOpFunctionCall, {type_void, call_current, main_function});
  Append(functions, kOpLoad, {type_vec4, position_current, position_pointer});
  Append(functions, kOpStore, {output_current, position_current});
  Append(functions, kOpReturn, {});
  Append(functions, kOpFunctionEnd, {});

  std::vector<uint32_t> module(words, words + kHeaderWords);
  module[3] = bound;
  for (const std::vector<uint32_t>* section : {&preamble, &debug, &processed, &annotations, &globals, &functions}) {
    module.insert(module.end(), section->begin(), section->end());
  }
  return module;
}

std::vector<uint32_t> FoldFloatConstants(const uint32_t* words, size_t word_count, const std::vector<KnownConstant>& known) {
  constexpr uint32_t kOpConstant = 43, kOpCompositeInsert = 82;
  if (word_count < kHeaderWords) return {};
  uint32_t bound = words[3], float_constants = 0, type_float = 0, type_int = 0, type_uint = 0, type_vec4 = 0;
  std::unordered_map<uint32_t, uint32_t> integers;  // constant -> value
  std::unordered_map<uint32_t, uint32_t> chains;    // pointer to one of them -> which
  std::vector<uint32_t> ids(known.size() * 4), module(words, words + kHeaderWords);
  bool in_functions = false, folded = false;
  for (size_t i = kHeaderWords; i < word_count;) {
    const uint32_t opcode = words[i] & 0xFFFF, size = words[i] >> 16;
    if (!size || i + size > word_count) return {};
    const uint32_t* op = words + i + 1;
    if (opcode == kOpName && size >= 3 && ReadString(op + 1, size - 2) == "xe_uniform_float_constants") float_constants = op[0];
    if (opcode == kOpTypeFloat && op[1] == 32) type_float = op[0];
    if (opcode == kOpTypeInt && op[1] == 32) (op[2] ? type_int : type_uint) = op[0];
    if (opcode == kOpTypeVector && type_float && op[1] == type_float && op[2] == 4) type_vec4 = op[0];
    if (opcode == kOpConstant && size == 4 && op[0] && (op[0] == type_int || op[0] == type_uint)) integers[op[1]] = op[2];
    if (opcode == kOpFunction && !in_functions) {
      in_functions = true;
      if (!float_constants || !type_float || !type_vec4) return {};
      for (size_t k = 0; k < ids.size(); ++k) {
        if (known[k / 4].keep >> (k % 4) & 1) continue;
        ids[k] = bound++;
        Append(module, kOpConstant, {type_float, ids[k], std::bit_cast<uint32_t>(known[k / 4].values[k % 4])});
      }
    }
    if ((opcode == kOpAccessChain || opcode == kOpInBoundsAccessChain) && size == 6 && op[2] == float_constants) {
      if (const auto at = integers.find(op[4]); at != integers.end()) {
        for (uint32_t k = 0; k < known.size(); ++k) if (known[k].place == at->second) chains[op[1]] = k;
      }
    }
    if (const auto chain = opcode == kOpLoad ? chains.find(op[2]) : chains.end(); chain != chains.end() && op[0] == type_vec4) {
      const size_t start = module.size();
      module.insert(module.end(), words + i, words + i + size);
      uint32_t last = module[start + 2] = bound++;
      for (uint32_t c = 0; c < 4; ++c) {
        const uint32_t id = ids[chain->second * 4 + c];
        if (!id) continue;
        Append(module, kOpCompositeInsert, {type_vec4, bound, id, last, c});
        last = bound++;
      }
      // The last one is the value the rest of the module knows.
      if (last == module[start + 2]) module[start + 2] = op[1];
      else module[module.size() - 4] = op[1];
      folded = true;
    } else {
      module.insert(module.end(), words + i, words + i + size);
    }
    i += size;
  }
  module[3] = bound;
  return folded ? module : std::vector<uint32_t>();
}

namespace {

// Walks the module: what reads those blocks goes to `asked` (answers null), or is written as the answer.
bool WalkAsked(const uint32_t* words, size_t word_count, std::vector<AskedWord>& asked, const std::vector<uint32_t>* answers,
               bool implicit, std::vector<uint32_t>& module) {
  constexpr uint32_t kOpBitFieldS = 202, kOpBitFieldU = 203, kOpAnd = 199, kOpBitcast = 124, kOpCopyObject = 83, kOpComposite = 80,
                     kOpDPdxCoarse = 213, kOpDPdyCoarse = 214, kOpTimesScalar = 142, kOpFMul = 133, kOpExtInst = 12, kOpConvertSToF = 111,
                     kOpSampleImplicit = 87, kOpSampleExplicit = 88, kGrad = 4, kExp2 = 29;
  // Of XeSystemConstants (SpirvShaderTranslator::SystemConstants), by member.
  constexpr uint32_t kFlags = 0, kScaled = 16, kSigns = 17, kSwizzles = 18, kExpBias = 23, kScale = 36;
  if (word_count < kHeaderWords) return false;
  uint32_t bound = words[3], type_int = 0, type_uint = 0, type_float = 0;
  uint32_t variables[3] = {}, structs[3] = {};
  std::unordered_map<uint32_t, uint32_t> pointees, constants, variable_types;
  std::unordered_map<uint64_t, uint32_t> offsets;
  struct Place { AskedWord::Block block; uint32_t word, member; };
  std::unordered_map<uint32_t, Place> chains, loads;
  std::unordered_map<uint32_t, uint32_t> zero, derivative, coordinate_x, coordinate_y;  // see `implicit`
  std::unordered_map<uint64_t, uint32_t> made;  // type and value -> constant
  std::vector<uint32_t> head, body;
  bool in_functions = false;
  auto constant = [&](uint32_t type, uint32_t value) {
    uint32_t& id = made[uint64_t(type) << 32 | value];
    if (!id) {
      id = bound++;
      Append(head, kOpConstant, {type, id, value});
    }
    return id;
  };
  // The place in `asked` of these bits: added, or found with its answer.
  auto ask = [&](const Place& place, uint32_t bits, uint32_t& value) {
    for (size_t k = 0; k < asked.size(); ++k) {
      if (asked[k].block != place.block || asked[k].word != place.word) continue;
      if (!answers) return asked[k].bits |= bits, false;
      value = (*answers)[k];
      return (asked[k].bits & bits) == bits;
    }
    if (!answers) asked.push_back({place.block, place.word, bits});
    return false;
  };
  auto wanted = [&](const Place& place) {
    if (place.block == AskedWord::kBoolLoop) return true;
    if (place.block == AskedWord::kFetch) return place.word % 6 == 3 || place.word % 6 == 4;
    return place.member == kFlags || place.member == kScaled || place.member == kSigns || place.member == kSwizzles;
  };
  for (size_t i = kHeaderWords; i < word_count;) {
    const uint32_t opcode = words[i] & 0xFFFF, size = words[i] >> 16;
    if (!size || i + size > word_count) return false;
    const uint32_t* op = words + i + 1;
    if (opcode == kOpName && size >= 3) {
      const std::string name = ReadString(op + 1, size - 2);
      if (name == "xe_uniform_system_constants") variables[0] = op[0];
      if (name == "xe_uniform_bool_loop_constants") variables[1] = op[0];
      if (name == "xe_uniform_fetch_constants") variables[2] = op[0];
    }
    if (opcode == kOpMemberDecorate && size == 5 && op[2] == kDecorationOffset) offsets[uint64_t(op[0]) << 32 | op[1]] = op[3];
    if (opcode == kOpTypeFloat && op[1] == 32) type_float = op[0];
    if (opcode == kOpTypeInt && op[1] == 32) (op[2] ? type_int : type_uint) = op[0];
    if (opcode == kOpTypePointer) pointees[op[0]] = op[2];
    if (opcode == kOpConstant && size == 4) constants[op[1]] = op[2];
    if (opcode == kOpVariable && !in_functions) variable_types[op[1]] = op[0];
    if (opcode == kOpFunction && !in_functions) {
      in_functions = true;
      for (uint32_t b = 0; b < 3; ++b) if (variables[b]) structs[b] = pointees[variable_types[variables[b]]];
      if (!type_int || !type_uint || !type_float) return false;
    }
    if (!in_functions) {
      head.insert(head.end(), words + i, words + i + size);
      i += size;
      continue;
    }
    bool written = false;
    auto answer = [&](uint32_t value) {
      Append(body, kOpCopyObject, {op[0], op[1], constant(op[0], value)});
      written = true;
    };
    auto known = [&](uint32_t id, uint32_t& value) {
      const auto at = constants.find(id);
      return at != constants.end() && (value = at->second, true);
    };
    if ((opcode == kOpAccessChain || opcode == kOpInBoundsAccessChain) && size >= 5) {
      for (uint32_t b = 0; b < 3; ++b) {
        if (!variables[b] || op[2] != variables[b]) continue;
        uint32_t index[3] = {}, count = size - 4;
        bool fixed = count <= 3;
        for (uint32_t k = 0; k < count && fixed; ++k) fixed = known(op[3 + k], index[k]);
        const auto offset = offsets.find(uint64_t(structs[b]) << 32 | index[0]);
        if (fixed && offset != offsets.end()) {
          chains[op[1]] = {AskedWord::Block(b), offset->second / 4 + (count == 3 ? index[1] * 4 + index[2] : index[1]), index[0]};
        }
      }
    } else if (opcode == kOpLoad) {
      if (const auto chain = chains.find(op[2]); chain != chains.end()) {
        const Place& place = chain->second;
        if (op[0] == type_float) {
          uint32_t value = 0;
          if (place.block == AskedWord::kSystem && (place.member == kExpBias || place.member == kScale) && ask(place, ~0u, value)) answer(value);
        } else if ((op[0] == type_uint || op[0] == type_int) && wanted(place)) {
          loads[op[1]] = place;
        }
      }
    } else if (opcode == kOpBitcast) {
      if (const auto load = loads.find(op[2]); load != loads.end() && (op[0] == type_int || op[0] == type_uint)) loads[op[1]] = load->second;
    } else if (opcode == kOpAnd || opcode == kOpBitFieldS || opcode == kOpBitFieldU) {
      const auto load = loads.find(op[2]);
      uint32_t first = 0, count = 0, value = 0;
      if (load != loads.end() && known(op[3], first)) {
        if (opcode == kOpAnd) {
          if (ask(load->second, first, value)) answer(value & first);
        } else if (known(op[4], count) && count && first + count <= 32) {
          const uint32_t bits = count == 32 ? ~0u : (1u << count) - 1;
          if (ask(load->second, bits << first, value)) {
            uint32_t field = value >> first & bits;
            if (opcode == kOpBitFieldS && field >> (count - 1) & 1) field |= ~bits;
            if (!field) zero[op[1]] = 1;
            answer(field);
          }
        }
      }
    }
    if (implicit && answers && !written) {
      // zero: 1 a value that is 0, 2 the scale that makes 1.
      if (opcode == kOpConvertSToF && zero.count(op[2])) zero[op[1]] = 1;
      if (opcode == kOpFMul && zero.count(op[2]) && zero[op[2]] == 1) zero[op[1]] = 1;
      if (opcode == kOpExtInst && size == 6 && op[3] == kExp2 && zero.count(op[4]) && zero[op[4]] == 1) zero[op[1]] = 2;
      if (opcode == kOpComposite && size >= 5) coordinate_x[op[1]] = op[2], coordinate_y[op[1]] = op[3];
      if (opcode == kOpDPdxCoarse || opcode == kOpDPdyCoarse) derivative[op[1]] = op[2] | (opcode == kOpDPdyCoarse ? 0x80000000u : 0);
      if (opcode == kOpTimesScalar && derivative.count(op[2]) && zero.count(op[3]) && zero[op[3]] == 2) derivative[op[1]] = derivative[op[2]] | 0x40000000u;
      if (opcode == kOpSampleExplicit && size == 8 && op[4] == kGrad) {
        const auto x = derivative.find(op[5]), y = derivative.find(op[6]);
        constexpr uint32_t kId = 0x3FFFFFFF;
        if (x != derivative.end() && y != derivative.end() && x->second >> 30 == 1 && y->second >> 30 == 3 && (x->second & kId) == (y->second & kId)) {
          const auto cx = coordinate_x.find(x->second & kId), sx = coordinate_x.find(op[3]);
          if (cx != coordinate_x.end() && sx != coordinate_x.end() && cx->second == sx->second && coordinate_y[cx->first] == coordinate_y[sx->first]) {
            Append(body, kOpSampleImplicit, {op[0], op[1], op[2], op[3]});
            written = true;
          }
        }
      }
    }
    if (!written) body.insert(body.end(), words + i, words + i + size);
    i += size;
  }
  if (!answers) return true;
  module.assign(words, words + kHeaderWords);
  module[3] = bound;
  module.insert(module.end(), head.begin(), head.end());
  module.insert(module.end(), body.begin(), body.end());
  return true;
}

}  // namespace

std::vector<AskedWord> AskedWords(const uint32_t* words, size_t word_count) {
  std::vector<AskedWord> asked;
  std::vector<uint32_t> none;
  if (!WalkAsked(words, word_count, asked, nullptr, false, none)) asked.clear();
  return asked;
}

std::vector<uint32_t> AnswerWords(const uint32_t* words, size_t word_count, const std::vector<AskedWord>& asked,
                                  const std::vector<uint32_t>& answers, bool implicit) {
  std::vector<AskedWord> known = asked;
  std::vector<uint32_t> module;
  if (!WalkAsked(words, word_count, known, &answers, implicit, module)) module.clear();
  return module;
}

std::vector<uint32_t> KnownProducts(const uint32_t* words, size_t word_count, uint32_t& changed) {
  constexpr uint32_t kOpConstant = 43, kOpComposite = 44, kOpNull = 46, kOpFMul = 133, kOpFNegate = 127, kOpExtInst = 12, kOpFOrdEqual = 180, kOpSelect = 169;
  constexpr uint32_t kFAbs = 4, kNMin = 79;
  changed = 0;
  if (word_count < kHeaderWords) return {};
  std::vector<uint32_t> module(words, words + kHeaderWords);
  module.reserve(word_count + word_count / 4);
  uint32_t bound = words[3];
  struct Pair { uint32_t a, b, type; };
  std::unordered_map<uint32_t, Pair> products, least, equal;
  std::unordered_map<uint32_t, uint32_t> bare;  // |x| and -x -> x
  std::unordered_map<uint32_t, bool> zero;
  const auto strip = [&](uint32_t id) { for (auto at = bare.find(id); at != bare.end(); at = bare.find(id)) id = at->second; return id; };
  for (size_t i = kHeaderWords; i < word_count;) {
    const uint32_t opcode = words[i] & 0xFFFF, size = words[i] >> 16;
    if (!size || i + size > word_count) return {};
    const uint32_t* op = words + i + 1;
    if (opcode == kOpConstant && size == 4) zero[op[1]] = !op[2];
    if (opcode == kOpNull) zero[op[1]] = true;
    if (opcode == kOpComposite) {
      bool all = true;
      for (uint32_t k = 2; k + 1 < size; ++k) if (const auto at = zero.find(op[k]); at == zero.end() || !at->second) all = false;
      zero[op[1]] = all;
    }
    if (opcode == kOpFMul) products[op[1]] = {op[2], op[3], op[0]};
    if (opcode == kOpFNegate) bare[op[1]] = op[2];
    if (opcode == kOpExtInst && size == 6 && op[3] == kFAbs) bare[op[1]] = op[4];
    if (opcode == kOpExtInst && size == 7 && op[3] == kNMin) least[op[1]] = {op[4], op[5], 0};
    if (opcode == kOpFOrdEqual) equal[op[1]] = {op[2], op[3], op[0]};
    if (opcode == kOpSelect) {
      const auto product = products.find(op[4]);
      const auto is = equal.find(op[2]);
      const auto min = is == equal.end() ? least.end() : least.find(is->second.a);
      if (product != products.end() && min != least.end() && is->second.b == op[3] && zero.count(op[3]) && zero[op[3]] &&
          strip(min->second.a) == strip(product->second.a) && strip(min->second.b) == strip(product->second.b)) {
        const uint32_t a = product->second.a, b = product->second.b, id = bound;
        bound += 4;
        Append(module, kOpFOrdEqual, {is->second.type, id, b, op[3]});
        Append(module, kOpFOrdEqual, {is->second.type, id + 1, a, op[3]});
        Append(module, kOpSelect, {op[0], id + 2, id, op[3], a});
        Append(module, kOpSelect, {op[0], id + 3, id + 1, op[3], b});
        Append(module, kOpFMul, {op[0], op[1], id + 2, id + 3});
        ++changed;
        i += size;
        continue;
      }
    }
    module.insert(module.end(), words + i, words + i + size);
    i += size;
  }
  module[3] = bound;
  return changed ? module : std::vector<uint32_t>();
}

}  // namespace native_x_renderer::spirv
