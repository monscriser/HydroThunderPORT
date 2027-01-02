#pragma once
// What the tab of the mods in the game works with. Everything slow (disk, network, building a boat, pictures) is done on two
// threads that live as long as this object: the game only asks and reads what is ready. ht_mods_menu.h has the pages.
#include "ht_garage_files.h"
#include "ht_mod_account.h"
#include "ht_mod_catalog.h"
#include "ht_mod_place.h"
#include "ht_mod_view.h"
#include "ht_mod_words.h"
#include "ht_mods.h"
#include "ht_paint_share.h"

namespace ht::mods {
class Desk {
 public:
  using Load = std::function<std::optional<texture::Image>()>;
  using Picture = std::shared_ptr<const texture::Image>;
  struct Zip { fs::path file; std::string name, place; bool paint = false; };
  struct Received { share::Opened opened; bool here = false; std::string over; };  // `over`: the one kept with the same name
  struct Word { std::string text; bool bad = false; };
  using Place = std::pair<std::string, fs::path>;  // where ZIPs are looked for, and what it is called

  Desk(fs::path data, std::string address, int lang) : data_(std::move(data)), address_(std::move(address)), lang_(lang) {
    worker_ = std::thread([this] { Loop(); });
    aside_ = std::thread([this] { Aside(); });
  }
  ~Desk() {  // may wait for a boat being built: never on the thread of the game (Away)
    Stop();
    worker_.join();
    aside_.join();
    DropPeek();
  }
  void Stop() { std::lock_guard guard(lock_); stop_ = cancel_ = true; jobs_.clear(); tasks_.clear(); wanted_.reset(); wake_.notify_all(); }
  static void Away(std::unique_ptr<Desk> desk) { if (!desk) return; desk->Stop(); std::thread([d = std::move(desk)]() mutable { d.reset(); REXLOG_INFO("[ht-mods] tab closed, its threads ended"); }).detach(); }

  Store& Boats() { return Mine(); }
  Catalog& Site() { return catalog_; }
  Account& Stars() { return account_; }
  bool Busy() { std::lock_guard guard(lock_); return busy_ || !jobs_.empty(); }
  bool Downloading() { std::lock_guard guard(lock_); return part_ >= 0; }
  std::string Status() {
    std::lock_guard guard(lock_);
    if (!busy_) return {};
    return part_ < 0 ? label_ : label_ + "  " + std::to_string(int(part_ * 100)) + "%";
  }
  void Cancel() { cancel_ = true; }
  std::optional<Word> Said() { std::lock_guard guard(lock_); if (words_.empty()) return {}; auto w = std::move(words_.front()); words_.pop_front(); return w; }
  std::vector<std::pair<std::string, About>> Gone() { std::lock_guard guard(lock_); return gone_; }
  std::vector<Zip> Zips(bool* ready = nullptr) { std::lock_guard guard(lock_); if (ready) *ready = zips_ready_; return zips_; }
  std::shared_ptr<const Received> Paint() { std::lock_guard guard(lock_); return paint_; }
  unsigned Turn() const { return turn_ + Mine().Turn() + catalog_.Turn(); }

  // One after the other, each with a look at the folder after it. The text of `done` is said when it went well.
  void Add(std::string label, std::function<std::string()> work, std::string done = {}) {
    std::lock_guard guard(lock_);
    if (stop_) return;
    jobs_.push_back({std::move(label), std::move(work), std::move(done)});
    wake_.notify_all();
  }
  void Install(const Offer& offer) {
    Add(In("Baixando ", "Downloading ", "Descargando ") + offer.name, [this, offer] {
      fs::path zip;
      auto why = Mine().Room(offer.id);  // before the download
      if (why.empty()) why = Bring(offer, zip);
      if (why.empty()) why = Mine().Install(zip, offer.id, nullptr, offer.version);
      std::error_code ec;
      if (!zip.empty()) fs::remove(zip, ec);
      return why;
    }, offer.name + InGame());
  }
  // A boat of the site to look at and nothing else: its ZIP is a passing file, deleted once the boat is in memory (DropPeek).
  void Peek(const Offer& offer) {
    Add(In("Baixando ", "Downloading ", "Descargando ") + offer.name, [this, offer] {
      DropPeek();
      fs::path zip;
      const auto why = Bring(offer, zip);
      std::error_code ec;
      if (!why.empty()) { if (!zip.empty()) fs::remove(zip, ec); return why; }
      auto item = std::make_shared<Item>(Mine().See(zip));
      std::lock_guard guard(lock_);
      peek_ = std::move(item);
      return std::string();
    });
  }
  std::shared_ptr<const Item> Peeked() { std::lock_guard guard(lock_); return peek_; }
  void DropPeek() { std::shared_ptr<const Item> was; { std::lock_guard guard(lock_); was = std::exchange(peek_, nullptr); } std::error_code ec; if (was) fs::remove(was->from, ec); }
  void Install(const fs::path& file) {  // a boat or a paint, wherever it is; the file stays there
    const auto name = detail::Utf(file.filename());
    Add(In("Conferindo ", "Checking ", "Revisando ") + name, [this, file, name] {
      if (auto o = share::Open(file); o.one) {
        if (!o.error.empty()) return o.error;
        auto r = std::make_shared<Received>();
        for (const auto& b : pack::Boats(pack::Files())) r->here |= b.id == o.paint.boat;
        for (const auto& k : share::Mine(o.paint.boat)) if (k.name == o.paint.name) r->over = k.file;
        r->opened = std::move(o);
        std::lock_guard guard(lock_);
        paint_ = std::move(r); ++turn_;
        return std::string();
      }
      const auto look = Look(file, "");
      if (look.error == "zip-many") {  // the player picks the model once it is there
        if (const auto why = Mine().Prepare(); !why.empty()) return why;
        std::error_code ec;
        fs::copy_file(file, Mine().Folder() / file.filename(), fs::copy_options::skip_existing, ec);
        return std::string(ec ? "folder-write" : "zip-many");
      }
      const auto why = Mine().Install(file, "");
      if (why.empty()) Say(look.name + InGame());
      return why;
    });
  }
  void DropPaint() { std::lock_guard guard(lock_); paint_.reset(); ++turn_; }
  std::string InGame() const { return In(" está pronto. Reinicie o jogo para correr com ele.", " is ready. Restart the game to race with it.", " está listo. Reinicia el juego para correr con él."); }

  // ZIPs of boats and of paints in the folders where a browser leaves them.
  void FindZips(std::vector<Place> places) {
    { std::lock_guard guard(lock_); zips_ready_ = false; ++turn_; }
    Do([this, places = std::move(places)] {
      std::vector<std::pair<fs::file_time_type, Zip>> all;
      std::set<fs::path> seen;
      for (const auto& [name, folder] : places) {
        std::error_code ec;
        if (folder.empty() || !seen.insert(fs::weakly_canonical(folder, ec)).second) continue;
        for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end && !stop_; it.increment(ec)) {
          std::error_code each;
          if (it->is_regular_file(each) && detail::Small(detail::Utf(it->path().extension())) == ".zip") all.push_back({it->last_write_time(each), {it->path(), detail::Utf(it->path().stem()), name}});
        }
      }
      std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
      if (all.size() > 300) all.resize(300);
      std::vector<Zip> out;
      for (auto& [when, zip] : all) {
        if (stop_) return;
        try {  // only the list of names is read
          bool boat = false;
          for (const auto& n : update::Zip(zip.file).Names()) { const auto s = detail::Small(n); boat |= s.ends_with(".glb") || s.ends_with(".blend"); zip.paint |= s == "pintura.txt"; }
          if (boat || zip.paint) out.push_back(std::move(zip));
        } catch (const std::exception&) {}
      }
      std::lock_guard guard(lock_);
      zips_ = std::move(out); zips_ready_ = true; ++turn_;
    });
  }
  // Something short for the second thread.
  void Do(std::function<void()> task) { std::lock_guard guard(lock_); if (stop_) return; tasks_.push_back(std::move(task)); wake_.notify_all(); }
  // The picture of that name, or nothing while it is made. Only the last one asked for is made; one that could not be made is
  // tried again when `turn` is another (a cover that arrived).
  Picture Get(const std::string& key, unsigned turn, Load load) {
    std::lock_guard guard(lock_);
    for (auto& [name, picture] : pictures_) if (name == key) return picture;
    if (const auto it = tried_.find(key); (it != tried_.end() && it->second == turn) || (wanted_ && wanted_->key == key) || making_ == key || stop_) return {};
    wanted_ = Wanted{key, turn, std::move(load)};
    wake_.notify_all();
    return {};
  }

 private:
  struct Job { std::string label; std::function<std::string()> work; std::string done; };
  struct Wanted { std::string key; unsigned turn; Load load; };
  std::string In(const char* pt, const char* en, const char* es) const { return ht::Say(pt, en, es, lang_); }
  std::string Bring(const Offer& offer, fs::path& zip) {
    { std::lock_guard guard(lock_); part_ = 0; }
    auto why = catalog_.Download(offer, zip, [&](uint64_t done) { std::lock_guard guard(lock_); part_ = float(double(done) / double(offer.bytes)); return !cancel_; });
    std::lock_guard guard(lock_);
    part_ = -1; label_ = In("Preparando ", "Preparing ", "Preparando ") + offer.name;
    return why;
  }
  void Say(std::string text, bool bad = false) { std::lock_guard guard(lock_); words_.push_back({std::move(text), bad}); }
  void Check() {
    Mine().Scan();
    LastSeen() = Seen();
    auto gone = Mine().Gone();
    std::lock_guard guard(lock_);
    gone_ = std::move(gone); ++turn_;
  }
  void Loop() {
    catalog_.Open(data_, address_);
    if (!address_.empty()) {
      catalog_.Refresh();  // asked each time the tab is opened
      account_.Open(data_, catalog_.Origin());
    }
    { auto gone = Mine().Gone(); std::lock_guard guard(lock_); gone_ = std::move(gone); ++turn_; }
    for (;;) {
      Job job;
      bool found = false;
      {
        std::unique_lock guard(lock_);
        if (first_) first_ = false; else wake_.wait_for(guard, std::chrono::seconds(2), [&] { return stop_ || !jobs_.empty(); });
        if (stop_) return;
        if (!jobs_.empty()) { job = std::move(jobs_.front()); jobs_.pop_front(); busy_ = found = true; cancel_ = false; label_ = job.label; part_ = -1; }
      }
      if (!found) {  // a ZIP copied by hand, or taken away
        if (Seen() == LastSeen()) continue;
        std::lock_guard guard(lock_);
        busy_ = true; label_ = In("Conferindo os barcos...", "Checking the boats...", "Revisando las lanchas...");
      }
      std::string problem;
      try {
        if (found) problem = job.work();
        if (problem != "stopped") Check();
      } catch (const std::exception& error) { REXLOG_ERROR("[ht-mods] {}", error.what()); if (problem.empty()) problem = "folder-write"; }
      REXLOG_INFO("[ht-mods] tab: {} {}", found ? job.label : "folder checked", problem.empty() ? "done" : problem);
      std::lock_guard guard(lock_);
      busy_ = false; label_.clear(); part_ = -1; ++turn_;
      if (!problem.empty() && problem != "stopped") words_.push_back({(problem == "mod-full" ? std::string() : job.label + "\n") + Reason(problem, lang_), true});
      else if (problem.empty() && !job.done.empty()) words_.push_back({job.done, false});
    }
  }
  void Aside() {
    for (;;) {
      std::function<void()> task;
      std::optional<Wanted> want;
      {
        std::unique_lock guard(lock_);
        wake_.wait(guard, [&] { return stop_ || !tasks_.empty() || wanted_; });
        if (stop_) return;
        if (!tasks_.empty()) { task = std::move(tasks_.front()); tasks_.pop_front(); } else { want = std::exchange(wanted_, std::nullopt); making_ = want->key; }
      }
      if (task) { try { task(); } catch (const std::exception& e) { REXLOG_WARN("[ht-mods] tab: {}", e.what()); } continue; }
      std::optional<texture::Image> image;
      try { image = want->load(); } catch (const std::exception&) {}
      std::lock_guard guard(lock_);
      making_.clear();
      if (!image || !image->width) { tried_[want->key] = want->turn; continue; }
      pictures_.push_back({want->key, std::make_shared<const texture::Image>(std::move(*image))});
      if (pictures_.size() > 24) pictures_.pop_front();
    }
  }

  const fs::path data_;
  const std::string address_;
  const int lang_;
  Catalog catalog_;
  Account account_;
  std::mutex lock_;
  std::condition_variable wake_;
  std::deque<Job> jobs_;
  std::deque<std::function<void()>> tasks_;
  std::deque<Word> words_;
  std::vector<std::pair<std::string, About>> gone_;
  std::vector<Zip> zips_;
  std::shared_ptr<const Received> paint_;
  std::shared_ptr<const Item> peek_;
  std::optional<Wanted> wanted_;
  std::string making_, label_;
  std::map<std::string, unsigned> tried_;
  std::deque<std::pair<std::string, Picture>> pictures_;
  float part_ = -1;
  bool busy_ = false, first_ = true, zips_ready_ = false;
  std::atomic<bool> stop_ = false, cancel_ = false;
  std::atomic<unsigned> turn_ = 0;
  std::thread worker_, aside_;
};
}  // namespace ht::mods
