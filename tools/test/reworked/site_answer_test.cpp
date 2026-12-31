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
  fs::remove_all(data);
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
