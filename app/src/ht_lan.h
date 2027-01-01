#pragma once
// LAN play in Original: the game's own Multiplayer screens, on the local network (ht_lan_xam.cpp).
#include <cstdint>
#include <optional>
#include <string>

namespace ht::lan {
enum class Answer : uint8_t;
// ht_lan_play is on and this is Original. Read once: the menus of the game are changed at the start.
bool Available();
// The row of the Multiplayer screen the player took.
enum class Way { kQuick, kFind, kHost, kAddress };
// The player chose a match in the Multiplayer screen: from here on the game sees a console signed in to Xbox LIVE. Until then every
// call goes to the runtime as if this file were not there. No port is opened before the game hosts or searches.
void Enter(Way way);
// Back in the main menu, or on to the split screen: signed out, and nothing listens on the network any more.
void Leave();
// Between the two. What would make the two sides of a match differ stays out of the game meanwhile.
bool Active();

// The code of the lobbies this player creates; empty: none. It is made by the game and forgotten when the game closes.
std::string LobbyCode();
void SwitchLobbyCode();
// The one of the match the player is in; empty: none.
std::string MatchCode();

// Join by address: asks the game there for its match, until the player looks elsewhere.
void Look(uint32_t ip);
enum class Seen { kNothing, kMatch, kOtherVersion };
Seen Looked();

// The session id of a match by its place in what the last search found; 0: none.
uint64_t MatchAt(uint32_t index);
// Whether the code of this match has to be typed first.
bool NeedsCode(uint64_t match);
// Asks its host with this code. The answer comes later; once it is a welcome, the match can be joined.
void TryCode(uint64_t match, const std::string& code);
std::optional<Answer> TriedCode();
// Why a match does not let us in, for the player; nothing: it did not answer.
std::string WhyNot(std::optional<Answer> answer);
}  // namespace ht::lan
