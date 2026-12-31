// The writer of the small files: order, the last state of a whole file, the end of a file, and a file that cannot be
// written. disk_test <new folder>
#include "ht_disk.h"
#include <atomic>
#include <iostream>
#include <sstream>
using namespace ht::disk;
static int wrong = 0;
#define CHECK(x) do { if (x) std::cout << "ok " #x "\n"; else { ++wrong; std::cout << "WRONG line " << __LINE__ << ": " #x "\n"; } } while (0)
static std::string Read(const fs::path& f) { std::ifstream in(f, std::ios::binary); std::stringstream s; s << in.rdbuf(); return s.str(); }
int main(int, char** argv) {
  const fs::path dir = argv[1];
  fs::create_directories(dir);
  Writer now;  // not started: on the spot, and the answer is the real one
  CHECK(now.Put(dir / "a", "1") && Read(dir / "a") == "1" && now.Append(dir / "a", "2") && Read(dir / "a") == "12");
  CHECK(!now.Put(dir / "none" / "a", "1") && !now.Append(dir / "none" / "a", "1"));
  auto& w = *new Writer;
  std::atomic<int> failed = 0;
  w.Start([&](const fs::path&) { ++failed; });
  std::string all = "12";
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 500; ++i) { all += std::to_string(i) + "\n"; w.Append(dir / "a", std::to_string(i) + "\n"); w.Put(dir / "b", std::to_string(i)); w.Put(dir / "c", "c" + std::to_string(i)); }
  const auto asked = std::chrono::steady_clock::now() - start;
  CHECK(asked < std::chrono::milliseconds(200));
  CHECK(w.Flush(std::chrono::seconds(20)));
  CHECK(Read(dir / "a") == all && Read(dir / "b") == "499" && Read(dir / "c") == "c499" && !fs::exists(dir / "b.new"));
  w.Put(dir / "none" / "a", "1"); w.Append(dir / "a", "end");
  CHECK(w.Flush(std::chrono::seconds(5)) && failed == 1 && Read(dir / "a") == all + "end");
  std::cout << (wrong ? "WRONG\n" : "all right\n");
  return wrong != 0;
}
