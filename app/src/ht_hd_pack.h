#pragma once
// The HD texture pack, downloaded by the launcher: each part of the release is brought, checked against the release's
// SHA256.txt, unpacked and deleted before the next one. Only when all of them are there does the pack take its place
// beside the game, in hd_textures; a download cut short goes on from where it stopped.
//
//   hd_textures/pack.txt              the pack's identity and its files: what an update or a removal may touch
//   hd_textures_download/state.txt    the parts already unpacked, and their files
//                        part.zip     the part being downloaded
//                        files/       the new pack
//                        old/         the pack it replaces, for a moment
#include <atomic>
#include <mutex>
#include <thread>

#include "ht_extra_paths.h"
#include "ht_update_fetch.h"
#include "ht_update_package.h"

namespace ht::hd {
namespace fs = std::filesystem;
inline constexpr const char* kSource = "https://github.com/hdtext/hdtexthydrothunder/releases/latest/download/";
// What a part needs while it is brought and after, for the check of free space.
inline constexpr uint64_t kPartZip = 1'200'000'000, kPartFiles = 1'500'000'000;

struct Part {
  std::string name, sha256;
};
struct List {
  std::string id;
  std::vector<Part> parts;
};
inline bool HexDigest(const std::string& text) {
  return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == text.npos;
}
// sha256sum's own format. Anything that is not a ZIP is left out.
inline List ReadList(const std::string& text) {
  List list;
  std::istringstream in(text);
  for (std::string hash, name; in >> hash >> name;) {
    if (name.starts_with('*')) name.erase(0, 1);
    if (!name.ends_with(".zip")) continue;
    if (!HexDigest(hash) || name.size() > 120 || name.front() == '.' ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != name.npos)
      return {};
    list.parts.push_back({name, hash});
  }
  if (list.parts.empty() || list.parts.size() > 32) return {};
  std::string all;
  for (const auto& part : list.parts) all += part.sha256 + " " + part.name + "\n";
  list.id = update::Hash(all.data(), all.size());
  return list;
}
// The renderer's names: <hash>_<width>x<height>_<format>.dds, straight in the folder.
inline bool TextureName(const std::string& name) {
  return name.size() > 4 && name.size() < 100 && name.ends_with(".dds") &&
         name.substr(0, name.size() - 4).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == name.npos;
}

// state.txt and pack.txt.
struct Record {
  std::string id;
  std::set<std::string> parts;
  std::map<std::string, uint64_t> files;
};
inline Record LoadRecord(const fs::path& file) {
  Record record;
  std::ifstream in(file, std::ios::binary);
  std::string line, kind, name;
  if (!std::getline(in, line) || line != "hydrothunder-hd 1") return {};
  while (in >> kind) {
    if (kind == "list" && in >> name && HexDigest(name)) record.id = name;
    else if (kind == "part" && in >> name) record.parts.insert(name);
    else if (uint64_t bytes; kind == "file" && in >> bytes >> name && TextureName(name)) record.files[name] = bytes;
    else return {};
  }
  return record.id.empty() ? Record{} : record;
}
inline void SaveRecord(const fs::path& file, const Record& record) {
  std::string text = "hydrothunder-hd 1\nlist " + record.id + "\n";
  for (const auto& part : record.parts) text += "part " + part + "\n";
  for (const auto& [name, bytes] : record.files) text += "file " + std::to_string(bytes) + " " + name + "\n";
  update::WriteDurable(file, text);
}

// One launcher at a time.
class Lock {
 public:
  explicit Lock(const fs::path& path) {
#ifdef _WIN32
    file_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    taken_ = file_ == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION;
#else
    file_ = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    taken_ = file_ >= 0 && flock(file_, LOCK_EX | LOCK_NB) != 0;
#endif
    if (taken_) throw std::runtime_error("The HD textures are already being downloaded.");
  }
  ~Lock() {
#ifdef _WIN32
    if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
#else
    if (file_ >= 0) close(file_);
#endif
  }
  Lock(const Lock&) = delete;

 private:
#ifdef _WIN32
  HANDLE file_;
#else
  int file_;
#endif
  bool taken_;
};

class Pack {
 public:
  enum class Phase { kIdle, kDownloading, kUnpacking, kInstalling, kRemoving, kDone, kRemoved, kError };
  struct View {
    Phase phase = Phase::kIdle;
    bool installed = false;  // some pack is in the folder
    bool ours = false;       // and it was downloaded here: it can be updated and removed
    bool partial = false;    // a download waits to go on
    bool update = false;     // the release has another pack
    size_t part = 0, parts = 0;
    uint64_t bytes = 0, total = 0;  // of this part; files while unpacking
    double progress = 0;            // of everything
    std::string error;
  };

  Pack() {
    source_ = kSource;
    if (const char* test = std::getenv("HT_TEST_HD"); test && update::LocalTest(test)) source_ = test;
  }
  ~Pack() {
    Stop();
    if (check_.joinable()) check_.join();
  }

  // `folder`: where the pack goes; `current`: the one the game uses, which may be an older place.
  void Open(const fs::path& folder, const fs::path& current) {
    if (Busy()) return;
    Stop();
    if (check_.joinable()) check_.join();
    folder_ = folder;
    current_ = current;
    work_ = folder.parent_path() / "hd_textures_download";
    std::lock_guard lock(mutex_);
    view_ = {};
    Look();
  }
  // Asks, in the background, whether the release has another pack. Says nothing when it cannot.
  void Check() {
    if (!Now().ours || check_.joinable()) return;
    check_ = std::thread([this, mine = LoadRecord(current_ / "pack.txt").id] {
      try {
        const auto list = Ask();
        const bool other = !list.id.empty() && list.id != mine;
        std::lock_guard lock(mutex_);
        view_.update = other;
      } catch (const std::exception&) {
      }
    });
  }
  View Now() {
    std::lock_guard lock(mutex_);
    return view_;
  }
  bool Stopping() const { return stop_; }
  bool Busy() {
    const auto phase = Now().phase;
    return phase == Phase::kDownloading || phase == Phase::kUnpacking || phase == Phase::kInstalling || phase == Phase::kRemoving;
  }
  void Download() { Begin(Phase::kDownloading, [this] { Bring(); }); }
  void Cancel() { stop_ = true; }
  // Deletes only the files pack.txt names.
  void Remove() {
    Begin(Phase::kRemoving, [this] {
      const auto record = LoadRecord(current_ / "pack.txt");
      std::error_code error;
      for (const auto& [name, bytes] : record.files) fs::remove(current_ / name, error);
      for (const auto& [name, bytes] : record.files)
        if (fs::exists(current_ / name, error)) throw std::runtime_error("The HD textures are in use. Close the game and try again.");
      fs::remove(current_ / "pack.txt", error);
      fs::remove(current_, error);  // stays when the player has files of their own in it
      Finish(Phase::kRemoved);
    });
  }
  // Forgets a download cut short.
  void Discard() {
    Begin(Phase::kRemoving, [this] {
      // The old pack is never thrown away with it.
      if (fs::exists(work_ / "old")) Install();
      std::error_code error;
      fs::remove_all(work_, error);
      Finish(Phase::kIdle);
    });
  }

 private:
  void Stop() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
    stop_ = false;
  }
  void Begin(Phase phase, std::function<void()> work) {
    if (folder_.empty() || Busy()) return;
    Stop();
    {
      std::lock_guard lock(mutex_);
      view_.phase = phase;
      view_.error.clear();
      view_.part = view_.parts = 0;
      view_.bytes = view_.total = 0;
      view_.progress = 0;
    }
    worker_ = std::thread([this, work = std::move(work)] {
      try {
        std::error_code error;
        fs::create_directories(SettingsDirectory(), error);
        Lock lock(SettingsDirectory() / "hd-textures.lock");
        work();
        stop_ = false;
      } catch (const std::exception& error) {
        std::fprintf(stderr, "[ht-hd] %s\n", error.what());
        stop_ = false;
        std::lock_guard lock(mutex_);
        view_.phase = Phase::kError;
        view_.error = dynamic_cast<const fs::filesystem_error*>(&error) ? "This folder cannot be written." : error.what();
        Look();
      }
    });
  }
  void Look() {  // with the mutex
    view_.installed = extras::HasFiles(current_) || extras::HasFiles(folder_);
    if (extras::HasFiles(folder_)) current_ = folder_;
    view_.ours = !LoadRecord(current_ / "pack.txt").id.empty();
    std::error_code error;
    view_.partial = fs::exists(work_ / "state.txt", error);
  }
  void Finish(Phase phase) {
    std::lock_guard lock(mutex_);
    view_.phase = phase;
    if (phase == Phase::kDone || phase == Phase::kRemoved) view_.update = false;
    Look();
  }
  List Ask() {
    std::string text;
    update::Fetch(source_ + "SHA256.txt", [&](const char* data, size_t size) {
      text.append(data, size);
      return !stop_ && text.size() <= 65536;
    });
    auto list = ReadList(text);
    if (list.parts.empty() && !stop_) throw std::runtime_error("Could not reach the update server.");
    return list;
  }
  // The share of everything, `done` being this part's: the download is most of it.
  void Show(Phase phase, size_t part, size_t parts, uint64_t bytes, uint64_t total, double done) {
    std::lock_guard lock(mutex_);
    view_.phase = phase;
    view_.part = part;
    view_.parts = parts;
    view_.bytes = bytes;
    view_.total = total;
    view_.progress = (double(part) + done) / double(parts);
  }

  void Bring() {
    const auto list = Ask();
    if (stop_) return Finish(Phase::kIdle);
    std::error_code error;
    if (fs::is_symlink(folder_, error) || fs::is_symlink(work_, error))
      throw std::runtime_error("The hd_textures folder is a link. Install the pack by hand.");
    auto state = LoadRecord(work_ / "state.txt");
    if (state.id != list.id) {  // another pack, or nothing yet
      if (fs::exists(work_ / "old", error)) Install();
      fs::remove_all(work_, error);
      state = {list.id, {}, {}};
    }
    if (!fs::exists(work_ / "files", error) && LoadRecord(folder_ / "pack.txt").id == list.id) {  // all but the tidying up
      Install();
      return Finish(Phase::kDone);
    }
    // Files lost since then: their part comes again.
    for (const auto& [name, bytes] : state.files)
      if (fs::file_size(work_ / "files" / name, error) != bytes || error) {
        state.parts.clear();
        state.files.clear();
        break;
      }
    if (!fs::create_directories(work_ / "files", error) && error) throw std::runtime_error("This folder cannot be written.");
    const auto left = uint64_t(std::count_if(list.parts.begin(), list.parts.end(), [&](const Part& p) { return !state.parts.contains(p.name); }));
    const auto space = fs::space(work_, error);
    if (source_ == kSource && !error && left && space.available < left * kPartFiles + kPartZip)
      throw std::runtime_error("There is not enough space for the HD textures.");
    SaveRecord(work_ / "state.txt", state);
    for (size_t i = 0; i < list.parts.size(); ++i) {
      const auto& part = list.parts[i];
      if (state.parts.contains(part.name)) continue;
      BringPart(part, i, list.parts.size());
      if (stop_) return Finish(Phase::kIdle);
      Unpack(i, list.parts.size(), state);
      if (stop_) return Finish(Phase::kIdle);
      state.parts.insert(part.name);
      SaveRecord(work_ / "state.txt", state);
      fs::remove(work_ / "part.zip", error);
    }
    Show(Phase::kInstalling, 0, 1, 0, 0, 1);
    SaveRecord(work_ / "files" / "pack.txt", {state.id, {}, state.files});
    Install();
    Finish(Phase::kDone);
  }

  // Leaves the whole, checked part in part.zip, or returns with stop_ set.
  void BringPart(const Part& part, size_t index, size_t count) {
    const auto file = work_ / "part.zip", owner = work_ / "part.txt";
    std::error_code error;
    // Whose beginning part.zip is, and how long the whole is.
    std::string known;
    uint64_t total = 0;
    { std::ifstream in(owner, std::ios::binary); in >> known >> total; }
    if (known != part.sha256) {
      fs::remove(file, error);
      total = 0;
      update::WriteDurable(owner, part.sha256 + " 0\n");
    }
    for (int tries = 0;;) {
      std::optional<update::detail::Sha256> hash(std::in_place);
      if (!hash->Open()) throw std::runtime_error("The download is damaged.");
      uint64_t done = 0;
      {  // what is already here
        std::ifstream in(file, std::ios::binary);
        std::vector<char> buffer(1 << 20);
        while (in && !stop_) {
          in.read(buffer.data(), std::streamsize(buffer.size()));
          if (in.gcount() && !hash->Add(reinterpret_cast<unsigned char*>(buffer.data()), unsigned(in.gcount())))
            throw std::runtime_error("The download is damaged.");
          done += uint64_t(in.gcount());
        }
      }
      if (stop_) return;
      const uint64_t before = done;
      update::Resume resume{done, 0};
      bool full = false, lost = false;
      {
        std::ofstream out(file, std::ios::binary | std::ios::app);
        if (!out) throw std::runtime_error("This folder cannot be written.");
        bool first = true;
        try {
          if (!total || done < total) update::Fetch(source_ + part.name, [&](const char* data, size_t size) {
            if (stop_) return false;
            if (first && resume.from == 0 && done) {  // the server starts over
              out.close();
              out.open(file, std::ios::binary | std::ios::trunc);
              hash.emplace();
              if (!hash->Open()) return false;
              done = 0;
            }
            if (first && resume.total && resume.total != total)
              update::WriteDurable(owner, part.sha256 + " " + std::to_string(total = resume.total) + "\n");
            first = false;
            full = !out.write(data, std::streamsize(size));
            if (full || !hash->Add(reinterpret_cast<unsigned char*>(const_cast<char*>(data)), unsigned(size))) return false;
            done += size;
            Show(Phase::kDownloading, index, count, done, total, total ? .85 * double(std::min(done, total)) / double(total) : 0);
            return true;
          }, &resume);
        } catch (const std::exception&) {
          lost = true;
        }
        out.close();
        full |= !out;
      }
      if (stop_) return;
      if (full) throw std::runtime_error("There is not enough space for the HD textures.");
      if (lost || (total && done < total)) {
        // A connection that still brings something is worth another go.
        tries = done > before ? 0 : tries + 1;
        if (tries > 3) throw std::runtime_error("Could not reach the update server.");
        for (int i = 0; i < 20 * (tries + 1) && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (stop_) return;
        continue;
      }
      update::Digest digest{};
      std::string text;
      if (hash->Finish(digest))
        for (const auto byte : digest) (text += "0123456789abcdef"[byte >> 4]) += "0123456789abcdef"[byte & 15];
      if (text == part.sha256) return;
      fs::remove(file, error);
      throw std::runtime_error("The download is damaged.");
    }
  }

  void Unpack(size_t index, size_t count, Record& state) {
    const auto file = work_ / "part.zip";
    const auto names = [&] {
      try {
        return update::Zip(file).Names();
      } catch (const std::exception&) {
        throw std::runtime_error("The download is damaged.");
      }
    }();
    for (const auto& name : names)
      if (!name.starts_with("hd_textures/") || !TextureName(name.substr(12))) throw std::runtime_error("The download is damaged.");
    std::atomic<size_t> next = 0;
    size_t ready = 0;
    Show(Phase::kUnpacking, index, count, 0, names.size(), .85);
    std::atomic<bool> failed = false;
    std::string problem;
    std::mutex guard;
    const auto work = [&] {
      try {
        update::Zip zip(file);
        for (size_t i; !stop_ && !failed && (i = next++) < names.size();) {
          const auto name = names[i].substr(12);
          const auto data = zip.Read(names[i], 256u << 20);
          update::WriteDurable(work_ / "files" / name, data);
          std::lock_guard lock(guard);
          ++ready;
          Show(Phase::kUnpacking, index, count, ready, names.size(), .85 + .15 * double(ready) / double(names.size()));
          state.files[name] = data.size();
        }
      } catch (const std::exception& error) {
        std::lock_guard lock(guard);
        problem = error.what();
        failed = true;
      }
    };
    std::vector<std::thread> threads;
    for (unsigned i = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 6u); i; --i) threads.emplace_back(work);
    for (auto& thread : threads) thread.join();
    if (!failed) return;
    std::error_code error;
    const auto space = fs::space(work_, error);
    if (!error && space.available < (256u << 20)) throw std::runtime_error("There is not enough space for the HD textures.");
    throw std::runtime_error(problem == "This folder cannot be written." ? "This folder cannot be written." : "The download is damaged.");
  }

  // <work>/files takes the place of the pack in use. Cut short at any point, doing it again finishes it.
  void Install() {
    const auto files = work_ / "files", old = work_ / "old";
    std::error_code error;
    if (fs::exists(files / "pack.txt")) {
      if (fs::exists(folder_)) {
        if (fs::exists(old)) Keep(old);
        fs::rename(folder_, old, error);
        if (error) throw std::runtime_error("The HD textures are in use. Close the game and try again.");
      }
      fs::rename(files, folder_, error);
      if (error) {
        std::error_code ignored;
        fs::rename(old, folder_, ignored);
        throw std::runtime_error("The HD textures are in use. Close the game and try again.");
      }
    } else if (fs::exists(old) && !fs::exists(folder_)) {
      fs::rename(old, folder_);
    }
    if (fs::exists(old)) Keep(old);
    fs::remove_all(work_, error);
  }
  // The player's own files in the old folder go on to the new one.
  void Keep(const fs::path& old) {
    const auto record = LoadRecord(old / "pack.txt");
    for (const auto& entry : fs::directory_iterator(old)) {
      const auto name = entry.path().filename();
      if (name == "pack.txt" || record.files.contains(extras::Utf8(name)) || fs::exists(folder_ / name)) continue;
      fs::rename(entry.path(), folder_ / name);
    }
    fs::remove_all(old);
  }

  std::string source_;
  fs::path folder_, current_, work_;
  std::mutex mutex_;
  View view_;
  std::atomic<bool> stop_ = false;
  std::thread worker_, check_;
};
}  // namespace ht::hd
