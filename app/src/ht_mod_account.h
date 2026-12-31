#pragma once
// The account of the site this launcher is linked to: to give stars to the boats without leaving it, and to read what the
// site tells the owner of a boat. The player confirms a code on the site; the password never comes here. The key kept
// only lets the launcher rate, and is sent to nobody but the site it came from.
//
//   <settings>/mods/account.json     {site, token, name}
#include "ht_mod_catalog.h"

namespace ht::mods {
struct Told { std::string id, name, reason; int votes = 0; double rating = 0; };  // a boat of the player the site took out

class Account {
 public:
  enum class Trouble { kNone, kNetwork, kCode, kRefused };
  Account() : s_(std::make_shared<Shared>()) {}
  ~Account() { std::lock_guard guard(s_->lock); s_->closed = true; ++s_->linking; }
  Account(const Account&) = delete;
  Account& operator=(const Account&) = delete;
  void Open(const fs::path& data, const std::string& site) {
    {
      std::lock_guard guard(s_->lock);
      if (s_->data == data && s_->site == site) return;
      s_->data = data; s_->site = site; ++s_->linking;
      Forget(*s_);
      std::error_code ec;
      if (fs::is_regular_file(data / "account.json", ec)) try {
        const auto v = json::Read(update::Slurp(data / "account.json"));
        if (v && (*v)["site"].Text() == site && Key((*v)["token"].Text())) { s_->token = (*v)["token"].Text(); s_->name = detail::Clean((*v)["name"].Text(), 48); }
      } catch (const std::exception&) {}
    }
    Refresh();
  }
  bool Linked() const { std::lock_guard guard(s_->lock); return !s_->token.empty(); }
  std::string Name() const { std::lock_guard guard(s_->lock); return s_->name; }
  // The stars the player gave; 0 when none.
  int Stars(const std::string& id) const { std::lock_guard guard(s_->lock); const auto it = s_->votes.find(id); return it == s_->votes.end() ? 0 : it->second; }
  bool Own(const std::string& id) const { std::lock_guard guard(s_->lock); return s_->own.contains(id); }
  std::vector<Told> News() const { std::lock_guard guard(s_->lock); return s_->told; }
  std::string Code() const { std::lock_guard guard(s_->lock); return s_->code; }
  bool Busy() const { std::lock_guard guard(s_->lock); return s_->busy > 0; }
  Trouble Problem() const { std::lock_guard guard(s_->lock); return s_->trouble; }
  unsigned Voted() const { return s_->voted; }  // changes when a vote arrived: the list of the site is another
  void Refresh() { if (Linked()) Send("state", json::Value::Map()); }
  void Vote(const std::string& id, int stars) {
    if (!detail::Id(id) || stars < 0 || stars > 5) return;
    auto v = json::Value::Map(); v.Put("id", json::Value::Of(id)); v.Put("stars", json::Value::Of(double(stars)));
    Send("vote", std::move(v));
  }
  void Read(const std::string& id) { auto v = json::Value::Map(); v.Put("id", json::Value::Of(id)); Send("notice", std::move(v)); }
  void Leave() {
    std::string token;
    { std::lock_guard guard(s_->lock); token = s_->token; Forget(*s_); std::error_code ec; fs::remove(s_->data / "account.json", ec); }
    if (!token.empty()) std::thread([s = s_, token] { long status; Ask(*s, "leave", "{}", token, status); }).detach();
  }
  // Asks the site for a code and waits until the player confirms it there; then gives the stars that were wanted.
  void Link(const std::string& id = {}, int stars = 0) {
    unsigned mine;
    { std::lock_guard guard(s_->lock); mine = ++s_->linking; s_->code.clear(); s_->trouble = Trouble::kNone; }
    std::thread([this_ = s_, mine, id, stars] { Wait(this_, mine, id, stars); }).detach();
  }
  void StopLinking() { std::lock_guard guard(s_->lock); ++s_->linking; s_->code.clear(); }

 private:
  struct Shared {
    mutable std::mutex lock;
    std::mutex line;  // one question at a time: the last star given is the one that stays
    fs::path data;
    std::string site, token, name, code;
    std::map<std::string, int> votes;
    std::set<std::string> own;
    std::vector<Told> told;
    Trouble trouble = Trouble::kNone;
    unsigned linking = 0;
    int busy = 0;
    bool closed = false;
    std::atomic<unsigned> voted = 0;
  };
  static bool Key(const std::string& t) { return t.size() == 64 && t.find_first_not_of("0123456789abcdef") == t.npos; }
  static void Forget(Shared& s) { s.token.clear(); s.name.clear(); s.votes.clear(); s.own.clear(); s.told.clear(); s.trouble = Trouble::kNone; }
  // The answer, or nothing without a connection. Any status is an answer.
  static std::optional<json::Value> Ask(Shared& s, const std::string& what, const std::string& body, const std::string& token, long& status) {
    status = 0;
    std::string site;
    { std::lock_guard guard(s.lock); site = s.site; }
    if (site.empty()) return {};
    try {
      update::Post post{body, token};
      std::string text;
      if (!update::Fetch(site + "api/launcher/" + what, [&](const char* p, size_t n) { if (text.size() + n > (2u << 20)) return false; text.append(p, n); return true; }, nullptr, false, &post)) return {};
      status = post.status;
      if (auto v = json::Read(text)) return *v;
    } catch (const std::exception&) {}
    status = 0;
    return {};
  }
  static void Take(Shared& s, const json::Value& v) {
    s.name = detail::Clean(v["name"].Text(), 48);
    s.votes.clear(); s.own.clear(); s.told.clear();
    for (const auto& i : v["votes"].list) if (const int n = i["stars"].Index(); n >= 1 && n <= 5) s.votes[i["id"].Text()] = n;
    for (const auto& i : v["own"].list) s.own.insert(i.Text());
    for (const auto& i : v["notices"].list)
      if (detail::Id(i["id"].Text())) s.told.push_back({i["id"].Text(), detail::Clean(i["name"].Text(), 48), i["reason"].Text(), std::max(0, i["votes"].Index()), std::clamp(i["rating"].Number(), 0.0, 5.0)});
  }
  static void Tell(Shared& s, const std::string& what, const std::string& body) {
    std::lock_guard line(s.line);
    std::string token;
    { std::lock_guard guard(s.lock); token = s.token; }
    if (token.empty()) return;
    long status = 0;
    const auto v = Ask(s, what, body, token, status);
    std::lock_guard guard(s.lock);
    if (s.token != token) return;
    if (status == 401) { Forget(s); std::error_code ec; fs::remove(s.data / "account.json", ec); s.trouble = Trouble::kRefused; return; }
    s.trouble = !v || status >= 500 ? Trouble::kNetwork : status == 200 ? Trouble::kNone : Trouble::kRefused;
    if (v && status == 200) { Take(s, *v); if (what == "vote") ++s.voted; }
  }
  void Send(const std::string& what, json::Value body) {
    { std::lock_guard guard(s_->lock); if (s_->token.empty()) return; ++s_->busy; }
    std::thread([s = s_, what, text = json::Write(body)] { Tell(*s, what, text); std::lock_guard guard(s->lock); --s->busy; }).detach();
  }
  static void Wait(std::shared_ptr<Shared> s, unsigned mine, std::string id, int stars) {
    const auto over = [&] { return s->closed || s->linking != mine; };
    const auto fail = [&](Trouble t) { std::lock_guard guard(s->lock); if (!over()) { s->trouble = t; s->code.clear(); } };
    long status = 0;
    const auto first = Ask(*s, "start", "{}", {}, status);
    if (!first || status != 200) return fail(Trouble::kNetwork);
    const auto secret = (*first)["secret"].Text();
    if (!Key(secret)) return fail(Trouble::kNetwork);
    { std::lock_guard guard(s->lock); if (over()) return; s->code = detail::Clean((*first)["code"].Text(), 12); }
    const std::string body = "{\"secret\":\"" + secret + "\"}";
    for (int turn = 0; turn < 240; ++turn) {  // ten minutes: what the code lasts
      for (int i = 0; i < 10; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(250)); std::lock_guard guard(s->lock); if (over()) return; }
      const auto v = Ask(*s, "check", body, {}, status);
      if (!v || status >= 500) continue;  // the connection may come back
      if (status != 200) return fail(Trouble::kCode);
      const auto token = (*v)["token"].Text();
      if (!Key(token)) continue;
      {
        std::lock_guard guard(s->lock);
        if (over()) return;
        Forget(*s);
        s->token = token; s->name = detail::Clean((*v)["name"].Text(), 48); s->code.clear();
        auto keep = json::Value::Map();
        keep.Put("site", json::Value::Of(s->site)); keep.Put("token", json::Value::Of(token)); keep.Put("name", json::Value::Of(s->name));
        try { std::error_code ec; fs::create_directories(s->data, ec); update::WriteDurable(s->data / "account.json", json::Write(keep) + "\n"); } catch (const std::exception&) {}
        ++s->busy;
      }
      auto vote = json::Value::Map(); vote.Put("id", json::Value::Of(id)); vote.Put("stars", json::Value::Of(double(stars)));
      Tell(*s, stars && detail::Id(id) ? "vote" : "state", stars ? json::Write(vote) : "{}");
      Trouble refused; { std::lock_guard guard(s->lock); refused = s->trouble; }
      if (stars && refused == Trouble::kRefused) Tell(*s, "state", "{}");  // their own boat: what is theirs still has to come
      std::lock_guard guard(s->lock); --s->busy;
      return;
    }
    fail(Trouble::kCode);
  }
  std::shared_ptr<Shared> s_;
};
}  // namespace ht::mods
