#pragma once

// How a version on its first start tells the updater that it works. The updater starts it with two variables:
//   HT_UPDATE_REPLY   absolute path of a file that does not exist yet
//   HT_UPDATE_NONCE   letters and digits made for this start only
// The game writes one line there once it is running: "READY <version> <nonce>". Without the variables nothing happens.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace ht::update {
inline bool ValidNonce(std::string_view nonce) {
  return nonce.size() >= 16 && nonce.size() <= 64 &&
         nonce.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz") == nonce.npos;
}
inline std::string ReplyLine(std::string_view version, std::string_view nonce) {
  return "READY " + std::string(version) + " " + std::string(nonce) + "\n";
}

struct ReplyRequest {
  std::filesystem::path file;
  std::string nonce;
  explicit operator bool() const { return !nonce.empty(); }
};
inline ReplyRequest RequestedReply() {
  ReplyRequest request;
#ifdef _WIN32
  const wchar_t* file = _wgetenv(L"HT_UPDATE_REPLY");
#else
  const char* file = std::getenv("HT_UPDATE_REPLY");
#endif
  const char* nonce = std::getenv("HT_UPDATE_NONCE");
  if (!file || !nonce || !ValidNonce(nonce)) return request;
  request.file = file;
  if (request.file.is_absolute()) request.nonce = nonce;
  return request;
}
// The complete line appears at once: written beside, then renamed.
inline bool SendReply(const ReplyRequest& request, std::string_view version) {
  if (!request) return false;
  auto temporary = request.file;
  temporary += ".new";
  std::error_code error;
  if (std::filesystem::exists(std::filesystem::symlink_status(request.file, error))) return false;
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::noreplace);
    out << ReplyLine(version, request.nonce);
    if (!out.flush()) return false;
  }
  std::filesystem::rename(temporary, request.file, error);
  return !error;
}
}  // namespace ht::update
