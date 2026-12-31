#pragma once
// The launcher's side of the updater (A8): asks for the signed list, downloads, prepares, and hands over to the front
// program, which swaps the files once the launcher has closed. Nothing is installed without the player's yes.
#include <atomic>
#include <mutex>
#include <thread>

#include "ht_update_fetch.h"
#include "ht_update_package.h"
#include "ht_version.h"

namespace ht::update {
// Public half of the key that signs each version's list. The private half stays with the project's owner, outside the
// repository (tools/update/make_update.py). Empty: this build does not update itself.
inline constexpr Digest kKey{};
inline constexpr const char* kReleases = "https://github.com/monscriser/HydroThunderPORT/releases/latest";
#ifdef _WIN32
inline constexpr const char* kTarget = "windows-x64";
#else
inline constexpr const char* kTarget = "linux-x64";
#endif
inline std::string AssetName(const std::string& version) {
#ifdef _WIN32
  return "HydroThunderPORT-" + version + "-windows-x64.zip";
#else
  return "HydroThunderPORT-" + version + "-linux-x64.AppImage";
#endif
}

struct Source {
  std::string base = std::string(kReleases) + "/download/";
  Digest key = kKey;
};
// HT_TEST_UPDATE="http://127.0.0.1:<port>/ <public key>": the bench's own server, on this computer only.
inline Source FindSource() {
  Source source;
  if (const char* test = std::getenv("HT_TEST_UPDATE")) {
    const std::string text = test;
    const auto space = text.find(' ');
    if (space != text.npos && text.size() - space - 1 == 64 && LocalTest(text)) {
      source.base = text.substr(0, space);
      for (size_t i = 0; i < 32; ++i) source.key[i] = uint8_t(std::stoul(text.substr(space + 1 + i * 2, 2), nullptr, 16));
    }
  }
  return source;
}

// Where this copy is installed. Empty when it is not one the updater can change: a development build, an extracted
// AppImage, or a copy that RecompLauncher manages.
struct Installation {
  fs::path root, update, helper;
  std::string program;
  explicit operator bool() const { return !root.empty(); }
};
inline Installation FindInstallation(const fs::path& binaries) {
  if (const char* rl = std::getenv("RECOMPLAUNCHER"); rl && std::strcmp(rl, "1") == 0) return {};
  if (const char* managed = std::getenv("RECOMPLAUNCHER_DATA"); managed && *managed) return {};
  std::error_code error;
#ifdef _WIN32
  if (Lower(U8Text(binaries.filename())) != "data" || !fs::is_regular_file(binaries / "package.txt", error) ||
      !fs::is_regular_file(binaries.parent_path() / "Launcher-Config.exe", error))
    return {};
  return {binaries.parent_path(), binaries / "update", binaries.parent_path() / "Launcher-Config.exe", "data/hydrothunder.exe"};
#else
  const char *image = std::getenv("APPIMAGE"), *mount = std::getenv("APPDIR");
  if (!image || !mount || !*mount) return {};
  const auto file = fs::canonical(image, error);
  const auto inside = fs::canonical(binaries, error).lexically_relative(fs::canonical(mount, error));
  if (error || inside.empty() || *inside.begin() == ".." || !fs::is_regular_file(file, error) ||
      !fs::is_regular_file(binaries / "ht-launcher", error))
    return {};
  return {file.parent_path(), file.parent_path() / ".hydrothunder-update", binaries / "ht-launcher", U8Text(file.filename())};
#endif
}

class Updater {
 public:
  enum class Phase { kIdle, kChecking, kCurrent, kAvailable, kDownloading, kPreparing, kReady, kError };
  struct View {
    Phase phase = Phase::kIdle;
    std::string version, error;
    uint64_t bytes = 0;
    double progress = 0;
    bool asked = false;  // the player pressed the button: an error is worth showing
  };

  ~Updater() { Stop(); }
  void Open(const fs::path& binaries) {
    source_ = FindSource();
    if (source_.key != Digest{}) place_ = FindInstallation(binaries);
    if (!place_) return;
    journal_ = Load(place_.update);
    // Linux: this very file is the one in place, and it opened. On Windows the front program already undid it.
    if (CutShort(journal_) && instance::Try(place_.update, false) == instance::State::Free && journal_.to == HT_BUILD_VERSION) {
      journal_.phase = "confirmed";
      try { Save(place_.update, journal_); } catch (const std::exception&) {}
    }
  }
  bool Available() const { return bool(place_); }
  // Whether the last update failed, told once.
  bool TakeFailure() {
    if (journal_.phase != "failed") return false;
    journal_.phase = "told";
    try { Save(place_.update, journal_); } catch (const std::exception&) {}
    return true;
  }
  // The version that can come back, or nothing.
  std::string Previous() const {
    return journal_.phase == "confirmed" && journal_.to == HT_BUILD_VERSION ? journal_.from : std::string();
  }
  View Now() {
    std::lock_guard lock(mutex_);
    return view_;
  }
  bool Busy() {
    const auto phase = Now().phase;
    return phase == Phase::kChecking || phase == Phase::kDownloading || phase == Phase::kPreparing;
  }
  void Check(bool asked) {
    if (!place_ || Busy()) return;
    Begin(Phase::kChecking, asked, [this] { Look(); });
  }
  void Download() {
    if (Now().phase != Phase::kAvailable) return;
    Begin(Phase::kDownloading, true, [this] { Bring(); });
  }
  void Cancel() { stop_ = true; }

  // The last thing before the launcher closes.
  void Start(const fs::path& user_data, bool back) {
    const auto copy = place_.update / (std::string("helper") + (kWindows ? ".exe" : ""));
    fs::copy_file(place_.helper, copy, fs::copy_options::overwrite_existing);
#ifdef _WIN32
    std::wstring command = L"\"" + copy.wstring() + L"\" --ht-update " + (back ? L"back " : L"apply ") +
                           std::to_wstring(GetCurrentProcessId()) + L" \"" + place_.update.wstring() + L"\" \"" +
                           place_.root.wstring() + L"\" \"" + user_data.wstring() + L"\"";
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(copy.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        place_.update.c_str(), &start, &process))
      throw std::runtime_error("Could not start the update.");
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#else
    fs::permissions(copy, fs::perms::owner_all);
    std::vector<std::string> words{copy.string(), "--ht-update", back ? "back" : "apply", std::to_string(getpid()),
                                   place_.update.string(), place_.root.string(), user_data.string()};
    std::vector<char*> arguments;
    for (auto& word : words) arguments.push_back(word.data());
    arguments.push_back(nullptr);
    // It must outlive this AppImage, so it keeps nothing of it open.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclosefrom_np(&actions, 3);
    pid_t process;
    const int error = posix_spawn(&process, copy.c_str(), &actions, nullptr, arguments.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (error) throw std::runtime_error("Could not start the update.");
#endif
  }

 private:
#ifdef _WIN32
  static constexpr bool kWindows = true;
#else
  static constexpr bool kWindows = false;
#endif
  void Stop() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
  }
  void Begin(Phase phase, bool asked, std::function<void()> work) {
    Stop();
    stop_ = false;
    {
      std::lock_guard lock(mutex_);
      view_.phase = phase;
      view_.asked = asked;
      view_.progress = 0;
      view_.error.clear();
    }
    worker_ = std::thread([this, work = std::move(work)] {
      try {
        work();
      } catch (const std::exception& error) {
        std::fprintf(stderr, "[ht-update] %s\n", error.what());
        std::lock_guard lock(mutex_);
        view_.phase = Phase::kError;
        view_.error = error.what();
      }
    });
  }
  void Set(Phase phase) {
    std::lock_guard lock(mutex_);
    view_.phase = phase;
  }
  void Progress(double value) {
    std::lock_guard lock(mutex_);
    view_.progress = value;
  }
  std::string Text(const std::string& name) {
    std::string text;
    Fetch(source_.base + name, [&](const char* data, size_t size) {
      text.append(data, size);
      return !stop_ && text.size() <= 65536;
    });
    return text;
  }
  void Look() {
    const auto text = Text("hydrothunder-update.txt"), signature = Text("hydrothunder-update.sig");
    auto manifest = Manifest::Open(text, signature, source_.key);
    if (!manifest) throw std::runtime_error("The update list is not authentic.");
    const auto file = manifest->For(kTarget);
    std::lock_guard lock(mutex_);
    if (!file || *ParseStable(file->tag) <= *ParseStable(HT_BUILD_VERSION)) {
      view_.phase = Phase::kCurrent;
      return;
    }
    view_.phase = Phase::kAvailable;
    view_.version = file->tag;
    view_.bytes = file->bytes;
    manifest_ = std::move(manifest);
  }
  void Bring() {
    const auto item = *manifest_->For(kTarget);
    const std::string version(item.tag);
    const auto& update = place_.update;
    std::error_code error;
    fs::create_directories(update, error);
#ifdef _WIN32
    SetFileAttributesW(update.c_str(), FILE_ATTRIBUTE_HIDDEN);
#endif
    if (instance::Try(update, false) == instance::State::Taken) throw std::runtime_error("Another update is under way.");
    const auto package = update / "download.part";
    // The package, its files and the copies of the old ones.
    if (const auto space = fs::space(update, error); error || space.available / 4 < item.bytes)
      throw std::runtime_error(error ? "This folder cannot be written." : "There is not enough space for the update.");
    uint64_t done = 0;
    {
      std::ofstream out(package, std::ios::binary | std::ios::trunc);
      if (!out) throw std::runtime_error("This folder cannot be written.");
      Fetch(source_.base + AssetName(version), [&](const char* data, size_t size) {
        done += size;
        if (stop_ || done > item.bytes || !out.write(data, std::streamsize(size))) return false;
        Progress(double(done) / double(item.bytes));
        return true;
      });
      out.close();
      if (!stop_ && !out) throw std::runtime_error("There is not enough space for the update.");
    }
    if (Stopped(package)) return;
    Set(Phase::kPreparing);
    Progress(0);
    const auto space = fs::space(update, error).available;
    const auto check = Verify(item, *ParseStable(HT_BUILD_VERSION), kTarget, package, space, item.bytes, item.bytes);
    if (check != Check::Ready) {
      fs::remove(package, error);
      throw std::runtime_error(done < item.bytes ? "Could not reach the update server."
                               : check == Check::NoSpace ? "There is not enough space for the update."
                                                         : "The download is damaged.");
    }
#ifdef _WIN32
    const auto journal = PreparePackage(package, version, HT_BUILD_VERSION, place_.root, update, place_.program, [&](double value) {
      Progress(value);
      return !stop_;
    });
    if (Stopped(package)) return;
    fs::remove(package, error);
#else
    fs::remove_all(update / "new");
    fs::create_directories(update / "new");
    const auto ready = update / "new" / U8Path(place_.program);
    fs::permissions(package, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                                 fs::perms::others_exec);
    if (const int file = open(package.c_str(), O_RDONLY | O_CLOEXEC); file >= 0) {
      fsync(file);
      close(file);
    }
    fs::rename(package, ready);
    const Journal journal{"ready", HT_BUILD_VERSION, version, place_.program, {{'r', place_.program}}};
#endif
    Save(update, journal);
    Set(Phase::kReady);
  }
  bool Stopped(const fs::path& package) {
    if (!stop_) return false;
    std::error_code error;
    fs::remove(package, error);
    Set(Phase::kAvailable);
    return true;
  }

  Source source_;
  Installation place_;
  Journal journal_;
  std::optional<Manifest> manifest_;
  std::mutex mutex_;
  View view_;
  std::atomic<bool> stop_ = false;
  std::thread worker_;
};
}  // namespace ht::update
