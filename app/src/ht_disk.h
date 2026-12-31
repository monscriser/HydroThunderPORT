#pragma once
// The small files of the profile (wallet, statistics, last choice, paint) written away from the game's thread: a busy or
// sleeping hard disk took seconds for one of them, and the game stood still at the end of a race and at every change on
// the boat screen. The order is kept. Until Start() (the launcher, the tests) every write happens on the spot.
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace ht::disk {
namespace fs = std::filesystem;
// The whole file, in one step: the old one stays when it fails.
inline bool WriteWhole(const fs::path& file, const std::string& text) {
  auto next = file;
  next += ".new";
  {
    std::ofstream out(next, std::ios::binary | std::ios::trunc);
    out << text;
    out.flush();
    if (!out) return false;
  }
  std::error_code ec;
  fs::rename(next, file, ec);
  return !ec;
}
// At the end of the file, and on the disk itself before the answer.
inline bool WriteEnd(const fs::path& file, const std::string& text) {
#if defined(_WIN32)
  FILE* out = _wfopen(file.c_str(), L"ab");
#else
  FILE* out = std::fopen(file.c_str(), "ab");
#endif
  if (!out) return false;
  bool ok = std::fwrite(text.data(), 1, text.size(), out) == text.size() && std::fflush(out) == 0;
#if defined(_WIN32)
  ok = ok && _commit(_fileno(out)) == 0;
#else
  ok = ok && fsync(fileno(out)) == 0;
#endif
  return std::fclose(out) == 0 && ok;
}

class Writer {
 public:
  // `failed` hears of a file that could not be written after several tries, on the writer's thread.
  void Start(std::function<void(const fs::path&)> failed) {
    std::lock_guard guard(lock_);
    if (on_) return;
    on_ = true;
    failed_ = std::move(failed);
    std::thread([this] { Work(); }).detach();  // the program ends by Flush() and leaving
  }
  bool On() { std::lock_guard guard(lock_); return on_; }
  bool Put(const fs::path& file, std::string text) {
    {
      std::lock_guard guard(lock_);
      if (on_) {
        // One still waiting is not worth writing: only the last state counts. The first may be under way.
        for (size_t i = busy_ ? 1 : 0; i < jobs_.size(); ++i)
          if (!jobs_[i].end && !jobs_[i].work && jobs_[i].file == file) { jobs_[i].text = std::move(text); return true; }
        jobs_.push_back({file, std::move(text), false});
        wake_.notify_all();
        return true;
      }
    }
    return WriteWhole(file, text);
  }
  bool Append(const fs::path& file, std::string text) {
    {
      std::lock_guard guard(lock_);
      if (on_) { jobs_.push_back({file, std::move(text), true}); wake_.notify_all(); return true; }
    }
    return WriteEnd(file, text);
  }
  // Something else that writes, in its turn: false when it failed.
  bool Do(std::function<bool()> work) {
    {
      std::lock_guard guard(lock_);
      if (on_) { jobs_.push_back({{}, {}, false, std::move(work)}); wake_.notify_all(); return true; }
    }
    return work();
  }
  // Waits until everything is written, `most` at the longest.
  bool Flush(std::chrono::milliseconds most) {
    std::unique_lock guard(lock_);
    return idle_.wait_for(guard, most, [this] { return jobs_.empty(); });
  }

 private:
  struct Job { fs::path file; std::string text; bool end = false; std::function<bool()> work; };
  void Work() {
    std::unique_lock guard(lock_);
    for (;;) {
      wake_.wait(guard, [this] { return !jobs_.empty(); });
      const Job job = jobs_.front();
      busy_ = true;
      guard.unlock();
      bool ok = false;
      for (int i = 0; i < 5 && !ok; ++i) {
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::error_code ec;
        const auto size = job.end ? fs::file_size(job.file, ec) : 0;
        const bool known = job.end && !ec;
        ok = job.work ? job.work() : job.end ? WriteEnd(job.file, job.text) : WriteWhole(job.file, job.text);
        if (!ok && known) fs::resize_file(job.file, size, ec);  // half of it does not stay before the next try
      }
      if (!ok && failed_) failed_(job.file);
      guard.lock();
      busy_ = false;
      jobs_.pop_front();
      if (jobs_.empty()) idle_.notify_all();
    }
  }
  std::mutex lock_;
  std::condition_variable wake_, idle_;
  std::deque<Job> jobs_;
  std::function<void(const fs::path&)> failed_;
  bool on_ = false, busy_ = false;
};
inline Writer& Files() { static auto* writer = new Writer; return *writer; }  // never destroyed: its thread is detached
}  // namespace ht::disk
