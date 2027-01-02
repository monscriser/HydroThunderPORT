// What the launcher makes of each answer of the site when it sends something (stars, a code): a refusal is an answer, a
// site that is not there is not. site_answer_test <port of site_answer_server.py>
#include <cstdio>

#include "../../../app/src/ht_mod_account.h"
using namespace ht;
namespace fs = std::filesystem;
static int bad = 0;
static void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok   " : "WRONG", what); bad += !ok; }
int main(int, char** argv) {
  const std::string site = std::string("http://127.0.0.1:") + argv[1] + "/";
  for (const int want : {200, 401, 403, 404, 429, 503, 302}) {
    update::Post post{"{}", {}};
    std::string text;
    bool ok = false;
    try { ok = update::Fetch(site + std::to_string(want), [&](const char* p, size_t n) { text.append(p, n); return true; }, nullptr, false, &post); } catch (const std::exception&) {}
    Check(want == 302 ? !ok : ok && post.status == want && text == "{\"error\":\"x\"}", ("status " + std::to_string(want)).c_str());
  }
  // The owner of a boat rates it: refused, not "no connection".
  const auto data = fs::temp_directory_path() / ("ht-site-answer-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(data);
  update::WriteDurable(data / "account.json", "{\"site\":\"" + site + "\",\"token\":\"" + std::string(64, 'a') + "\",\"name\":\"Piloto\"}");
  {
    mods::Account a;
    a.Open(data, site);
    const auto wait = [&] { for (int i = 0; i < 100 && a.Busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50)); };
    wait();
    a.Vote("community.00000000-0000-0000-0000-000000000001", 5);
    wait();
    Check(a.Problem() == mods::Account::Trouble::kRefused && a.Linked(), "stars on one's own boat are refused");
    a.Open(data, "http://127.0.0.1:1/");
  }
  // Stars without an account.
  {
    const auto visit = site + "visit/", one = std::string("community.00000000-0000-0000-0000-000000000001"), two = std::string("community.00000000-0000-0000-0000-000000000002"), own = std::string("community.00000000-0000-0000-0000-000000000009");
    const auto room = data / "visit";
    fs::create_directories(room);
    const auto wait = [](const mods::Account& a) { for (int i = 0; i < 100 && a.Busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50)); };
    const auto key = [&] { std::error_code ec; return fs::exists(room / "account.json", ec) ? update::Slurp(room / "account.json") : std::string(); };
    std::string first;
    {
      mods::Account a;
      a.Open(room, visit);
      wait(a);
      Check(key().empty() && !a.Busy(), "nothing is asked of the site before the first star");
      a.Vote(one, 4);
      wait(a);
      first = key();
      Check(a.Stars(one) == 4 && !a.Linked() && a.Problem() == mods::Account::Trouble::kNone && first.find("\"guest\"") != first.npos, "stars without an account");
      a.Vote(one, 2);
      wait(a);
      Check(a.Stars(one) == 2 && key() == first, "other stars, with the same key");
      a.Vote(own, 5);
      wait(a);
      Check(a.Problem() == mods::Account::Trouble::kRefused && a.Stars(one) == 2, "a refusal keeps the rest");
    }
    {
      mods::Account a;  // the game, after the launcher
      a.Open(room, visit);
      wait(a);
      Check(a.Stars(one) == 2, "the key is of both");
      update::Post post{"{}", {}};
      update::Fetch(visit + "api/launcher/forget", [](const char*, size_t) { return true; }, nullptr, false, &post);
      a.Vote(two, 5);
      wait(a);
      Check(a.Stars(two) == 5 && key() != first && !key().empty() && a.Problem() == mods::Account::Trouble::kNone, "a key the site lost is changed and the star goes");
      a.Link();
      for (int i = 0; i < 120 && !a.Linked(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      wait(a);
      Check(a.Linked() && a.Name().empty() == false && a.Stars(two) == 5, "the account takes the stars of the visitor");
      a.Vote(two, 0);
      wait(a);
      Check(a.Stars(two) == 0, "a star is taken back");
      update::Fetch(visit + "api/launcher/forget", [](const char*, size_t) { return true; }, nullptr, false, &post);
      a.Vote(two, 3);
      wait(a);
      Check(a.Problem() == mods::Account::Trouble::kEnded && !a.Linked(), "an account the site lost says so");
    }
  }
  fs::remove_all(data);
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
