#pragma once
// HTTPS download for the updater (A8): WinHTTP on Windows, the system's libcurl on Linux. Both follow GitHub's
// redirects and refuse anything that is not HTTPS, except the local server of the tests.
#include <chrono>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#endif

namespace ht::update {
[[noreturn]] inline void Unreachable() { throw std::runtime_error("Could not reach the update server."); }
inline bool LocalTest(const std::string& url) { return url.starts_with("http://127.0.0.1:"); }

// Asks for the rest of a file. `from` becomes 0 when the server sends all of it again; both are right by the first piece.
struct Resume {
  uint64_t from = 0, total = 0;  // total: the whole file, 0 when the server does not say
};

// Sends something instead of only asking (the site of the mods): JSON, with a key when there is one. Every status is an
// answer then, and the body is handed over whatever it is.
struct Post {
  std::string body, key;
  long status = 0;
};

// Told how each request ended, for the log (main.cpp).
inline void (*fetch_note)(const std::string& line) = nullptr;
struct FetchNote {
  const std::string& url;
  uint64_t from = 0, bytes = 0;
  long status = 0, code = 0;  // code: of WinHTTP or curl
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  ~FetchNote() {
    if (!fetch_note) return;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    try {
      fetch_note(url + " from=" + std::to_string(from) + " status=" + std::to_string(status) + " code=" + std::to_string(code) +
                 " bytes=" + std::to_string(bytes) + " ms=" + std::to_string(ms));
    } catch (...) {
    }
  }
};

// Hands the body over in pieces. `take` returns false to stop; then this returns false. `follow`: go where the server
// sends us; without it another address is a failure.
inline bool Fetch(const std::string& url, const std::function<bool(const char*, size_t)>& take, Resume* resume = nullptr, bool follow = true,
                  Post* post = nullptr) {
  if (!url.starts_with("https://") && !LocalTest(url)) Unreachable();
  FetchNote note{url, resume ? resume->from : 0};
#ifdef _WIN32
  struct Handle {
    HINTERNET value = nullptr;
    ~Handle() {
      if (value) WinHttpCloseHandle(value);
    }
  };
  const std::wstring wide(url.begin(), url.end());  // our own addresses: ASCII
  URL_COMPONENTS parts{};
  parts.dwStructSize = sizeof(parts);
  parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
  if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) Unreachable();
  const std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath);
  Handle session, connection, request;
  session.value = WinHttpOpen(L"HydroThunderPORT", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
  if (!session.value) Unreachable();
  WinHttpSetTimeouts(session.value, 10000, 10000, 15000, 30000);
  connection.value = WinHttpConnect(session.value, host.c_str(), parts.nPort, 0);
  if (!connection.value) Unreachable();
  request.value = WinHttpOpenRequest(connection.value, post ? L"POST" : L"GET", path.c_str(), nullptr, nullptr, nullptr,
                                     parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
  if (!follow && request.value) {
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never));
  }
  DWORD status = 0, size = sizeof(status);
  std::wstring sent;
  if (post) {
    sent = L"Content-Type: application/json";
    if (!post->key.empty()) sent += L"\r\nAuthorization: Bearer " + std::wstring(post->key.begin(), post->key.end());
  }
  const std::wstring range = resume && resume->from ? L"Range: bytes=" + std::to_wstring(resume->from) + L"-" : std::wstring();
  if (!request.value || !(post ? WinHttpSendRequest(request.value, sent.c_str(), DWORD(sent.size()), post->body.data(), DWORD(post->body.size()), DWORD(post->body.size()), 0)
             : WinHttpSendRequest(request.value, range.empty() ? nullptr : range.c_str(), DWORD(range.size()), nullptr, 0, 0, 0)) ||
      !WinHttpReceiveResponse(request.value, nullptr) ||
      !WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr)) {
    note.code = long(GetLastError());
    Unreachable();
  }
  note.status = long(status);
  if (post) post->status = long(status);
  if (status == 416 && !range.empty()) {  // what is here is not the beginning of that file
    resume->from = 0;
    return Fetch(url, take, resume, follow);
  }
  if (!post && status != 200 && (status != 206 || range.empty())) Unreachable();
  // A connection that falls ends the reading like the end of the file does: the length tells one from the other.
  uint64_t expected = ~uint64_t(0), got = 0;
  wchar_t length[32] = {};
  size = sizeof(length);
  if (WinHttpQueryHeaders(request.value, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, length, &size, nullptr))
    expected = _wcstoui64(length, nullptr, 10);
  if (resume) {
    if (status == 200) resume->from = 0;
    if (expected != ~uint64_t(0)) resume->total = resume->from + expected;
  }
  char buffer[65536];
  for (;;) {
    DWORD read = 0;
    if (!WinHttpReadData(request.value, buffer, sizeof(buffer), &read)) {
      note.code = long(GetLastError());
      Unreachable();
    }
    if (!read) {
      if (expected != ~uint64_t(0) && got < expected) Unreachable();
      return true;
    }
    note.bytes = got += read;
    if (!take(buffer, read)) return false;
  }
#else
  static void* library = [] {
    void* found = nullptr;
    for (const char* name : {"libcurl.so.4", "libcurl-gnutls.so.4"})
      if (!found) found = dlopen(name, RTLD_NOW | RTLD_LOCAL);
    return found;
  }();
  if (!library) throw std::runtime_error("This system has no libcurl to download with.");
  const auto init = reinterpret_cast<void* (*)()>(dlsym(library, "curl_easy_init"));
  const auto set = reinterpret_cast<int (*)(void*, int, ...)>(dlsym(library, "curl_easy_setopt"));
  const auto perform = reinterpret_cast<int (*)(void*)>(dlsym(library, "curl_easy_perform"));
  const auto cleanup = reinterpret_cast<void (*)(void*)>(dlsym(library, "curl_easy_cleanup"));
  const auto info = reinterpret_cast<int (*)(void*, int, ...)>(dlsym(library, "curl_easy_getinfo"));
  if (!init || !set || !perform || !cleanup || !info) throw std::runtime_error("This system has no libcurl to download with.");
  struct Sink {
    const std::function<bool(const char*, size_t)>& take;
    bool stopped = false;
    std::function<void()> start;  // before the first piece
    FetchNote& note;
  } sink{take, false, {}, note};
  size_t (*write)(char*, size_t, size_t, void*) = [](char* data, size_t one, size_t count, void* to) -> size_t {
    auto& out = *static_cast<Sink*>(to);
    if (out.start) std::exchange(out.start, nullptr)();
    out.note.bytes += one * count;
    if (out.take(data, one * count)) return one * count;
    out.stopped = true;
    return 0;
  };
  void* curl = init();
  if (!curl) Unreachable();
  // Numbers of curl.h, which never change between versions.
  const long protocols = LocalTest(url) ? 1 : 2;  // CURLPROTO_HTTP, CURLPROTO_HTTPS
  set(curl, 10002, url.c_str());                  // URL
  set(curl, 10018, "HydroThunderPORT");           // USERAGENT
  set(curl, 20011, write);                        // WRITEFUNCTION
  set(curl, 10001, &sink);                        // WRITEDATA
  set(curl, 45, post ? 0L : 1L);                  // FAILONERROR
  void* headers = nullptr;
  const auto free_headers = reinterpret_cast<void (*)(void*)>(dlsym(library, "curl_slist_free_all"));
  if (post) {
    const auto add = reinterpret_cast<void* (*)(void*, const char*)>(dlsym(library, "curl_slist_append"));
    if (!add || !free_headers) { cleanup(curl); Unreachable(); }
    headers = add(headers, "Content-Type: application/json");
    if (!post->key.empty()) headers = add(headers, ("Authorization: Bearer " + post->key).c_str());
    set(curl, 60, long(post->body.size()));       // POSTFIELDSIZE
    set(curl, 10015, post->body.c_str());         // POSTFIELDS
    set(curl, 10023, headers);                    // HTTPHEADER
  }
  set(curl, 52, follow ? 1L : 0L);                // FOLLOWLOCATION
  set(curl, 68, 10L);                             // MAXREDIRS
  set(curl, 99, 1L);                              // NOSIGNAL
  set(curl, 78, 15L);                             // CONNECTTIMEOUT
  set(curl, 19, 1L);                              // LOW_SPEED_LIMIT
  set(curl, 20, 30L);                             // LOW_SPEED_TIME
  set(curl, 181, protocols);                      // PROTOCOLS
  set(curl, 182, protocols);                      // REDIR_PROTOCOLS
  if (resume) {
    if (resume->from) set(curl, 30116, (long long)(resume->from));  // RESUME_FROM_LARGE
    sink.start = [&] {
      long long length = -1;
      info(curl, 0x60000F, &length);  // CONTENT_LENGTH_DOWNLOAD_T
      resume->total = length > 0 ? resume->from + uint64_t(length) : 0;
    };
  }
  const int result = perform(curl);
  long status = 0;
  info(curl, 0x200002, &status);  // RESPONSE_CODE
  note.status = status;
  if (post) post->status = status;
  note.code = result;
  cleanup(curl);
  if (headers) free_headers(headers);
  if (sink.stopped) return false;
  // Not the beginning of that file (416), or a server that only sends it whole (RANGE_ERROR).
  if (resume && resume->from && (status == 416 || result == 33)) {
    resume->from = 0;
    return Fetch(url, take, resume, follow);
  }
  // A refusal of the site (403: one's own boat) is an answer to who sent something; only being sent elsewhere is not.
  if (result || (!follow && status >= 300 && !(post && status >= 400))) Unreachable();
  return true;
#endif
}
}  // namespace ht::update
