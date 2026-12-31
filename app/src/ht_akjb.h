#pragma once
// The game's own data trees (databases, screens, templates): "AKJB", version 1, big endian.
// Read into a tree, changed, and written back in memory before the game parses them.
// The files of the game are never changed.
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace ht::akjb {
struct Entry;
struct Value {
  enum Kind : uint32_t { kNull, kInt, kFloat, kBool, kString, kList, kMap, kInt64 };
  uint32_t kind = kNull;
  uint64_t bits = 0;  // int, float, bool and int64 as stored
  std::string text;
  std::vector<Value> list;
  std::vector<Entry> map;  // in the order of the file, which is sorted
  Value();
  Value(const Value&);
  Value(Value&&) noexcept;
  Value& operator=(const Value&);
  Value& operator=(Value&&) noexcept;
  ~Value();
  static Value Int(int32_t v);
  static Value Float(float v);
  static Value Bool(bool v);
  static Value Text(std::string_view v);
  static Value List(std::vector<Value> v = {});
  static Value Map();
  Value* Find(std::string_view key);
  Value* At(std::initializer_list<std::string_view> path);
  Value& Set(std::string_view key, Value value);
};
struct Entry {
  std::string first;
  Value second;
};
inline Value::Value() = default;
inline Value::Value(const Value&) = default;
inline Value::Value(Value&&) noexcept = default;
inline Value& Value::operator=(const Value&) = default;
inline Value& Value::operator=(Value&&) noexcept = default;
inline Value::~Value() = default;
inline Value Value::Int(int32_t v) { Value r; r.kind = kInt; r.bits = uint32_t(v); return r; }
inline Value Value::Float(float v) { Value r; uint32_t b; std::memcpy(&b, &v, 4); r.kind = kFloat; r.bits = b; return r; }
inline Value Value::Bool(bool v) { Value r; r.kind = kBool; r.bits = v; return r; }
inline Value Value::Text(std::string_view v) { Value r; r.kind = kString; r.text = v; return r; }
inline Value Value::List(std::vector<Value> v) { Value r; r.kind = kList; r.list = std::move(v); return r; }
inline Value Value::Map() { Value r; r.kind = kMap; return r; }
inline Value* Value::Find(std::string_view key) {
  for (auto& [name, value] : map) if (name == key) return &value;
  return nullptr;
}
inline Value* Value::At(std::initializer_list<std::string_view> path) {
  Value* v = this;
  for (auto key : path) if (!v || !(v = v->Find(key))) return nullptr;
  return v;
}
inline Value& Value::Set(std::string_view key, Value value) {
  size_t i = 0;
  for (; i < map.size(); ++i) {
    if (map[i].first == key) return map[i].second = std::move(value);
    if (map[i].first > key) break;
  }
  return map.insert(map.begin() + i, Entry{std::string(key), std::move(value)})->second;
}
class Reader {
 public:
  explicit Reader(std::span<const uint8_t> data) : data_(data) {}
  std::optional<Value> Read() {
    uint32_t magic = 0, version = 0;
    if (!U32(magic) || !U32(version) || magic != 0x414B4A42 || version != 1) return {};
    Value v;
    if (!Any(v, 0)) return {};
    return v;
  }
  size_t used() const { return at_; }  // the game leaves what follows the tree alone

 private:
  bool U32(uint32_t& v) {
    if (data_.size() - at_ < 4) return false;
    v = uint32_t(data_[at_]) << 24 | uint32_t(data_[at_ + 1]) << 16 | uint32_t(data_[at_ + 2]) << 8 | data_[at_ + 3];
    at_ += 4;
    return true;
  }
  bool Str(std::string& s) {
    uint32_t n;
    if (!U32(n) || data_.size() - at_ < n) return false;
    s.assign(reinterpret_cast<const char*>(data_.data() + at_), n);
    at_ += n;
    return true;
  }
  bool Any(Value& v, int depth) {
    uint32_t n, low;
    if (depth > 64 || !U32(v.kind)) return false;
    switch (v.kind) {
      case Value::kNull: return true;
      case Value::kInt: case Value::kFloat: if (!U32(n)) return false; v.bits = n; return true;
      case Value::kBool: if (at_ >= data_.size()) return false; v.bits = data_[at_++]; return true;
      case Value::kString: return Str(v.text);
      case Value::kInt64: if (!U32(n) || !U32(low)) return false; v.bits = uint64_t(n) << 32 | low; return true;
      case Value::kList:
        if (!U32(n) || n > data_.size() - at_) return false;
        v.list.resize(n);
        for (auto& x : v.list) if (!Any(x, depth + 1)) return false;
        return true;
      case Value::kMap:
        if (!U32(n) || n > data_.size() - at_) return false;
        v.map.resize(n);
        for (auto& [key, x] : v.map) if (!Str(key) || !Any(x, depth + 1)) return false;
        return true;
    }
    return false;
  }
  std::span<const uint8_t> data_;
  size_t at_ = 0;
};
inline void Put(std::vector<uint8_t>& out, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
}
inline void Put(std::vector<uint8_t>& out, const std::string& s) {
  Put(out, uint32_t(s.size()));
  out.insert(out.end(), s.begin(), s.end());
}
inline void Put(std::vector<uint8_t>& out, const Value& v) {
  Put(out, v.kind);
  switch (v.kind) {
    case Value::kInt: case Value::kFloat: Put(out, uint32_t(v.bits)); break;
    case Value::kBool: out.push_back(uint8_t(v.bits)); break;
    case Value::kString: Put(out, v.text); break;
    case Value::kInt64: Put(out, uint32_t(v.bits >> 32)); Put(out, uint32_t(v.bits)); break;
    case Value::kList: Put(out, uint32_t(v.list.size())); for (const auto& x : v.list) Put(out, x); break;
    case Value::kMap:
      Put(out, uint32_t(v.map.size()));
      for (const auto& [key, x] : v.map) { Put(out, key); Put(out, x); }
      break;
  }
}
inline std::vector<uint8_t> Write(const Value& v) {
  std::vector<uint8_t> out;
  Put(out, 0x414B4A42u);
  Put(out, 1u);
  Put(out, v);
  return out;
}
}  // namespace ht::akjb
