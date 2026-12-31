#pragma once
// Reads JSON: what the mods, their catalogue and the GLB files bring. Never throws; what is not well formed is nothing at
// all. Depth and size are limited because the text comes from outside.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ht::json {
class Value {
 public:
  enum Kind { kNone, kBool, kNumber, kText, kList, kMap } kind = kNone;
  bool flag = false;
  double number = 0;
  std::string text;
  std::vector<Value> list;        // of a list, or of a map
  std::vector<std::string> keys;  // of a map, one for each in `list`

  const Value& operator[](std::string_view key) const {
    for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == key) return list[i];
    return None();
  }
  const Value& operator[](size_t i) const { return i < list.size() ? list[i] : None(); }
  explicit operator bool() const { return kind != kNone; }
  size_t Size() const { return list.size(); }
  std::string Text(const std::string& other = {}) const { return kind == kText ? text : other; }
  double Number(double other = 0) const { return kind == kNumber && std::isfinite(number) ? number : other; }
  // A place in a list, or -1.
  int Index() const { return kind == kNumber && number >= 0 && number < 1e8 && number == std::floor(number) ? int(number) : -1; }
  bool Flag(bool other = false) const { return kind == kBool ? flag : other; }
  // To write one.
  static Value Of(std::string t) { Value v; v.kind = kText; v.text = std::move(t); return v; }
  static Value Of(const char* t) { return Of(std::string(t)); }
  static Value Of(double n) { Value v; v.kind = kNumber; v.number = n; return v; }
  static Value Of(bool b) { Value v; v.kind = kBool; v.flag = b; return v; }
  static Value List() { Value v; v.kind = kList; return v; }
  static Value Map() { Value v; v.kind = kMap; return v; }
  Value& Put(const std::string& key, Value v) {
    for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == key) { list[i] = std::move(v); return *this; }
    keys.push_back(key); list.push_back(std::move(v));
    return *this;
  }
  void Drop(std::string_view key) { for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == key) { keys.erase(keys.begin() + ptrdiff_t(i)); list.erase(list.begin() + ptrdiff_t(i)); return; } }

 private:
  static const Value& None() { static const Value none; return none; }
};

class Reader {
 public:
  explicit Reader(std::string_view text) : p_(text.data()), end_(p_ + text.size()) {
    if (text.starts_with("\xEF\xBB\xBF")) p_ += 3;
  }
  std::optional<Value> Read() {
    Value v;
    if (!Any(v, 0)) return {};
    Space();
    return p_ == end_ ? std::optional(std::move(v)) : std::nullopt;
  }

 private:
  void Space() { while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_; }
  bool Take(char c) { Space(); if (p_ < end_ && *p_ == c) { ++p_; return true; } return false; }
  bool Word(std::string_view w) { if (size_t(end_ - p_) < w.size() || std::string_view(p_, w.size()) != w) return false; p_ += w.size(); return true; }
  static int Hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
  bool Unit(uint32_t& u) {
    if (end_ - p_ < 4) return false;
    u = 0;
    for (int i = 0; i < 4; ++i) { const int h = Hex(*p_++); if (h < 0) return false; u = u << 4 | uint32_t(h); }
    return true;
  }
  bool String(std::string& out) {
    if (!Take('"')) return false;
    while (p_ < end_) {
      const unsigned char c = static_cast<unsigned char>(*p_++);
      if (c == '"') return true;
      if (c < 0x20) return false;
      if (c != '\\') { out += char(c); continue; }
      if (p_ >= end_) return false;
      switch (*p_++) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          uint32_t u, low;
          if (!Unit(u)) return false;
          if (u >= 0xD800 && u < 0xDC00) {
            if (!Word("\\u") || !Unit(low) || low < 0xDC00 || low > 0xDFFF) return false;
            u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
          } else if (u >= 0xDC00 && u < 0xE000) return false;
          if (u < 0x80) out += char(u);
          else if (u < 0x800) { out += char(0xC0 | u >> 6); out += char(0x80 | (u & 63)); }
          else if (u < 0x10000) { out += char(0xE0 | u >> 12); out += char(0x80 | (u >> 6 & 63)); out += char(0x80 | (u & 63)); }
          else { out += char(0xF0 | u >> 18); out += char(0x80 | (u >> 12 & 63)); out += char(0x80 | (u >> 6 & 63)); out += char(0x80 | (u & 63)); }
          break;
        }
        default: return false;
      }
    }
    return false;
  }
  bool Any(Value& v, int depth) {
    if (depth > 64 || ++count_ > 4'000'000) return false;
    Space();
    if (p_ >= end_) return false;
    if (*p_ == '"') { v.kind = Value::kText; return String(v.text); }
    if (*p_ == '{') {
      ++p_;
      v.kind = Value::kMap;
      if (Take('}')) return true;
      do {
        std::string key;
        if (!String(key) || !Take(':')) return false;
        for (const auto& k : v.keys) if (k == key) return false;  // the same name twice: two readers could see two files
        v.keys.push_back(std::move(key));
        v.list.emplace_back();
        if (v.keys.size() > 4096 || !Any(v.list.back(), depth + 1)) return false;
      } while (Take(','));
      return Take('}');
    }
    if (*p_ == '[') {
      ++p_;
      v.kind = Value::kList;
      if (Take(']')) return true;
      do { v.list.emplace_back(); if (!Any(v.list.back(), depth + 1)) return false; } while (Take(','));
      return Take(']');
    }
    if (Word("true")) { v.kind = Value::kBool; v.flag = true; return true; }
    if (Word("false")) { v.kind = Value::kBool; return true; }
    if (Word("null")) return true;
    // Numbers by hand: strtod follows the language of the system.
    const bool minus = *p_ == '-';
    if (minus) ++p_;
    if (p_ >= end_ || *p_ < '0' || *p_ > '9') return false;
    double n = 0;
    while (p_ < end_ && *p_ >= '0' && *p_ <= '9') n = n * 10 + (*p_++ - '0');
    int e = 0;
    if (p_ < end_ && *p_ == '.') for (++p_; p_ < end_ && *p_ >= '0' && *p_ <= '9'; --e) n = n * 10 + (*p_++ - '0');
    if (p_ < end_ && (*p_ == 'e' || *p_ == 'E')) {
      ++p_;
      const bool down = p_ < end_ && *p_ == '-';
      if (p_ < end_ && (*p_ == '-' || *p_ == '+')) ++p_;
      if (p_ >= end_ || *p_ < '0' || *p_ > '9') return false;
      int x = 0;
      while (p_ < end_ && *p_ >= '0' && *p_ <= '9') x = std::min(x * 10 + (*p_++ - '0'), 10000);
      e += down ? -x : x;
    }
    v.kind = Value::kNumber;
    v.number = (minus ? -n : n) * std::pow(10.0, e);
    if (e < -300) v.number = (minus ? -n : n) * std::pow(10.0, e / 2) * std::pow(10.0, e - e / 2);
    return true;
  }
  const char *p_, *end_;
  size_t count_ = 0;
};
inline std::optional<Value> Read(std::string_view text) { return Reader(text).Read(); }
inline std::string Quoted(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (uint8_t(c) < 32) { char code[8]; std::snprintf(code, sizeof code, "\\u%04x", unsigned(uint8_t(c))); out += code; }
    else out += c;
  }
  return out + '"';
}
inline std::string Write(const Value& v, int depth = 0) {
  const std::string gap = "\n" + std::string(size_t(depth + 1) * 2, ' '), end = "\n" + std::string(size_t(depth) * 2, ' ');
  if (v.kind == Value::kBool) return v.flag ? "true" : "false";
  if (v.kind == Value::kText) return Quoted(v.text);
  if (v.kind == Value::kNumber) {
    char text[40];
    if (!std::isfinite(v.number)) return "0";
    std::snprintf(text, sizeof text, v.number == std::floor(v.number) && std::fabs(v.number) < 1e15 ? "%.0f" : "%.9g", v.number);
    for (char* c = text; *c; ++c) if (*c == ',') *c = '.';
    return text;
  }
  if (v.kind != Value::kList && v.kind != Value::kMap) return "null";
  const bool map = v.kind == Value::kMap;
  std::string out = map ? "{" : "[";
  for (size_t i = 0; i < v.list.size(); ++i) out += (i ? "," : "") + gap + (map ? Quoted(v.keys[i]) + ": " : "") + Write(v.list[i], depth + 1);
  return out + (v.list.empty() ? "" : end) + (map ? "}" : "]");
}
}  // namespace ht::json
