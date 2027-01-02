#pragma once
// The boats of the site: reads its list, keeps the last whole one for when there is no network, fetches the pictures and
// downloads one ZIP. The pictures are only in memory: they go when the page closes and take no disk. What it downloads is not trusted here either: the address has to be of the site, the size and the
// SHA-256 those of the list, and then ht_mod_store.h checks it like any other ZIP. Nothing is sent but the address asked.
//
//   <settings>/mods/catalog.json     the last whole list
//                  /incoming/<..>    a download that is not finished; never in MODS
#include <condition_variable>
#include <deque>

#include "ht_mod_store.h"
#include "ht_update_fetch.h"

namespace ht::mods {
inline constexpr const char* kCatalog = "https://hydrothunderport.pages.dev/catalog.json";

// What inspired a boat, chosen by the author when sending it. The same codes as the site (worker/community.mjs); anything
// else, or a site from before the categories, is "outros".
struct Category { const char* code; const char* name[3]; };
inline constexpr Category kCategories[] = {
  {"futurista", {"Futurista", "Futuristic", "Futurista"}}, {"anime", {"Anime", "Anime", "Anime"}}, {"pirata", {"Pirata", "Pirate", "Pirata"}},
  {"corrida", {"Corrida", "Racing", "Carreras"}}, {"militar", {"Militar", "Military", "Militar"}}, {"classico", {"Clássico", "Classic", "Clásico"}},
  {"animais", {"Animais", "Animals", "Animales"}}, {"terror", {"Terror", "Horror", "Terror"}},
  {"filmes", {"Filmes e jogos", "Movies and games", "Películas y juegos"}}, {"outros", {"Outros", "Other", "Otros"}}};
inline constexpr int kCategoryCount = int(std::size(kCategories));
inline int CategoryOf(const std::string& code) {
  for (int k = 0; k < kCategoryCount; ++k) if (code == kCategories[k].code) return k;
  return kCategoryCount - 1;
}
// One boat of the site. Anything but the id, the version and the name may be missing.
struct Offer {
  std::string id, version, name, author, hull, description, profile, accent, page, preview, video, viewer, download, sha;
  uint64_t bytes = 0;
  double rating = 0;
  int downloads = 0;                         // how many times it was downloaded, by the site
  int votes = 0, jets = 0, triangles = 0;
  int category = kCategoryCount - 1;         // of kCategories
  double length = 0, width = 0, height = 0;  // metres, by the author
  std::array<int, 5> bars{};                 // kSpecs, by the author; all zero: those of the original it is made on
  int skins = 0;                             // how many it has, when more than one
  bool paid = false;                         // all but the first are bought in the game
  std::vector<std::string> tiers;            // the rarity of each, when its author chose one
  bool community = false;
  std::string status;                        // of a boat of the community: pending, approved, low
  int needed = 0;                            // ratings it needs to stay
  double ends = 0;                           // when they are counted, in seconds since 1970; 0 when it already stays
  double created = 0;                        // when it was sent, in ms since 1970; 0 when the site does not tell
  bool fresh = false;                        // in the list the site gave now: only these may be installed
  bool Whole() const { return !download.empty() && sha.size() == 64 && bytes; }
};
// The order of the list. With `best`, the ratings decide: few votes weigh little (as on the site), and a boat nobody has
// rated is last. Without it, the most downloaded, as on the site; equal ones stay in the order the site sent them.
inline void Order(std::vector<Offer>& offers, bool best) {
  const auto rank = [](const Offer& o) { return o.votes ? (o.rating * o.votes + 15) / (o.votes + 5) : 0.0; };
  std::stable_sort(offers.begin(), offers.end(), [&](const Offer& a, const Offer& b) {
    if (best) return rank(a) != rank(b) ? rank(a) > rank(b) : a.votes > b.votes;
    return a.downloads > b.downloads;
  });
}
enum class Network { kNever, kAsking, kWhole, kPartial, kOffline };

namespace detail {
// https://<host> of an address, with the slash; empty when it is not one we use.
inline std::string Origin(const std::string& url) {
  if (!url.starts_with("https://") && !update::LocalTest(url)) return {};
  for (const char c : url) if (uint8_t(c) <= 32 || uint8_t(c) >= 127 || c == '\\' || c == '"') return {};
  const auto end = url.find('/', url.find("//") + 2);
  if (end == url.npos) return {};
  const auto host = url.substr(0, end + 1);
  return host.find('@') == host.npos ? Small(host) : std::string();
}
// The address of something of a boat, whole or from the root of the site; empty when it is not of the site.
inline std::string Address(const json::Value& whole, const json::Value& relative, const std::string& origin) {
  auto url = whole.Text();
  if (url.empty() && !relative.Text().empty()) url = origin + relative.Text().substr(relative.Text().front() == '/');
  return url.size() < 1024 && Origin(url) == origin ? url : std::string();
}
}  // namespace detail

struct Listing { std::vector<Offer> offers; bool limited = false; };
// Nothing when it is not a list of version 1. A boat with something wrong in it is left out, not the whole list.
inline std::optional<Listing> ReadListing(const std::string& text, const std::string& address) {
  using namespace detail;
  const auto origin = Origin(address);
  const auto v = json::Read(text);
  if (!v || origin.empty() || (*v)["formatVersion"].Index() != 1 || (*v)["items"].kind != json::Value::kList) return {};
  Listing out;
  out.limited = (*v)["limited"].Flag();
  std::set<std::string> seen;
  for (const auto& i : (*v)["items"].list) {
    if (out.offers.size() >= 2000) break;
    Offer o;
    o.id = i["id"].Text(); o.version = Clean(i["version"].Text(), 24); o.name = Capitals(Clean(i["name"].Text(), 48));
    if (!Id(o.id) || o.version.empty() || o.name.empty() || !seen.insert(o.id).second) continue;
    o.author = Clean(i["author"].Text(), 48); o.hull = Clean(i["hull"].Text(), 48);
    o.category = CategoryOf(i["category"].Text());
    o.description = Clean(i["description"].Text(), 600); o.profile = Clean(i["profile"].Text(), 80); o.accent = Clean(i["accent"].Text(), 9);
    o.preview = Address(i["previewUrl"], i["preview"], origin); o.video = Address(i["videoUrl"], i["video"], origin);
    o.viewer = Address(i["viewerUrl"], i["viewer"], origin); o.page = Address(i["page"], json::Value(), origin);
    o.download = Address(i["downloadUrl"], i["archive"], origin);
    o.sha = Small(i["archiveSha256"].Text());
    if (o.sha.size() != 64 || o.sha.find_first_not_of("0123456789abcdef") != o.sha.npos) o.sha.clear();
    if (const double b = i["sizeBytes"].Number(); b >= 1 && b <= double(Limits::kZip)) o.bytes = uint64_t(b);
    o.rating = std::clamp(i["rating"].Number(), 0.0, 5.0); o.votes = std::max(0, i["voteCount"].Index());
    const auto& s = i["specs"];
    o.jets = std::max(0, s["boostOutlets"].Index()); o.triangles = std::max(0, s["triangles"].Index());
    o.skins = int(std::min(s["skins"].list.size(), size_t(8))); o.paid = i["paidSkins"].Flag() && o.skins > 1;
    for (const auto& t : i["skinTiers"].list) if (o.tiers.size() < size_t(o.skins)) o.tiers.push_back(glb::Tier(t.Text()) ? t.Text() : std::string());
    if (s["bars"]["speed"].Number() > 0) { for (size_t k = 0; k < kSpecs.size(); ++k) o.bars[k] = std::clamp(int(s["bars"][kSpecs[k]].Number(6)), 1, 10); o.bars = Fair(o.bars); }
    const auto& d = s["dimensionsMeters"]["normal"];
    o.length = d["length"].Number(); o.width = d["width"].Number(); o.height = d["height"].Number();
    o.downloads = std::max(0, i["downloads"].Index());
    o.community = i["community"].Flag(); o.status = i["status"].Text(); o.created = i["created"].Number();
    o.needed = std::clamp(i["votesNeeded"].Index(), 0, 1000); o.ends = std::max(0.0, i["reviewEnds"].Number() / 1000);
    out.offers.push_back(std::move(o));
  }
  return out;
}

class Catalog {
 public:
  Catalog() : s_(std::make_shared<Shared>()) {}
  ~Catalog() { Close(); }
  Catalog(const Catalog&) = delete;
  Catalog& operator=(const Catalog&) = delete;
  // `address`: of the list. Shows the kept one at once; Refresh asks the site.
  void Open(const fs::path& data, std::string address = kCatalog) {
    std::lock_guard guard(s_->lock);
    if (s_->data == data && s_->address == address) return;
    s_->data = data; s_->address = std::move(address);
    s_->network = Network::kNever;
    s_->offers.clear();
    std::error_code ec;
    fs::remove_all(data / "covers", ec);  // where versions before this one kept the pictures
    std::vector<fs::path> left;           // a download the program did not live to finish
    for (fs::directory_iterator it(data / "incoming", ec), end; !ec && it != end; it.increment(ec)) if (std::error_code e; fs::file_time_type::clock::now() - it->last_write_time(e) > std::chrono::hours(1)) left.push_back(it->path());
    for (const auto& f : left) fs::remove(f, ec);
    if (fs::is_regular_file(data / "catalog.json", ec)) try {
      if (auto l = ReadListing(update::Slurp(data / "catalog.json"), s_->address)) s_->offers = std::move(l->offers);
    } catch (const std::exception&) {}
    ++s_->turn;
  }
  std::string Origin() const { std::lock_guard guard(s_->lock); return detail::Origin(s_->address); }
  void Refresh() {
    std::lock_guard guard(s_->lock);
    if (s_->network == Network::kAsking || s_->address.empty()) return;
    s_->network = Network::kAsking;
    ++s_->turn;
    std::thread([s = s_] { Ask(*s); }).detach();  // holds what it needs: closing the window never waits for the network
  }
  std::vector<Offer> Offers() const { std::lock_guard guard(s_->lock); return s_->offers; }
  Network State() const { std::lock_guard guard(s_->lock); return s_->network; }
  unsigned Turn() const { return s_->turn; }
  // The picture of a boat, or nothing yet. Asked for once.
  std::vector<uint8_t> Cover(const Offer& o) {
    if (o.preview.empty()) return {};
    const auto key = Key(o);
    std::lock_guard guard(s_->lock);
    for (const auto& [name, bytes] : s_->pictures) if (name == key) return {bytes.begin(), bytes.end()};
    if (s_->asked.insert(key).second) {
      s_->wanted.push_back({o.preview, key});
      if (s_->painters < 3) { ++s_->painters; std::thread([s = s_] { Pictures(*s); }).detach(); }
    }
    return {};
  }
  // Downloads the ZIP of a boat to a file of ours. Slow: not on the thread of the window. Returns why not, or nothing.
  std::string Download(const Offer& o, fs::path& to, const std::function<bool(uint64_t done)>& progress) const {
    fs::path data;
    std::string origin;
    { std::lock_guard guard(s_->lock); data = s_->data; origin = detail::Origin(s_->address); }
    if (!o.Whole() || detail::Origin(o.download) != origin) return "site-offer";
    std::error_code ec;
    fs::create_directories(data / "incoming", ec);
    to = data / "incoming" / (o.sha.substr(0, 32) + ".zip");
    fs::remove(to, ec);
    if (const auto space = fs::space(data, ec); !ec && space.available < o.bytes * 2 + (32u << 20)) return "disk-full";
    std::string body;
    bool large = false, stopped = false;
    try {
      body.reserve(size_t(o.bytes));
      update::Fetch(o.download, [&](const char* bytes, size_t n) {
        if (body.size() + n > o.bytes) { large = true; return false; }
        body.append(bytes, n);
        if (!progress || progress(body.size())) return true;
        stopped = true;
        return false;
      }, nullptr, false);
    } catch (const std::exception&) { return "site-network"; }
    if (stopped) return "stopped";
    if (large || body.size() != o.bytes) return "site-size";
    if (update::Hash(body.data(), body.size()) != o.sha) return "site-hash";
    try { update::WriteDurable(to, body); } catch (const std::exception&) { return "folder-write"; }
    return {};
  }
  void Close() { std::lock_guard guard(s_->lock); s_->closed = true; s_->wanted.clear(); }

 private:
  struct Shared {
    mutable std::mutex lock;
    fs::path data;
    std::string address;
    std::vector<Offer> offers;
    Network network = Network::kNever;
    std::set<std::string> asked;
    std::deque<std::pair<std::string, std::string>> pictures;  // the oldest first, up to kPictures bytes
    size_t held = 0;
    std::deque<std::pair<std::string, std::string>> wanted;
    int painters = 0;
    bool closed = false;
    std::atomic<unsigned> turn = 0;
  };
  static constexpr size_t kPictures = 48u << 20;
  static std::string Key(const Offer& o) { const auto t = o.preview + "|" + o.version + "|" + o.sha; return update::Hash(t.data(), t.size()).substr(0, 40); }
  static std::string Get(const std::string& url, size_t most) {
    std::string body;
    if (!update::Fetch(url, [&](const char* bytes, size_t n) { if (body.size() + n > most) return false; body.append(bytes, n); return true; }, nullptr, false)) update::Unreachable();
    return body;
  }
  static void Ask(Shared& s) {
    std::string address, text;
    fs::path data;
    { std::lock_guard guard(s.lock); address = s.address; data = s.data; }
    std::optional<Listing> now;
    try { text = Get(address, 8u << 20); now = ReadListing(text, address); } catch (const std::exception&) {}
    if (now && !now->limited) try {
      std::error_code ec;
      fs::create_directories(data, ec);
      update::WriteDurable(data / "catalog.json", text);
    } catch (const std::exception&) {}
    std::lock_guard guard(s.lock);
    if (s.address != address || s.data != data) { s.network = Network::kNever; ++s.turn; return; }
    for (auto& o : s.offers) o.fresh = false;
    if (!now) s.network = Network::kOffline;
    else {
      for (auto& o : now->offers) o.fresh = true;
      if (now->limited) {  // the rest of what was known stays, to be seen
        for (auto& o : s.offers)
          if (std::none_of(now->offers.begin(), now->offers.end(), [&](const Offer& n) { return n.id == o.id; })) now->offers.push_back(std::move(o));
        s.network = Network::kPartial;
      } else s.network = Network::kWhole;  // what the site took out is gone from here too
      s.offers = std::move(now->offers);
      s.asked.clear();
    }
    ++s.turn;
  }
  static void Pictures(Shared& s) {
    for (;;) {
      std::pair<std::string, std::string> one;
      {
        std::lock_guard guard(s.lock);
        if (s.wanted.empty() || s.closed) { --s.painters; return; }
        one = std::move(s.wanted.front()); s.wanted.pop_front();
      }
      try {
        auto body = Get(one.first, 12u << 20);
        std::lock_guard guard(s.lock);
        s.held += body.size();
        s.pictures.emplace_back(one.second, std::move(body));
        for (; s.held > kPictures && s.pictures.size() > 1; s.pictures.pop_front()) { s.held -= s.pictures.front().second.size(); s.asked.erase(s.pictures.front().first); }
        ++s.turn;
      } catch (const std::exception&) {}
    }
  }
  std::shared_ptr<Shared> s_;
};
}  // namespace ht::mods
