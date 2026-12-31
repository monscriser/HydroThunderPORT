#include "ht_content_install.h"
#include "ht_library_paths.h"
#include "ht_extra_paths.h"
#include "ht_setup.h"
#include "ht_dlc.h"
#include "ht_update_check.h"
#include <fstream>
#include <rex/filesystem.h>
#include <chrono>
#include <string_view>
#include <cstdlib>
#include <stdexcept>
#include <vector>
#include <rex/filesystem/devices/stfs_container_device.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif
namespace ht {
namespace {
namespace fs = std::filesystem;
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
uint32_t EntryPoint(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::array<unsigned char, 0x4000> bytes{};
  file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
  const auto size = size_t(file.gcount());
  if (size < 0x18 || std::string(reinterpret_cast<char*>(bytes.data()), 4) != "XEX2") return 0;
  auto be = [&](size_t off) { return uint32_t(bytes[off]) << 24 | uint32_t(bytes[off+1]) << 16 |
                                   uint32_t(bytes[off+2]) << 8 | bytes[off+3]; };
  for (size_t i = 0; i < be(0x14) && 0x20 + i*8 <= size; ++i)
    if (be(0x18+i*8) == 0x00010100) return be(0x1C+i*8);
  return 0;
}
// The import running on this thread.
thread_local ImportControl* g_control = nullptr;
void StopIfCancelled() {
  Require(!g_control || !g_control->cancel, "Importacao cancelada.");
}
// The new file gets its name only when complete, so an interruption never leaves half a file in the game.
void CopyFile(const fs::path& from, const fs::path& to) {
  auto temp = to;
  temp += ".hth-new";
  struct Cleanup {
    fs::path path;
    ~Cleanup() { std::error_code ec; if (!path.empty()) fs::remove(path, ec); }
  } cleanup{temp};
  {
    std::ifstream in(from, std::ios::binary);
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    Require(in && out, "Nao foi possivel copiar os arquivos. Confira o espaco livre e a permissao de escrita.");
    std::vector<char> buffer(4 << 20);
    do {
      StopIfCancelled();
      in.read(buffer.data(), std::streamsize(buffer.size()));
      out.write(buffer.data(), in.gcount());
      if (g_control) g_control->done += uint64_t(in.gcount());
    } while (in && out);
    out.close();
    Require(in.eof() && !in.bad() && out, "Nao foi possivel copiar os arquivos. Confira o espaco livre e a permissao de escrita.");
  }
#if defined(_WIN32)
  Require(MoveFileExW(temp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
          "Nao foi possivel copiar os arquivos. Confira o espaco livre e a permissao de escrita.");
#else
  fs::rename(temp, to);
#endif
  cleanup.path.clear();
}
// The player's own folders, and what this program creates, are not part of the game.
bool Private(const fs::path& folder, const fs::path& custom_data) {
  auto name = extras::Utf8(folder.filename());
  for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  std::error_code ec;
  for (const char* start : {"user_data", "save_backups"}) if (name.rfind(start, 0) == 0) return true;  // each mode has its own
  for (const char* own : {"hd_textures", "mods", "_to_delete", "analises", "fotos", "pinturas", "adesivos"}) if (name == own) return true;
  return (!custom_data.empty() && fs::equivalent(folder, custom_data, ec) && !ec);
}
// Calls `visit` for every file and folder that belongs to the game in `source`.
void Walk(const fs::path& source, const std::function<void(const fs::directory_entry&)>& visit) {
  const auto custom_data = CustomUserDataRoot();
  // A game folder that was already used as a library: what was prepared in it is not part of the original.
  const bool original = fs::is_regular_file(source / "default.xex");
  for (fs::recursive_directory_iterator it(source), end; it != end; ++it) {
    const auto& entry = *it;
    if (entry.is_directory()) {
      auto name = extras::Utf8(entry.path().filename());
      for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      if (Private(entry.path(), custom_data) || (original && it.depth() == 0 && (name == "imports" || name == "game_data"))) {
        it.disable_recursion_pending();
        continue;
      }
    }
    visit(entry);
  }
}
uint64_t TreeBytes(const fs::path& source) {
  uint64_t total = 0;
  Walk(source, [&](const fs::directory_entry& entry) { if (entry.is_regular_file()) total += entry.file_size(); });
  return total;
}
void NeedSpace(fs::path where, uint64_t bytes) {
  std::error_code ec;
  while (!where.empty() && !fs::exists(where, ec) && where != where.parent_path()) where = where.parent_path();
  const auto space = fs::space(where, ec);
  Require(ec || space.available >= bytes + (64ull << 20), "Nao ha espaco livre no disco para copiar o jogo.");
}
void CopyTree(const fs::path& source, const fs::path& dest) {
  Require(fs::is_directory(source), "A pasta selecionada nao existe.");
  const auto from = fs::weakly_canonical(source);
  const auto to = fs::weakly_canonical(dest);
  Require(from != to, "Escolha a pasta original, fora da pasta de destino.");
  const auto relative = to.lexically_relative(from);
  Require(relative.empty() || *relative.begin() == "..", "O destino nao pode estar dentro da pasta original.");
  const auto bytes = TreeBytes(source);
  NeedSpace(dest, bytes);
  if (g_control) { g_control->done = 0; g_control->total = bytes; }
  fs::create_directories(dest);
  Walk(source, [&](const fs::directory_entry& entry) {
    Require(!fs::is_symlink(entry.symlink_status()), "Use arquivos originais copiados, sem atalhos simbolicos.");
    const auto target = dest / entry.path().lexically_relative(source);
    if (entry.is_directory()) fs::create_directories(target);
    else if (entry.is_regular_file()) {
      fs::create_directories(target.parent_path());
      CopyFile(entry.path(), target);
    }
  });
  if (g_control) g_control->total = 0;
}
// Looks for a file of the game in the folder the player picked, a few levels down: picking a whole disk by mistake
// must not read all of it.
fs::path FindPicked(const fs::path& dir, const char* name) {
  std::error_code ec;
  if (fs::is_regular_file(dir / name, ec)) return dir / name;
  int left = 20000;
  for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end && left--; it.increment(ec)) {
    std::error_code each;
    if (it->is_directory(each)) {
      if (it.depth() >= 4 || Private(it->path(), {})) it.disable_recursion_pending();
    } else if (it->path().filename() == name && it->is_regular_file(each)) return it->path();
  }
  return {};
}
std::string Digest(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  update::detail::Sha256 hash;
  if (!file || !hash.Open()) return {};
  std::array<unsigned char, 65536> buffer;
  while (file) {
    file.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
    if (file.gcount() && !hash.Add(buffer.data(), unsigned(file.gcount()))) return {};
  }
  update::Digest digest{};
  if (!hash.Finish(digest)) return {};
  std::string text;
  for (unsigned char byte : digest) { text += "0123456789abcdef"[byte >> 4]; text += "0123456789abcdef"[byte & 15]; }
  return text;
}
// The game as sold and its update 0.0.2.1. A copy in another form (already decrypted, for instance) has another size
// and is judged by the preparation itself; the same size with other bytes is a damaged file.
bool Damaged(const fs::path& path, uint64_t bytes, const char* sha256) {
  std::error_code ec;
  if (fs::file_size(path, ec) != bytes || ec) return false;
  const auto digest = Digest(path);
  return !digest.empty() && digest != sha256;
}
bool DamagedGame(const fs::path& xex) {
  return Damaged(xex, 3768320, "6e70e4a6756b781311ceca05f82e851d047ddf182c8719323c80e100ead1870e");
}
bool DamagedUpdate(const fs::path& patch) {
  return Damaged(patch, 567296, "aad2c1027ea51875b508a2654645a99d129c65134a12c249a244710471b9b6a8");
}
std::string CheckPackage(const fs::path& file) {
  try {
    const auto header = rex::filesystem::StfsContainerDevice::ReadPackageHeader(file);
    if (!header) return "This is not an Xbox 360 package.";
    if (uint32_t(header->metadata.execution_info.title_id) != 0x5841096A) return "This package belongs to another game.";
    return {};
  } catch (const std::exception&) {
    return "This file could not be read as an Xbox 360 package.";
  }
}
fs::path FindFile(const fs::path& dir, const char* name) {
  if (fs::is_regular_file(dir / name)) return dir / name;
  if (fs::is_directory(dir)) for (auto& entry : fs::recursive_directory_iterator(dir))
    if (entry.is_regular_file() && entry.path().filename() == name) return entry.path();
  return {};
}
void Unpack(const fs::path& source, const fs::path& dest) {
  const auto header = rex::filesystem::StfsContainerDevice::ReadPackageHeader(source);
  Require(bool(header), "Selecione uma pasta extraida ou um pacote Xbox 360 valido.");
  Require(uint32_t(header->metadata.execution_info.title_id) == 0x5841096A,
          "Esse pacote nao pertence a Hydro Thunder Hurricane.");
  Require(ExtractPackageTo(source, dest), "Nao foi possivel extrair o pacote. Consulte o registro.");
}
// In `folder`, where the files of the arguments are: the tool reads its command line in the code page of the system, so a
// path with letters of another one (a user name in Russian on an English Windows) would not reach it.
int RunTool(const fs::path& tool, const fs::path& folder, const std::vector<std::string>& args) {
#if defined(_WIN32)
  auto wide = [](const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), result.data(), size);
    return result;
  };
  auto quote = [](const std::wstring& arg) {
    std::wstring result=L"\""; size_t slashes=0;
    for (wchar_t c : arg) {
      if (c == L'\\') { ++slashes; continue; }
      result.append(c == L'\"' ? slashes*2+1 : slashes, L'\\'); slashes=0;
      result += c;
    }
    result.append(slashes*2, L'\\'); result += L'\"'; return result;
  };
  std::wstring command = quote(tool.wstring());
  for (const auto& arg : args) command += L" " + quote(wide(arg));
  STARTUPINFOW startup{}; startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, folder.c_str(), &startup, &process)) return -1;
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD exit_code=1; GetExitCodeProcess(process.hProcess, &exit_code);
  CloseHandle(process.hThread); CloseHandle(process.hProcess); return int(exit_code);
#else
  std::vector<std::string> strings{tool.string()}; strings.insert(strings.end(), args.begin(), args.end());
  std::vector<char*> argv; for (auto& s : strings) argv.push_back(s.data()); argv.push_back(nullptr);
  posix_spawn_file_actions_t actions; posix_spawn_file_actions_init(&actions); posix_spawn_file_actions_addchdir_np(&actions, folder.c_str());
  pid_t pid; const int failed = posix_spawn(&pid, tool.c_str(), &actions, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions); if (failed) return -1;
  int status=0; if (waitpid(pid, &status, 0) < 0) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}
}
bool ReadyForLaunch(const fs::path& root) {
  return fs::is_regular_file(GameDirectory(root) / "Base.apf") &&
         EntryPoint(GameDirectory(root) / "default.xex") == 0x823EF338;
}
std::string CheckSource(int source, const fs::path& picked) {
  std::error_code ec;
  auto path = picked;
  if (source == kSourceGame) {
    if (path.filename() == "default.xex" && fs::is_regular_file(path, ec)) path = path.parent_path();
    if (fs::is_directory(path, ec)) {
      const auto xex = FindPicked(path, "default.xex");
      if (xex.empty()) return "The folder has no default.xex. Choose the extracted game folder.";
      if (!fs::is_regular_file(xex.parent_path() / "Base.apf", ec)) return "The folder is incomplete: Base.apf is missing.";
      return DamagedGame(xex) ? "default.xex is damaged. Copy the game again." : "";
    }
    if (!fs::is_regular_file(path, ec)) return "Not found. Choose your Hydro Thunder Hurricane package or folder.";
    if (extras::IsImage(path)) return ReadGameDisc(path) ? "" : "Choose a game disc image with default.xex and Base.apf.";
    return CheckPackage(path);
  }
  if (source == kSourceDlc) {
    if (fs::is_directory(path, ec)) return FindPicked(path, "Pack01.apf").empty() ? "The folder has no Pack01.apf." : "";
    if (!fs::is_regular_file(path, ec)) return "Not found. Choose the DLC package or folder.";
    return CheckPackage(path);
  }
  if (fs::is_directory(path, ec)) {
    path = FindPicked(path, "default.xexp");
    if (path.empty()) return "The folder has no default.xexp.";
  }
  if (!fs::is_regular_file(path, ec)) return "Not found. Choose the title update package or default.xexp.";
  if (path.filename() == "default.xexp") return DamagedUpdate(path) ? "default.xexp is damaged. Copy the update again." : "";
  return CheckPackage(path);
}
void PrepareContent(const fs::path& root, const std::array<fs::path, 3>& sources,
                    const std::function<void(std::string)>& progress, ImportControl* control) {
  struct Control {
    ~Control() { g_control = nullptr; }
  } clear_control;
  g_control = control;
  // The selected original directory may itself be the persistent library root.
  // Keep the snapshot outside that directory, so importing it never recursively
  // copies its own destination. Only this newly-created private directory is
  // removed when the import finishes or fails.
  const char* boot = std::getenv("HT_BOOT_TEST");
  const bool testing = boot && std::string_view(boot) == "1";
  const auto staging = fs::temp_directory_path() / (testing ? "_to_delete" : "HydroThunderRecompiled-import");
  fs::create_directories(staging);
  // What an import that was killed left behind. A day is far longer than any import takes.
  if (!testing)
    for (const auto& old : fs::directory_iterator(staging)) {
      std::error_code ec;
      const auto written = old.last_write_time(ec);
      if (!ec && fs::file_time_type::clock::now() - written > std::chrono::hours(24)) fs::remove_all(old.path(), ec);
    }
  auto unique_stage = staging / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  Require(fs::create_directory(unique_stage), "Nao foi possivel criar uma pasta temporaria exclusiva.");
  struct StageCleanup {
    fs::path path;
    ~StageCleanup() { if (path.empty()) return; std::error_code error; fs::remove_all(path, error); }
  } cleanup{testing ? fs::path{} : unique_stage};
  const auto game = root / "game_data";
  const auto original = root / "imports" / "jogo" / "default-original.xex";
  if (!sources[0].empty()) {
    progress("1/3 - Importando os arquivos do jogo...");
    auto source = sources[0];
    if (source.filename() == "default.xex") source = source.parent_path();
    if (extras::IsImage(source) && fs::is_regular_file(source)) {
      NeedSpace(staging, fs::file_size(source));
      Require(ReadGameDisc(source, unique_stage / "jogo"),
              "Nao foi possivel ler a ISO do jogo com default.xex e Base.apf.");
    } else {
      if (fs::is_directory(source)) {
        // Only the folder with the game, not everything the player picked.
        const auto found = FindPicked(source, "default.xex");
        Require(!found.empty(), "O jogo precisa conter default.xex.");
        source = found.parent_path();
        Require(fs::exists(source / "Base.apf"), "A pasta do jogo esta incompleta: falta Base.apf.");
        CopyTree(source, unique_stage / "jogo");
      } else Unpack(source, unique_stage / "jogo");
    }
    const auto xex = FindFile(unique_stage / "jogo", "default.xex");
    Require(!xex.empty(), "O jogo precisa conter default.xex.");
    Require(fs::exists(xex.parent_path() / "Base.apf"), "A pasta do jogo esta incompleta: falta Base.apf.");
    Require(!DamagedGame(xex), "default.xex is damaged. Copy the game again.");
    StopIfCancelled();
    fs::create_directories(original.parent_path());
    CopyFile(xex, original);
    CopyTree(xex.parent_path(), game);
  }
  if (!sources[1].empty()) {
    progress("2/3 - Importando a DLC...");
    fs::path apf;
    if (fs::is_directory(sources[1])) apf = FindPicked(sources[1], "Pack01.apf");
    else {
      Unpack(sources[1], unique_stage / "dlc");
      apf = FindFile(unique_stage / "dlc", "Pack01.apf");
    }
    Require(!apf.empty(), "O pacote de DLC precisa conter Pack01.apf.");
    const auto user_data = UserDataRoot(root);
    if (dlc::Installed(user_data)) CopyTree(apf.parent_path(), dlc::Folder(user_data));
    else {
      // Copied beside its place and moved there complete: the game never sees half a DLC.
      const auto incoming = user_data / "dlc_nova";
      std::error_code ec;
      fs::remove_all(incoming, ec);  // left by an import that was interrupted
      struct Incoming {
        fs::path path;
        ~Incoming() { std::error_code ec; fs::remove_all(path, ec); }
      } remove_incoming{incoming};
      CopyTree(apf.parent_path(), incoming / "Pack01");
      dlc::Move(incoming / "Pack01", dlc::Folder(user_data));
    }
  }
  auto input = game / "default.xex";
  const auto patch_root = root / "imports" / "update";
  fs::create_directories(patch_root);
  auto patch = patch_root / "default.xexp";
  if (!sources[2].empty()) {
    progress("3/3 - Importando o update...");
    auto source = sources[2];
    fs::path found;
    if (source.filename() == "default.xexp") found = source;
    else if (fs::is_directory(source)) found = FindPicked(source, "default.xexp");
    else { Unpack(source, unique_stage / "update"); found = FindFile(unique_stage / "update", "default.xexp"); }
    Require(!found.empty(), "O pacote de update precisa conter default.xexp.");
    Require(!DamagedUpdate(found), "default.xexp is damaged. Copy the update again.");
    CopyFile(found, patch);
  }
  if (!ReadyForLaunch(root) || !sources[2].empty()) {
    progress("Preparando a versao completa com o update...");
    Require(fs::exists(original), "Importe primeiro o jogo original.");
    Require(fs::exists(patch), "Selecione o update. Esta build usa a versao 0.0.2.1.");
#if defined(_WIN32)
    std::wstring executable_path(32768, L'\0');
    const auto executable_length = GetModuleFileNameW(nullptr, executable_path.data(),
                                                      DWORD(executable_path.size()));
    Require(executable_length && executable_length < executable_path.size(),
            "Nao foi possivel localizar a ferramenta de preparacao.");
    executable_path.resize(executable_length);
    const auto tool = fs::path(executable_path).parent_path() / "xextool-re.exe";
#else
    const auto tool = rex::filesystem::GetExecutableFolder() / "xextool-re";
#endif
    Require(fs::exists(tool), "A ferramenta de importacao esta ausente. Mantenha os arquivos da build juntos.");
    const auto prepared = unique_stage / "default.xex";
    fs::create_directories(unique_stage);
    CopyFile(original, unique_stage / "original.xex");
    CopyFile(patch, unique_stage / "update.xexp");
    Require(RunTool(tool, unique_stage, {"patch", "original.xex", "update.xexp", "updated.xex"}) == 0,
            "O update nao corresponde ao jogo selecionado.");
    Require(RunTool(tool, unique_stage, {"decrypt", "updated.xex", "decrypted.xex"}) == 0,
            "Nao foi possivel preparar o executavel.");
    Require(RunTool(tool, unique_stage, {"decompress", "decrypted.xex", "default.xex"}) == 0,
            "Nao foi possivel preparar os arquivos do jogo.");
    Require(EntryPoint(prepared) == 0x823EF338, "Esse update nao corresponde a versao suportada por esta build.");
    CopyFile(prepared, input);
  }
  fs::create_directories(game / "DataCache");
  Require(ReadyForLaunch(root), "Ainda faltam o jogo ou o update compativel.");
  extras::RememberSource(root, sources[0]);
  progress("Arquivos preparados. A versao completa esta pronta para iniciar.");
}
}
