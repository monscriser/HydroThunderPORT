#pragma once
// The Windows package of a version (A8): a ZIP with the folder the player has, plus data/package.txt, the list of its
// files. The ZIP's own hash comes from the signed list, so everything inside is as authentic as that list.
//
//   hydrothunder-package 1
//   version 2.0.1
//   <sha256> <bytes> <path>
#include <algorithm>
#include <functional>
#include <map>
#include <set>

#include "ht_update_manifest.h"
#include "ht_update_swap.h"
#include "ht_png.h"

namespace ht::update {
inline constexpr const char* kPackageList = "data/package.txt";
inline constexpr const char* kDefaults = "data/hydrothunder.toml";  // the player may have made it their own

inline std::string Hash(const void* data, size_t size) {
  detail::Sha256 hash;
  Digest digest{};
  auto* at = static_cast<const unsigned char*>(data);
  bool good = hash.Open();
  for (size_t left = size; good && left;) {
    const auto part = unsigned(std::min<size_t>(left, 1 << 20));
    good = hash.Add(const_cast<unsigned char*>(at), part);
    at += part;
    left -= part;
  }
  if (!good || !hash.Finish(digest)) throw std::runtime_error("The download is damaged.");
  std::string text;
  for (const auto byte : digest) {
    text += "0123456789abcdef"[byte >> 4];
    text += "0123456789abcdef"[byte & 15];
  }
  return text;
}
inline std::string Slurp(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  std::string data;
  if (in) {
    in.seekg(0, std::ios::end);
    data.resize(size_t(std::max<std::streamoff>(in.tellg(), 0)));
    in.seekg(0);
    in.read(data.data(), std::streamsize(data.size()));
  }
  return in ? data : std::string();
}
inline std::string Lower(std::string text) {
  for (char& c : text) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
  return text;
}

// A plain path inside the program's own files, never in the player's: saves, game, textures, copies and settings.
inline bool ManagedPath(const std::string& path) {
  if (path == "HydroThunder.exe" || path == "Launcher-Config.exe" || path == "recomplauncher.json") return true;
  if (!path.starts_with("data/") || path.size() > 200) return false;
  static const std::set<std::string> kPlayer{"game_data", "user_data", "hd_textures", "mods", "save_backups", "update", "logs",
                                             "library", "shader_cache", "cache_windows", "cache_linux", "_to_delete"};
  static const std::set<std::string> kDevices{"con", "prn", "aux", "nul"};
  size_t at = 5;
  for (int depth = 0;; ++depth) {
    const auto stop = path.find('/', at);
    const auto part = Lower(path.substr(at, stop == path.npos ? path.npos : stop - at));
    if (part.empty() || part.front() == '.' || part.back() == '.' || part.back() == ' ' ||
        part.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789 ._-+()") != part.npos)
      return false;
    const auto name = part.substr(0, part.find('.'));
    if (kDevices.contains(name) || (name.size() == 4 && (name.starts_with("com") || name.starts_with("lpt")))) return false;
    if (depth == 0 && kPlayer.contains(part)) return false;
    if (stop == path.npos) return true;
    at = stop + 1;
  }
}

struct PackageList {
  struct File {
    std::string sha256;
    uint64_t bytes;
  };
  std::string version;
  std::map<std::string, File> files;  // without the list itself

  static std::optional<PackageList> Read(const std::string& text) {
    PackageList list;
    std::set<std::string> seen;
    size_t at = 0;
    for (int number = 0; at < text.size(); ++number) {
      const auto stop = text.find('\n', at);
      if (stop == text.npos) return {};
      const auto line = text.substr(at, stop - at);
      at = stop + 1;
      if (number == 0) {
        if (line != "hydrothunder-package 1") return {};
      } else if (number == 1) {
        if (!line.starts_with("version ") || !ParseStable(std::string_view(line).substr(8))) return {};
        list.version = line.substr(8);
      } else {
        const auto space = line.find(' ', 65);
        if (line.size() < 68 || line[64] != ' ' || space == line.npos ||
            line.substr(0, 64).find_first_not_of("0123456789abcdef") != line.npos)
          return {};
        File file{line.substr(0, 64), 0};
        const auto *begin = line.data() + 65, *end = line.data() + space;
        const auto [stopped, error] = std::from_chars(begin, end, file.bytes);
        const auto path = line.substr(space + 1);
        if (error != std::errc{} || stopped != end || !ManagedPath(path) || path == kPackageList ||
            !seen.insert(Lower(path)).second)
          return {};
        list.files[path] = file;
      }
    }
    if (list.files.empty()) return {};
    return list;
  }
};

// Raw DEFLATE (RFC 1951) into a buffer of a known size. False for anything that is not exactly that.
class Inflate {
 public:
  static bool Run(std::string_view in, std::string& out) {
    Inflate work(in, out);
    try {
      for (bool last = false; !last;) {
        last = work.Bits(1);
        const auto kind = work.Bits(2);
        if (kind == 0) work.Stored();
        else if (kind == 1) work.Fixed();
        else if (kind == 2) work.Dynamic();
        else return false;
      }
    } catch (int) {
      return false;
    }
    return work.put_ == out.size();
  }

 private:
  struct Codes {
    static constexpr int kFast = 10;
    uint16_t count[16] = {}, symbol[288] = {};
    uint16_t fast[1 << kFast] = {};  // by the next bits: symbol << 4 | length, 0 for the longer codes
    void Build(const uint8_t* length, int n) {
      std::fill(count, count + 16, 0);
      for (int i = 0; i < n; ++i) ++count[length[i]];
      int left = 1;
      for (int bits = 1; bits < 16; ++bits)
        if ((left = left * 2 - count[bits]) < 0) throw 0;
      uint16_t offset[16] = {};
      for (int bits = 1; bits < 15; ++bits) offset[bits + 1] = uint16_t(offset[bits] + count[bits]);
      for (int i = 0; i < n; ++i)
        if (length[i]) symbol[offset[length[i]]++] = uint16_t(i);
      std::fill(std::begin(fast), std::end(fast), uint16_t(0));
      unsigned code = 0, index = 0;
      for (int bits = 1; bits <= kFast; ++bits, code <<= 1)
        for (int i = 0; i < count[bits]; ++i, ++code) {
          unsigned turned = 0;  // codes come with their first bit lowest
          for (int b = 0; b < bits; ++b) turned |= (code >> b & 1) << (bits - 1 - b);
          const auto entry = uint16_t(symbol[index++] << 4 | bits);
          for (unsigned at = turned; at < 1u << kFast; at += 1u << bits) fast[at] = entry;
        }
    }
  };
  Inflate(std::string_view in, std::string& out) : in_(in), out_(out) {}
  void Fill() {
    while (held_ <= 56 && get_ < in_.size()) {
      buffer_ |= uint64_t(uint8_t(in_[get_++])) << held_;
      held_ += 8;
    }
  }
  unsigned Bits(int need) {
    if (held_ < need) Fill();
    if (held_ < need) throw 0;
    const unsigned value = unsigned(buffer_) & ((1u << need) - 1);
    buffer_ >>= need;
    held_ -= need;
    return value;
  }
  int Symbol(const Codes& codes) {
    if (held_ < 15) Fill();
    if (const unsigned entry = codes.fast[buffer_ & ((1u << Codes::kFast) - 1)]; entry && int(entry & 15) <= held_) {
      buffer_ >>= entry & 15;
      held_ -= int(entry & 15);
      return int(entry >> 4);
    }
    int code = 0, first = 0, index = 0;
    for (int bits = 1; bits < 16; ++bits) {
      code |= int(Bits(1));
      const int count = codes.count[bits];
      if (code - count < first) return codes.symbol[index + code - first];
      index += count;
      first = (first + count) * 2;
      code *= 2;
    }
    throw 0;
  }
  void Put(char byte) {
    if (put_ == out_.size()) throw 0;
    out_[put_++] = byte;
  }
  void Stored() {
    get_ -= size_t(held_ / 8);  // whole bytes read ahead
    buffer_ = 0;
    held_ = 0;
    if (in_.size() - get_ < 4) throw 0;
    const auto byte = [&](size_t i) { return unsigned(uint8_t(in_[get_ + i])); };
    const unsigned size = byte(0) | byte(1) << 8, check = byte(2) | byte(3) << 8;
    get_ += 4;
    if (size != (~check & 0xFFFF) || in_.size() - get_ < size || out_.size() - put_ < size) throw 0;
    std::copy_n(in_.data() + get_, size, out_.data() + put_);
    get_ += size;
    put_ += size;
  }
  void Block(const Codes& lengths, const Codes& distances) {
    static constexpr uint16_t kBase[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                         31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t kExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t kFar[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t kFarExtra[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                            6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
      int symbol = Symbol(lengths);
      if (symbol < 256) {
        Put(char(symbol));
        continue;
      }
      if (symbol == 256) return;
      if ((symbol -= 257) >= 29) throw 0;
      const unsigned size = kBase[symbol] + Bits(kExtra[symbol]);
      const int reach = Symbol(distances);
      if (reach >= 30) throw 0;
      const size_t distance = kFar[reach] + Bits(kFarExtra[reach]);
      if (distance > put_) throw 0;
      if (size > out_.size() - put_) throw 0;
      char* to = out_.data() + put_;
      for (unsigned i = 0; i < size; ++i) to[i] = to[int64_t(i) - int64_t(distance)];
      put_ += size;
    }
  }
  void Fixed() {
    uint8_t length[288];
    for (int i = 0; i < 288; ++i) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    Codes lengths, distances;
    lengths.Build(length, 288);
    std::fill(length, length + 30, 5);
    distances.Build(length, 30);
    Block(lengths, distances);
  }
  void Dynamic() {
    static constexpr uint8_t kOrder[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int literal = int(Bits(5)) + 257, distance = int(Bits(5)) + 1, codes = int(Bits(4)) + 4;
    if (literal > 286 || distance > 30) throw 0;
    uint8_t length[320] = {};
    for (int i = 0; i < codes; ++i) length[kOrder[i]] = uint8_t(Bits(3));
    Codes lengths, distances;
    lengths.Build(length, 19);
    std::fill(length, length + 320, 0);
    for (int i = 0; i < literal + distance;) {
      const int symbol = Symbol(lengths);
      if (symbol < 16) {
        length[i++] = uint8_t(symbol);
        continue;
      }
      if (symbol == 16 && !i) throw 0;
      const uint8_t value = symbol == 16 ? length[i - 1] : 0;
      int repeat = symbol == 16 ? 3 + int(Bits(2)) : symbol == 17 ? 3 + int(Bits(3)) : 11 + int(Bits(7));
      if (i + repeat > literal + distance) throw 0;
      while (repeat--) length[i++] = value;
    }
    if (!length[256]) throw 0;
    distances.Build(length + literal, distance);
    lengths.Build(length, literal);
    Block(lengths, distances);
  }

  std::string_view in_;
  std::string& out_;
  size_t get_ = 0, put_ = 0;
  uint64_t buffer_ = 0;
  int held_ = 0;
};

// The few kinds of ZIP our packages use: stored or deflate, no encryption, no ZIP64.
class Zip {
 public:
  explicit Zip(const fs::path& file) : in_(file, std::ios::binary) {
    in_.seekg(0, std::ios::end);
    const auto size = uint64_t(std::max<std::streamoff>(in_.tellg(), 0));
    const auto tail_size = std::min<uint64_t>(size, 65557);
    const auto tail = Part(size - tail_size, tail_size);
    const auto end = tail.rfind("PK\5\6");
    if (end == tail.npos || tail.size() - end < 22) Bad();
    const auto count = Number(tail, end + 10, 2), bytes = Number(tail, end + 12, 4), start = Number(tail, end + 16, 4);
    if (start + bytes > size || count > 4096) Bad();
    const auto list = Part(start, bytes);
    size_t at = 0;
    for (uint64_t i = 0; i < count; ++i) {
      if (list.size() - at < 46 || list.compare(at, 4, "PK\1\2")) Bad();
      const Entry entry{Number(list, at + 10, 2), Number(list, at + 20, 4), Number(list, at + 24, 4), Number(list, at + 42, 4),
                        (Number(list, at + 38, 4) >> 28) == 0xA, Number(list, at + 16, 4)};
      const auto name_size = Number(list, at + 28, 2), rest = Number(list, at + 30, 2) + Number(list, at + 32, 2);
      if ((Number(list, at + 8, 2) & 1) || (entry.method != 0 && entry.method != 8) || list.size() - at - 46 < name_size + rest)
        Bad();
      const auto name = list.substr(at + 46, name_size);
      at += 46 + name_size + rest;
      if (!name.empty() && name.back() == '/') continue;
      if (!entries_.emplace(name, entry).second) Bad();
    }
  }
  std::vector<std::string> Names() const {
    std::vector<std::string> names;
    for (const auto& [name, entry] : entries_) names.push_back(name);
    return names;
  }
  uint64_t Size(const std::string& name) const { const auto it = entries_.find(name); return it == entries_.end() ? 0 : it->second.size; }
  uint64_t Packed(const std::string& name) const { const auto it = entries_.find(name); return it == entries_.end() ? 0 : it->second.packed; }
  bool Link(const std::string& name) const { const auto it = entries_.find(name); return it != entries_.end() && it->second.link; }
  std::string Read(const std::string& name, uint64_t limit) {
    const auto found = entries_.find(name);
    if (found == entries_.end() || found->second.size > limit) Bad();
    const auto& entry = found->second;
    const auto head = Part(entry.offset, 30);
    if (head.compare(0, 4, "PK\3\4")) Bad();
    auto data = Part(entry.offset + 30 + Number(head, 26, 2) + Number(head, 28, 2), entry.packed);
    if (entry.method == 0 && entry.packed != entry.size) Bad();
    std::string out;
    if (entry.method == 0) out = std::move(data);
    else { out.resize(size_t(entry.size)); if (!Inflate::Run(data, out)) Bad(); }
    if (png::Crc(0, reinterpret_cast<const uint8_t*>(out.data()), out.size()) != entry.sum) Bad();
    return out;
  }

 private:
  struct Entry {
    uint64_t method, packed, size, offset;
    bool link;
    uint64_t sum;
  };
  [[noreturn]] static void Bad() { throw std::runtime_error("The update package is not valid."); }
  static uint64_t Number(const std::string& data, size_t at, int bytes) {
    uint64_t value = 0;
    for (int i = 0; i < bytes; ++i) value |= uint64_t(uint8_t(data[at + size_t(i)])) << (8 * i);
    return value;
  }
  std::string Part(uint64_t at, uint64_t size) {
    if (size > (uint64_t(1) << 30)) Bad();
    std::string data(size_t(size), '\0');
    in_.clear();
    in_.seekg(std::streamoff(at));
    if (!in_.read(data.data(), std::streamsize(size))) Bad();
    return data;
  }
  std::ifstream in_;
  std::map<std::string, Entry> entries_;
};

inline bool Linked(const fs::path& root, const fs::path& path) {
  auto at = root;
  std::error_code error;
  for (const auto& part : path) {
    at /= part;
    const auto kind = fs::symlink_status(at, error).type();
    if (kind != fs::file_type::not_found && kind != fs::file_type::regular && kind != fs::file_type::directory) return true;
  }
  return false;
}

// Checks every file of the package and leaves in <update>/new only what differs from the installation. A program file
// the player changed is copied to <update>/changed-<version> before it is replaced; their own settings stay in place.
inline Journal PreparePackage(const fs::path& package, const std::string& version, const std::string& installed_version,
                              const fs::path& root, const fs::path& update, const std::string& program,
                              const std::function<bool(double)>& progress) {
  Zip zip(package);
  const auto text = zip.Read(kPackageList, 1 << 20);
  const auto list = PackageList::Read(text);
  const auto names = zip.Names();
  if (!list || list->version != version || names.size() != list->files.size() + 1 || !list->files.contains(program))
    throw std::runtime_error("The update package is not valid.");
  const auto old = PackageList::Read(Slurp(root / kPackageList));
  Journal journal{"ready", installed_version, version, program, {}};
  fs::remove_all(update / "new");
  const auto stage = [&](const std::string& name, const std::string& data, char kind) {
    const auto file = update / "new" / U8Path(name);
    fs::create_directories(file.parent_path());
    WriteDurable(file, data);
    journal.changes.push_back({kind, name});
  };
  double done = 0;
  for (const auto& [name, file] : list->files) {
    if (!progress(done++ / double(list->files.size()))) return {};
    const auto path = U8Path(name);
    const auto data = zip.Read(name, file.bytes);
    if (data.size() != file.bytes || Hash(data.data(), data.size()) != file.sha256)
      throw std::runtime_error("The download is damaged.");
    if (Linked(root, path)) throw std::runtime_error("Updates are not available in this installation.");
    const auto installed = root / path;
    if (!fs::exists(installed)) {
      stage(name, data, 'a');
      continue;
    }
    const auto present = Slurp(installed);
    const auto hash = Hash(present.data(), present.size());
    if (hash == file.sha256) continue;
    const auto known = old ? old->files.find(name) : decltype(old->files.find(name)){};
    if (!old || known == old->files.end() || known->second.sha256 != hash) {
      if (name == kDefaults) continue;
      const auto copy = update / ("changed-" + installed_version) / path;
      fs::create_directories(copy.parent_path());
      fs::copy_file(installed, copy, fs::copy_options::overwrite_existing);
    }
    stage(name, data, 'r');
  }
  if (old)
    for (const auto& [name, file] : old->files) {
      if (list->files.contains(name) || name == kDefaults) continue;
      const auto present = Slurp(root / U8Path(name));
      if (fs::exists(root / U8Path(name)) && Hash(present.data(), present.size()) == file.sha256)
        journal.changes.push_back({'x', name});
    }
  stage(kPackageList, text, fs::exists(root / kPackageList) ? 'r' : 'a');
  // The two programs the player opens go last: until then they can undo everything.
  std::stable_partition(journal.changes.begin(), journal.changes.end(),
                        [](const auto& change) { return change.path.find('/') != std::string::npos; });
  return journal;
}
}  // namespace ht::update
