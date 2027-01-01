#pragma once
// The names of the players, typed inside the game: Reworked, Game and cheats, with the letters of the garage. What is typed for
// a LAN match comes here too (ht_lan_menu.h), as the players from players::kCount on.
#include "ht_player_names.h"

namespace ht::menu_screens {
struct Naming { void (*done)(const PPCContext&, uint8_t*) = nullptr; std::atomic<int> player = 0; int quiet = 0; uint32_t front = 0; std::atomic<bool> on = false; bool leaving = false; std::chrono::steady_clock::time_point frame{}; };
inline Naming& Player() { static Naming n; return n; }
inline int PlayerTyping() { return Player().player; }
inline void PlayerLetters() { OnLetters() = {}; OnLetters().plain = true; OnLetters().most = int(players::kMaxLength); }
inline void TypeFor(int player) {
  Player().player = player;
  Player().done = nullptr;
  const auto name = Menu().NameOf(player);
  garage::Now().text = name == players::DefaultName(player) ? "" : name;  // nothing to erase before the first name
  PlayerLetters();
}
inline Tree PlayerScreen() {
  auto t = Blank("RwPlayer", "Rwt_player", PlayerTyping() < players::kCount ? "Rwn_Game" : "MultiPlayer_000", {{"Common_Accept", "ButtonAccept"}, {"Common_Back", "ButtonCancel"}, {"Rwg_Zerase", "Button_X"}, {"Rwg_Zspace", "Button_Y"}}, false);
  Command(t, "In", "n:in");
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  On(t, "PadB", "n:back");
  t.Add("Events", "Pop", "AkUIEventEntity", {{"Event", T("RwPop")}});
  t.Connect("Events/Pop", "Trigger", "Actions/PopScreen", "Trigger");
  t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwt_player_i")}});
  t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
  if (PlayerTyping() < players::kCount) PlayerLetters();
  LetterGridOn(t);
  return t;
}
inline void PlayerLeave(const PPCContext& ctx, uint8_t* base) {
  auto& n = Player();
  n.leaving = true;
  garage::TypingFlag() = false;
  Front() = n.front;
  Emit(ctx, base, "RwPop");
}
inline void PlayerDone(const PPCContext& ctx, uint8_t* base) {
  Menu().Name(Player().player, garage::Now().text);
  PlayerLeave(ctx, base);
}
inline void PlayerRun(const PPCContext& ctx, uint8_t* base, const std::string& c) {
  auto& n = Player();
  if (c == "in") {
    n.front = Front(); n.on = true; n.leaving = false; n.quiet = 0; n.frame = {};
    { std::lock_guard guard(garage::KeyLock()); garage::Keys().clear(); }
    garage::Seeing().held = 0xFFFF; garage::Seeing().repeat = 0;
    garage::TypingFlag() = true;
  } else if (c == "back" && n.on && !n.leaving && !Erasing()) PlayerLeave(ctx, base);
}
inline void PlayerFrame(const PPCContext& ctx, uint8_t* base) {
  auto& n = Player();
  if (!n.on) return;
  if (Front() != n.front) { n.on = false; garage::TypingFlag() = false; return; }  // the list is in front again
  const auto now = std::chrono::steady_clock::now();
  const float dt = std::clamp(std::chrono::duration<float>(now - std::exchange(n.frame, now)).count(), 0.0f, 0.1f);
  if (++n.quiet > 3 && !n.leaving) LettersFrame(ctx, base, pad::Read(), dt, n.done ? n.done : &PlayerDone);
}
}  // namespace ht::menu_screens
