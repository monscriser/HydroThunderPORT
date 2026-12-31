#pragma once
// The paints of the player on the list of skins. Each skin of a boat has kOwn places after it (BansheeSkin01Rw1, Rw2),
// offered only while they hold a paint: the skin of the game stays as it was made, and ours have the name they were given.
#include <string>
#include <string_view>

namespace ht::paint {
inline constexpr int kOwn = 2;
inline bool OwnSkin(std::string_view skin) { return skin.size() > 7 && skin[skin.size() - 3] == 'R' && skin[skin.size() - 2] == 'w' && skin.back() >= '1' && skin.back() < '1' + kOwn && skin.find("Skin") != skin.npos; }
inline std::string BaseSkin(std::string_view skin) { return std::string(OwnSkin(skin) ? skin.substr(0, skin.size() - 3) : skin); }
inline std::string OwnName(std::string_view base, int i) { return std::string(base) + "Rw" + char('1' + i); }
// The rubber duck is two boats in the files: RubberDucky, of the teams of Xbox LIVE, and SuperDuck, the one that races in
// Reworked. Their skins and texts have the first name; what the player makes (paint, name, upgrades) is kept with the second.
inline std::string FileName(std::string_view boat) { return std::string(boat == "SuperDuck" ? "RubberDucky" : boat); }
inline std::string BoatOfSkin(std::string_view skin) { const auto boat = skin.substr(0, std::min(skin.size(), skin.rfind("Skin"))); return std::string(boat == "RubberDucky" ? "SuperDuck" : boat); }
}  // namespace ht::paint
