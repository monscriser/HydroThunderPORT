#include "ht_update_check.h"
#include <cassert>
#include <iostream>

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  constexpr auto target = "windows-x86_64-ssse3";
#else
int main(int argc, char** argv) {
  constexpr auto target = "linux-x86_64-ssse3";
#endif
  using namespace ht::update;
  namespace fs = std::filesystem;
  if (argc != 2 || !fs::create_directory(argv[1])) return 2;
  const auto package = fs::path(argv[1]) / u8"Atualização.bin";
  const Candidate ok{"v2.0.0", target,
    "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
    1000000, false, false};  // SHA-256 test vector: one million ASCII a's
  const Version current{1, 3, 0};
  auto check = [&](Candidate c) { return Verify(c, current, target, package, 100, 60, 40); };
  assert(check(ok) == Check::InvalidFile);
  std::ofstream(package, std::ios::binary) << std::string(1000000, 'a');
  assert(check(ok) == Check::Ready);
  auto next = ok;
  next.tag = "2.10.0";
  assert(Verify(next, {2, 9, 0}, target, package, 100, 60, 40) == Check::Ready);
  for (auto bad : {"", "2.0", "v02.0.0", "2.0.0-rc1", "2.0.0.1", "4294967296.0.0"}) {
    next.tag = bad;
    assert(check(next) == Check::InvalidVersion);
  }
  for (auto old : {"1.3.0", "v1.2.9"}) {
    next.tag = old;
    assert(check(next) == Check::NotNewer);
  }
  next = ok;
  next.draft = true;
  assert(check(next) == Check::Unstable);
  next = ok;
  next.prerelease = true;
  assert(check(next) == Check::Unstable);
  next = ok;
  next.target = "other-x86_64-avx2";
  assert(check(next) == Check::WrongTarget);
  next = ok;
  next.sha256 = "invalid";
  assert(check(next) == Check::BadMetadata);
  const auto invalid = std::string(64, 'z');
  next.sha256 = invalid;
  assert(check(next) == Check::BadMetadata);
  next = ok;
  ++next.bytes;
  assert(check(next) == Check::WrongSize);
  assert(Verify(ok, current, target, package, 99, 60, 40) == Check::NoSpace);
  assert(Verify(ok, current, target, package, UINT64_MAX, UINT64_MAX, 1) == Check::NoSpace);
#ifndef _WIN32
  const auto link = package.parent_path() / "link";
  fs::create_symlink(package.filename(), link);
  assert(Verify(ok, current, target, link, 100, 60, 40) == Check::InvalidFile);
#endif
  std::fstream(package, std::ios::in | std::ios::out | std::ios::binary).put('b');
  assert(check(ok) == Check::Corrupt);
  assert(std::ifstream(package).get() == 'b');
  std::cout << "Offline version, target, space, size and SHA-256 checks passed\n";
}
