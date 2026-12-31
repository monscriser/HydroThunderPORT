// NativeXRenderer (UFC3MONS) - see hd_textures.h.

#include "draw.h"
#include "hd_textures.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/hash.h>
#include <rex/logging.h>
#include <rex/math.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>

REXCVAR_DEFINE_STRING(native_x_renderer_hd_textures, "", "NativeXRenderer",
                      "UFC3MONS: folder of an HD texture pack (empty: the game's own textures)");
REXCVAR_DEFINE_STRING(native_x_renderer_button_icons, "", "NativeXRenderer",
                      "UFC3MONS: folder of replacement button icons, read before the HD texture pack (empty: the game's own)");
REXCVAR_DEFINE_INT32(native_x_renderer_button_icons_turn, 0, "NativeXRenderer",
                     "HydroThunderPORT: raised by the program after it changed the button icons: they are read again");
REXCVAR_DECLARE(int32_t, native_x_renderer_picture_turn);
REXCVAR_DEFINE_STRING(native_x_renderer_dump_textures, "", "NativeXRenderer",
                      "UFC3MONS: folder that receives the game's textures as DDS files (empty: none)");

REXCVAR_DEFINE_DOUBLE(native_x_renderer_hd_textures_ms, 4.0, "NativeXRenderer",
                      "Time a frame may spend on putting HD textures in place, in milliseconds (one at least)");
REXCVAR_DEFINE_INT32(native_x_renderer_hd_textures_mb, 3072, "NativeXRenderer",
                     "UFC3MONS: most video memory the HD texture pack takes, in MB (and never what the driver says is not free)");
REXCVAR_DEFINE_BOOL(native_x_renderer_hd_ahead, true, "NativeXRenderer",
                    "HydroThunderPORT: the HD textures of a track are read while the game loads it, not when a draw needs them");

namespace native_x_renderer {

using namespace Diligent;
namespace xenos = rex::graphics::xenos;
namespace texture_util = rex::graphics::texture_util;

namespace {

constexpr uint32_t FourCC(const char (&text)[5]) {
  return uint32_t(uint8_t(text[0])) | uint32_t(uint8_t(text[1])) << 8 | uint32_t(uint8_t(text[2])) << 16 |
         uint32_t(uint8_t(text[3])) << 24;
}

std::filesystem::path Folder(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

using Files = std::unordered_map<std::string, std::filesystem::path>;

Files List(const std::string& folder) {
  Files files;
  if (folder.empty()) return files;
  std::error_code error;
  for (std::filesystem::recursive_directory_iterator it(Folder(folder), error), end; !error && it != end;
       it.increment(error)) {
    if (it->path().extension() == ".dds") files.emplace(it->path().stem().string(), it->path());
  }
  return files;
}

// The pack's files by texture name, listed once.
struct PackFiles {
  std::string folder = REXCVAR_GET(native_x_renderer_hd_textures);
  Files files = List(folder);
  PackFiles() { REXLOG_INFO("[nxr-hd] {} textures in the pack", files.size()); }
};
PackFiles& Pack() {
  static PackFiles pack;
  return pack;
}

// The button icons, which come before the pack. Listed again when they change (render thread only).
Files& Icons() {
  static Files icons = List(REXCVAR_GET(native_x_renderer_button_icons));
  return icons;
}

std::mutex g_lists;  // the threads that read ahead look in them too

std::optional<std::filesystem::path> Find(const std::string& name) {
  std::lock_guard lock(g_lists);
  if (const auto it = Icons().find(name); it != Icons().end()) return it->second;
  if (const auto it = Pack().files.find(name); it != Pack().files.end()) return it->second;
  return std::nullopt;
}

std::string PackFolder() {
  std::lock_guard lock(g_lists);
  return Pack().folder;
}

std::string NameOf(const char* kind, uint32_t width, uint32_t height, const std::vector<uint32_t>& data) {
  return fmt::format("{:016x}_{}x{}_{}", XXH3_64bits(data.data(), data.size() * 4), width, height, kind);
}

RefCntAutoPtr<ITexture> LoadDds(IRenderDevice* device, const std::vector<char>& data, uint64_t& size) {
  auto word = [&](size_t offset) {
    uint32_t value;
    std::memcpy(&value, data.data() + offset, 4);
    return value;
  };
  if (data.size() < 128 || word(0) != FourCC("DDS ") || word(4) != 124) return {};
  size_t offset = 128;
  TEXTURE_FORMAT format = TEX_FORMAT_UNKNOWN;
  const bool plain = !word(84) && word(88) == 32 && word(92) == 0xFF;  // RGBA, 8 bits each: the launcher's button icons
  if (plain) format = TEX_FORMAT_RGBA8_UNORM;
  if (word(84) == FourCC("DXT1")) format = TEX_FORMAT_BC1_UNORM;
  if (word(84) == FourCC("DXT5")) format = TEX_FORMAT_BC3_UNORM;
  if (word(84) == FourCC("DX10") && data.size() >= 148) {
    offset = 148;
    if (word(128) == 71) format = TEX_FORMAT_BC1_UNORM;  // DXGI_FORMAT values
    if (word(128) == 77) format = TEX_FORMAT_BC3_UNORM;
    if (word(128) == 83) format = TEX_FORMAT_BC5_UNORM;  // the normal maps
    if (word(128) == 98) format = TEX_FORMAT_BC7_UNORM;
  }
  const uint32_t height = word(12), width = word(16), levels = std::max(word(28), 1u);
  if (format == TEX_FORMAT_UNKNOWN || !width || !height || width > 8192 || height > 8192 || (width | height) & 3 ||
      levels > 14 || std::max(width, height) >> (levels - 1) == 0) {
    return {};
  }
  const bool cube = offset == 148 && (word(136) & 4);  // DDS_RESOURCE_MISC_TEXTURECUBE: the faces, each with its levels
  const uint32_t faces = cube ? 6 : 1;
  std::vector<TextureSubResData> sources;
  const size_t first = offset;
  for (uint32_t n = 0; n < levels * faces; ++n) {
    const uint32_t i = n % levels;
    const uint64_t columns = std::max(width >> i, 1u), rows = std::max(height >> i, 1u);
    const uint64_t pitch = plain ? columns * 4 : (columns + 3) / 4 * (format == TEX_FORMAT_BC1_UNORM ? 8 : 16);
    const uint64_t bytes = pitch * (plain ? rows : (rows + 3) / 4);
    if (bytes > data.size() - offset) return {};
    sources.emplace_back(data.data() + offset, pitch);
    offset += size_t(bytes);
  }
  TextureDesc desc;
  desc.Name = "NativeXRenderer HD texture";
  desc.Type = cube ? RESOURCE_DIM_TEX_CUBE : RESOURCE_DIM_TEX_2D_ARRAY;  // what the translated shaders sample
  desc.Width = width;
  desc.Height = height;
  desc.ArraySize = faces;
  desc.MipLevels = levels;
  desc.Format = format;
  desc.Usage = USAGE_IMMUTABLE;
  desc.BindFlags = BIND_SHADER_RESOURCE;
  TextureData initial{sources.data(), levels * faces};
  RefCntAutoPtr<ITexture> texture;
  device->CreateTexture(desc, &initial, &texture);
  size = offset - first;
  return texture;
}

void Dump(const std::filesystem::path& folder, const std::string& name, std::string_view kind, uint32_t width,
          uint32_t height, const std::vector<uint32_t>& data) {
  const std::filesystem::path path = folder / (name + ".dds");
  std::error_code error;
  if (std::filesystem::exists(path, error)) return;
  std::filesystem::create_directories(folder, error);
  std::array<uint32_t, 32> header{};
  header[0] = FourCC("DDS ");
  header[1] = 124;
  header[2] = 0x81007;  // caps, height, width, pixel format, linear size
  header[3] = height * (kind == "cube" ? 6 : 1);  // one face under the other
  header[4] = width;
  header[5] = uint32_t(data.size() * 4);
  header[7] = 1;
  header[19] = 32;
  if (kind == "argb") {
    header[20] = 0x41;  // RGB with alpha
    header[22] = 32;
    header[23] = 0xFF0000;
    header[24] = 0xFF00;
    header[25] = 0xFF;
    header[26] = 0xFF000000;
  } else {
    header[20] = 4;  // FourCC
    header[21] = kind == "dxn" ? FourCC("ATI2") : kind == "bc3" ? FourCC("DXT5") : FourCC("DXT1");
  }
  header[27] = 0x1000;  // texture
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
  file.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size() * 4));
}

}  // namespace

bool HdTexturesOn() {
  static const bool dump = !REXCVAR_GET(native_x_renderer_dump_textures).empty();
  return dump || !Pack().folder.empty() || !Icons().empty();
}

bool HdPackChanged() {
  static int32_t seen = REXCVAR_GET(native_x_renderer_picture_turn);
  const int32_t now = REXCVAR_GET(native_x_renderer_picture_turn);
  if (now == seen || now == -1) return false;
  seen = now;
  if (Pack().folder == REXCVAR_GET(native_x_renderer_hd_textures)) return false;
  {
    std::lock_guard lock(g_lists);
    Pack() = PackFiles();
  }
  ForgetHd();
  return true;
}

bool ButtonIconsChanged() {
  static int32_t seen = REXCVAR_GET(native_x_renderer_button_icons_turn);
  const int32_t now = REXCVAR_GET(native_x_renderer_button_icons_turn);
  if (now == seen) return false;
  seen = now;
  {
    std::lock_guard lock(g_lists);
    Icons() = List(REXCVAR_GET(native_x_renderer_button_icons));
  }
  ForgetHd();  // the same name may hold another drawing now
  REXLOG_INFO("[nxr-hd] button icons read again: {} files", Icons().size());
  return true;
}

std::string HdName(const char* kind, uint32_t width, uint32_t height, const std::vector<uint32_t>& data) {
  const std::string name = NameOf(kind, width, height, data);
  const std::string folder = REXCVAR_GET(native_x_renderer_dump_textures);
  if (!folder.empty()) Dump(Folder(folder), name, kind, width, height, data);
  return Find(name) ? name : std::string();
}

bool HdSource::Replaceable() const {
  const bool plain = format == xenos::TextureFormat::k_8_8_8_8;  // the interface's pictures, the loading screens
  const bool bc1 = format == xenos::TextureFormat::k_DXT1;
  const bool other = format == xenos::TextureFormat::k_DXT4_5 || format == xenos::TextureFormat::k_DXN;
  return (bc1 || (!cube && (plain || other))) && std::min(width, height) >= 16;  // the button icons are 64x32
}

const char* HdSource::Kind() const {
  if (cube) return "cube";
  switch (format) {
    case xenos::TextureFormat::k_DXN: return "dxn";  // two 64-bit blocks, as BC3. Its replacement is BC5, read with the same swizzle
    case xenos::TextureFormat::k_DXT4_5: return "bc3";
    case xenos::TextureFormat::k_8_8_8_8: return "argb";
    default: return "bc1";
  }
}

std::vector<uint32_t> HdSource::Linear(const uint8_t* source) const {
  const bool plain = format == xenos::TextureFormat::k_8_8_8_8, bc1 = format == xenos::TextureFormat::k_DXT1;
  const uint32_t block = plain ? 1 : 4, bytes = plain ? 4 : bc1 ? 8 : 16, log2 = plain ? 2 : bc1 ? 3 : 4;
  const uint32_t columns = (width + block - 1) / block, rows = (height + block - 1) / block, faces = cube ? 6 : 1;
  uint32_t left = 0, top = 0, slice = 0;
  if (packed) texture_util::GetPackedMipOffset(width, height, 1, format, 0, left, top, slice);
  std::vector<uint32_t> data(size_t(columns) * rows * (bytes / 4) * faces);
  uint32_t* out = data.data();
  for (uint32_t face = 0; face < faces; ++face, source += face_stride) {
    for (uint32_t y = top; y < top + rows; ++y) {
      for (uint32_t x = left; x < left + columns; ++x, out += bytes / 4) {
        std::memcpy(out, source + (tiled ? size_t(texture_util::GetTiledOffset2D(int32_t(x), int32_t(y), pitch / bytes, log2))
                                         : size_t(y) * pitch + size_t(x) * bytes), bytes);
      }
    }
  }
  for (uint32_t& word : data) word = xenos::GpuSwap(word, endian);
  return data;
}

namespace {

// The files are read by a few threads: first what a draw waits for, then what the game announced.
class HdStore {
 public:
  static HdStore& Get() {
    static HdStore* store = new HdStore;  // never destroyed: its threads wait on it until the program ends
    return *store;
  }

  void Announce(const HdSource& source, std::vector<uint8_t> data) {
    std::lock_guard lock(mutex_);
    const auto now = Clock::now();
    if (now - announced_ > std::chrono::seconds(5)) {  // a new load: what the last one left may go
      ++track_;
      burst_ = 0;
    }
    ++burst_;
    announced_ = now;
    announced_queue_.emplace_back(source, std::move(data));
    Start();
  }

  HdState Ask(IRenderDevice* device, const std::string& name, HdTexturePtr& out) {
    std::unique_lock lock(mutex_);
    auto [it, added] = entries_.try_emplace(name);
    Entry& entry = it->second;
    entry.used = ++turn_;
    entry.track = track_;
    if (added || (entry.queued && !entry.asked)) {
      entry.queued = true;
      asked_queue_.push_back(name);
      Start();
    }
    entry.asked = true;
    if (!entry.made && !entry.data.empty()) Make(device, it, true);
    out = entry.made;
    return entry.made ? HdState::kReady : entry.failed ? HdState::kNone : HdState::kReading;
  }

  void MakeAhead(IRenderDevice* device) {
    const auto start = Clock::now();
    auto elapsed = [&] { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); };
    std::unique_lock lock(mutex_);
    while (!read_.empty()) {
      const std::string name = std::move(read_.front());
      read_.pop_front();
      const auto it = entries_.find(name);
      if (it == entries_.end() || it->second.made || it->second.data.empty()) continue;
      Make(device, it, it->second.asked);
      if (elapsed() >= REXCVAR_GET(native_x_renderer_hd_textures_ms)) break;
    }
    if (count_ && read_.empty() && announced_queue_.empty() && !busy_) {
      REXLOG_INFO("[nxr-hd] ahead: {} replacements ready, {} MB, {:.0f} ms after the last texture the game read; {} MB kept", count_,
                  count_bytes_ >> 20, std::chrono::duration<double, std::milli>(Clock::now() - announced_).count(), total_ >> 20);
      count_ = count_bytes_ = 0;
    }
    if (burst_ >= kTrackLoad && read_.empty() && announced_queue_.empty() && !busy_ && Clock::now() - announced_ > std::chrono::seconds(1)) DropOlder();
  }

  HdLoads Loads() {
    std::lock_guard lock(mutex_);
    return {track_, loads_};
  }

  // Until what was announced is read, or `most_ms`.
  void Wait(uint32_t most_ms) {
    const auto start = Clock::now();
    std::unique_lock lock(mutex_);
    const size_t left = announced_queue_.size();
    if (!left && !busy_) return;
    const bool all = read_all_.wait_for(lock, std::chrono::milliseconds(most_ms), [this] { return announced_queue_.empty() && !busy_; });
    REXLOG_INFO("[nxr-hd] the race waited {:.0f} ms for the last {} textures{}",
                std::chrono::duration<double, std::milli>(Clock::now() - start).count(), left, all ? "" : ": not all came");
  }

  void Forget() {
    std::lock_guard lock(mutex_);
    entries_.clear();
    asked_queue_.clear();
    announced_queue_.clear();
    read_.clear();
    waiting_ = total_ = 0;
    ++generation_;
  }

 private:
  using Clock = std::chrono::steady_clock;
  struct Entry {
    std::vector<char> data;  // the file, until it is in video memory
    HdTexturePtr made;
    uint64_t used = 0, track = 0;
    bool queued = false, asked = false, failed = false;
    bool always = false;  // of the first load
  };
  using Entries = std::unordered_map<std::string, Entry>;
  static constexpr uint32_t kTrackLoad = 64;  // textures read in a row: a place, not a loading picture
  static constexpr uint64_t kMostWaiting = 1024ull << 20;  // files read and not yet in video memory

  // After a load as large as a track or the menus: what nothing draws and this load did not read again was of the last place.
  // Kept, the menus and each track raced added up to 3 GB on a handheld. The first load stays: the game reads it once, at the
  // start, and every race draws from it (the signs, the finish, the display, the boats). Let go, those came back one by one in the race.
  void DropOlder() {
    const uint64_t before = total_;
    const size_t dropped = std::erase_if(entries_, [this](auto& pair) {
      Entry& e = pair.second;
      if (!e.made || e.made.use_count() != 1 || e.track == track_ || e.always) return false;
      total_ -= e.made->size;
      return true;
    });
    REXLOG_INFO("[nxr-hd] load of {} textures over: {} replacements of the last place let go, {} -> {} MB kept", burst_, dropped, before >> 20, total_ >> 20);
    burst_ = 0;
    ++loads_;
  }

  void Start() {
    if (!started_) for (int i = 0; i < 4; ++i) std::thread([this] { Work(); }).detach();
    started_ = true;
    wake_.notify_all();
  }

  void Work() {
    std::unique_lock lock(mutex_);
    for (;;) {
      wake_.wait(lock, [this] { return !asked_queue_.empty() || (!announced_queue_.empty() && waiting_ < kMostWaiting); });
      std::string name;
      ++busy_;
      const uint64_t generation = generation_;
      if (!asked_queue_.empty()) {
        name = std::move(asked_queue_.front());
        asked_queue_.pop_front();
      } else {
        auto [source, data] = std::move(announced_queue_.front());
        announced_queue_.pop_front();
        lock.unlock();
        const auto linear = source.Linear(data.data());
        name = NameOf(source.Kind(), source.width, source.height, linear);
        const bool known = Find(name).has_value();
        lock.lock();
        if (generation != generation_ || !known) {
          if (!--busy_) read_all_.notify_all();
          continue;
        }
        auto [it, added] = entries_.try_emplace(name);
        it->second.used = ++turn_;
        it->second.track = track_;
        it->second.always |= !loads_;
        if (added) it->second.queued = true;
      }
      const auto it = entries_.find(name);
      if (it != entries_.end() && it->second.queued) {
        it->second.queued = false;
        lock.unlock();
        std::vector<char> file = ReadFile(name);
        lock.lock();
        if (const auto now = entries_.find(name); generation == generation_ && now != entries_.end()) {
          now->second.failed = file.empty();
          if (!file.empty()) {
            waiting_ += file.size();
            now->second.data = std::move(file);
            read_.push_back(name);
          }
        }
      }
      if (!--busy_) read_all_.notify_all();
    }
  }

  static std::vector<char> ReadFile(const std::string& name) {
    const auto path = Find(name);
    if (!path) return {};
    std::ifstream file(*path, std::ios::binary | std::ios::ate);
    std::vector<char> data(file ? size_t(file.tellg()) : 0);
    file.seekg(0);
    if (!file.read(data.data(), std::streamsize(data.size()))) data.clear();
    return data;
  }

  // In video memory, within what the pack may take: replacements no texture has any more go first, the oldest before. One only
  // announced takes no place from another of the same track.
  void Make(IRenderDevice* device, Entries::iterator it, bool asked) {
    Entry& entry = it->second;
    const std::vector<char> data = std::move(entry.data);
    entry.data = {};
    waiting_ -= data.size();
    wake_.notify_all();
    uint64_t most = uint64_t(REXCVAR_GET(native_x_renderer_hd_textures_mb)) << 20;
    // By what is free now, not by the size of the card: the GPU of a handheld says it has 2 GB and takes the computer's memory
    // beyond them, and half of that left hundreds of a track's textures out. Some of it stays free for the game and the system.
    if (const auto now = std::chrono::steady_clock::now(); now - asked_free_ > std::chrono::milliseconds(250)) {
      constexpr uint64_t kSpare = 768ull << 20;
      const uint64_t free = FreeVideoMemory();
      const auto& memory = device->GetAdapterInfo().Memory;
      const uint64_t card = memory.LocalMemory + memory.UnifiedMemory;
      room_ = free ? total_ + (free > kSpare ? free - kSpare : 0) : card ? card / 2 : UINT64_MAX;
      room_ = std::max<uint64_t>(room_, 512ull << 20);
      asked_free_ = now;
      if (std::min(most, room_) >> 26 != told_room_) {
        told_room_ = std::min(most, room_) >> 26;
        REXLOG_INFO("[nxr-hd] the pack may take {} MB: {} MB free for the game on this GPU, {} MB its own", std::min(most, room_) >> 20, free >> 20, card >> 20);
      }
    }
    most = std::min(most, room_);
    while (total_ + data.size() > most) {
      auto oldest = entries_.end();
      for (auto other = entries_.begin(); other != entries_.end(); ++other) {
        const Entry& e = other->second;
        if (e.made && e.made.use_count() == 1 && (asked || e.track != track_) &&
            (oldest == entries_.end() || e.used < oldest->second.used)) {
          oldest = other;
        }
      }
      if (oldest == entries_.end()) break;
      total_ -= oldest->second.made->size;
      entries_.erase(oldest);
    }
    if (total_ + data.size() > most) {
      REXLOG_INFO("[nxr-hd] {} left out: the replacements take {} MB already", it->first, total_ >> 20);
      if (asked) entry.failed = true; else entries_.erase(it);
      return;
    }
    auto made = std::make_shared<HdTexture>();
    made->texture = LoadDds(device, data, made->size);
    // A file of the other shape would not fit the binding.
    if (made->texture && (made->texture->GetDesc().Type == RESOURCE_DIM_TEX_CUBE) != it->first.ends_with("_cube")) made->texture.Release();
    if (!made->texture) {
      REXLOG_WARN("[nxr-hd] {} could not be read: the game's own texture stays", it->first);
      entry.failed = true;
      return;
    }
    total_ += made->size;
    ++count_;
    count_bytes_ += made->size;
    entry.made = std::move(made);
  }

  std::mutex mutex_;
  std::condition_variable wake_, read_all_;
  Entries entries_;
  std::deque<std::string> asked_queue_, read_;
  std::deque<std::pair<HdSource, std::vector<uint8_t>>> announced_queue_;
  Clock::time_point announced_{};
  uint64_t turn_ = 0, track_ = 0, generation_ = 0, waiting_ = 0, total_ = 0, count_ = 0, count_bytes_ = 0;
  uint64_t room_ = UINT64_MAX, told_room_ = 0;  // the video memory the pack may take now
  std::chrono::steady_clock::time_point asked_free_{};
  uint32_t busy_ = 0, burst_ = 0, loads_ = 0;
  bool started_ = false;
};

}  // namespace

HdState AskHd(IRenderDevice* device, const std::string& name, HdTexturePtr& out) { return HdStore::Get().Ask(device, name, out); }
HdLoads CountHdLoads() { return HdStore::Get().Loads(); }
void MakeHdAhead(IRenderDevice* device) { HdStore::Get().MakeAhead(device); }
void ForgetHd() { HdStore::Get().Forget(); }
void HdWait(uint32_t most_ms) {
  HdStore::Get().Wait(most_ms);
  WaitOwnShaders(8000);
}

// The files of the game: width, height (2D only), levels, format and size, big endian, and the pixels as the GPU reads them.
void HdAhead(const void* file, uint32_t bytes, bool cube) {
  if (!REXCVAR_GET(native_x_renderer_hd_ahead) || !file || bytes <= 20 || PackFolder().empty()) return;
  const uint8_t* at = static_cast<const uint8_t*>(file);
  auto word = [&](int i) { return uint32_t(at[i * 4]) << 24 | uint32_t(at[i * 4 + 1]) << 16 | uint32_t(at[i * 4 + 2]) << 8 | at[i * 4 + 3]; };
  HdSource source{};
  source.cube = cube;
  source.width = word(0);
  source.height = cube ? word(0) : word(1);
  const uint32_t levels = word(cube ? 1 : 2), format = word(cube ? 2 : 3), size = word(cube ? 3 : 4);
  source.format = xenos::TextureFormat(format & 63);
  source.endian = xenos::Endian(format >> 6 & 3);
  source.tiled = format >> 8 & 1;
  const uint32_t least = std::min(source.width, source.height), most = std::max(source.width, source.height);
  if (!source.tiled || most > 4096 || (source.width & (source.width - 1)) || (source.height & (source.height - 1)) || !source.Replaceable()) return;
  source.packed = levels > 1 && least <= 16;
  const bool plain = source.format == xenos::TextureFormat::k_8_8_8_8;
  const uint32_t block = plain ? 1 : 4, block_bytes = plain ? 4 : source.format == xenos::TextureFormat::k_DXT1 ? 8 : 16;
  source.pitch = rex::align(source.width / block, 32u) * block_bytes;
  source.face_stride = rex::align(source.pitch * rex::align(source.height / block, 32u), 4096u);
  const uint32_t start = cube && size < bytes && bytes - size < 20 ? bytes - size : 20;
  const uint32_t need = cube ? source.face_stride * 6 : source.pitch * rex::align(source.height / block, 32u);
  if (bytes - start < need) return;
  HdStore::Get().Announce(source, {at + start, at + start + need});
}

}  // namespace native_x_renderer
