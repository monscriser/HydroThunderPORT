#include "ht_diagnostic.h"

#ifdef _WIN32
// Build the probe with -municode when using LLVM-MinGW.
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  using namespace ht::diagnostic;
  if (argc != 2) return 1;
  const fs::path root = fs::absolute(argv[1]);
  if (!fs::create_directory(root)) return 2;
  const auto report = Report([](std::string_view key) -> std::string {
    if (key == "fps_limit") return "60";
    if (key == "vsync") return "true";
    if (key == "native_x_renderer_antialiasing") return "fsr_native";
    if (key == "ht_output_width") return "1920\nsecret=user";
    return "C:/Users/PRIVATE/user_data/profile";
  });
  const auto zip = Archive(report);
  auto file = root / "test.zip";
  WriteNew(file, zip);
  try {
    WriteNew(file, "must not overwrite");
    return 3;
  } catch (const std::runtime_error&) {}
  try {
    WriteNew(root / "missing" / "test.zip", zip);
    return 4;
  } catch (const std::runtime_error&) {}
  if (!LastFolder(root).empty()) return 5;
  const auto utf8 = [](const fs::path& path) {
    const auto bytes = path.u8string();
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  };
  Remember(root, utf8(root));
  if (LastFolder(root) != utf8(root)) return 6;
  auto other = utf8(root / "folder with spaces");
  Remember(root, other);
  if (LastFolder(root) != other) return 7;
  return 0;
}
