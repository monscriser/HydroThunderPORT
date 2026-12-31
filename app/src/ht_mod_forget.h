#pragma once
// A mod removed for good takes along what the profiles have of it: paint, upgrades, statistics, last choice, and in Original the skins bought. The
// game reads those files once, when it opens, so the removal only writes the boat down (Store::Forget) and this does it
// while nobody has them open: before the game reads the profile, or in the launcher with the game closed.
#include <fstream>

#include "ht_history.h"
#include "ht_last_choice.h"
#include "ht_paint_share.h"
#include "ht_wallet.h"

namespace ht::mods {
inline void ForgetBoats(const std::filesystem::path& reworked, const std::filesystem::path& original, const std::filesystem::path& data) {
  namespace fs = std::filesystem;
  std::error_code ec;
  std::set<std::string> boats;
  {
    std::ifstream in(data / "forget.txt", std::ios::binary);
    for (std::string line; std::getline(in, line);) if (line.starts_with("Mod_") && paint::PlainId(line)) boats.insert(line);
  }
  if (boats.empty()) return;
  bool ok = true;
  for (const auto& profile : {reworked, original}) {
    if (!fs::is_directory(profile, ec)) continue;
    wallet::Wallet money;
    history::History past;
    reworked::LastChoice last;
    money.Open(profile); past.Open(profile, false); last.Open(profile);
    const auto garage = profile / "garage";
    std::vector<fs::path> gone;
    for (const auto& folder : {garage / "pinturas", garage / "pinturas" / "removidas"})
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == ".zip") try {
        if (const auto p = share::Read(update::Zip(it->path()).Read("pintura.txt", 200000)); p && boats.contains(p->boat)) gone.push_back(it->path());
      } catch (const std::exception&) {}
    for (const auto& b : boats) {
      ok = money.Forget(b) && past.Forget(b) && last.Forget(b) && ok;
      gone.push_back(garage / (b + ".txt"));
    }
    for (const auto& file : gone) { fs::remove(file, ec); ok = ok && !fs::exists(file, ec); }
  }
  REXLOG_INFO("[ht-mods] {} removed boats left the profile{}", boats.size(), ok ? "" : ", not whole: again next time");
  if (ok) fs::remove(data / "forget.txt", ec);
}
}  // namespace ht::mods
