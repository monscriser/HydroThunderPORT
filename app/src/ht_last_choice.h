#pragma once
// The last boat, level and skin of each player, and the boats raced as they left the factory ("Stock:<boat>"), in the profile of Reworked (last_choice.txt). The game remembers them
// only while it is open. Plain text, one "player key=value" per line; a line that is not understood is ignored.
#include "ht_disk.h"
#include <sstream>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
namespace ht::reworked {
class LastChoice {
 public:
  void Open(const std::filesystem::path& profile) {
    file_ = profile / "last_choice.txt";
    values_.clear();
    std::ifstream in(file_);
    std::string line;
    if (!std::getline(in, line) || line.rfind("HTH-CHOICE-1", 0) != 0) return;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const auto equal = line.find('=');
      if (equal == std::string::npos || equal < 3 || line[0] < '0' || line[0] > '3' || line[1] != ' ') continue;
      if (const auto key = line.substr(2, equal - 2), value = line.substr(equal + 1); Known(key) && Plain(value))
        values_[{unsigned(line[0] - '0'), key}] = value;
    }
  }
  std::string Get(unsigned player, const std::string& key) const {
    const auto it = values_.find({player, key});
    return it == values_.end() ? std::string() : it->second;
  }
  // False only when the file could not be written.
  bool Set(unsigned player, const std::string& key, const std::string& value) {
    if (file_.empty() || player > 3 || !Known(key) || !Plain(value)) return true;
    auto& now = values_[{player, key}];
    if (now == value) return true;
    now = value;
    return Save();
  }
  bool Forget(const std::string& boat) {  // it was removed for good
    const auto before = values_.size();
    for (unsigned player = 0; player < 4; ++player) {
      if (Get(player, "Body") == boat) values_.erase({player, "Body"}), values_.erase({player, "Skin"});
      values_.erase({player, "Stock:" + boat});
    }
    return values_.size() == before || Save();
  }

 private:
  bool Save() {
    std::ostringstream out;
    out << "HTH-CHOICE-1\n";
    for (const auto& [at, text] : values_) out << at.first << ' ' << at.second << '=' << text << '\n';
    return disk::Files().Put(file_, out.str());  // replaces the old one in one step
  }
  static bool Known(const std::string& key) { return key == "Body" || key == "Difficulty" || key == "Skin" || (key.rfind("Stock:", 0) == 0 && Plain(key.substr(6))); }
  static bool Plain(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (unsigned char c : value) if (!std::isalnum(c) && c != '_' && c != '-' && c != '.') return false;
    return true;
  }
  std::filesystem::path file_;
  std::map<std::pair<unsigned, std::string>, std::string> values_;
};
inline LastChoice& Choices() { static LastChoice choices; return choices; }
}  // namespace ht::reworked
