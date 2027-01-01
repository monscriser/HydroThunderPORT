#pragma once
// LAN play in the game's menus: the code of a lobby, and the match at an address the player types.
#include "ht_lan_transport.h"

namespace ht::menu_screens {
// Typed on the screen of the names.
inline constexpr int kTypeAddress = players::kCount, kTypeCode = players::kCount + 1;
// Which of the two is being typed, or 0. The window's thread asks.
inline int LanTyping() { const int what = PlayerTyping(); return garage::Typing() && Player().on && what >= kTypeAddress ? what : 0; }

struct LanTalk {
  using Clock = std::chrono::steady_clock;
  Clock::time_point until{};  // an answer from the network is awaited till then
  bool ready = false;         // it was right: on with it when the screen before is in front again
  std::string address;
  uint32_t list = 0;          // the game's list of matches
  uint64_t match = 0;         // the one chosen there
  Clock::time_point join{}, press{};  // the list looks for its matches again first: till then it is taken, and tried from `press` on
};
inline LanTalk& Lan() { static LanTalk l; return l; }

inline std::string LanWords(const std::string& id) {
  if (id == "i") return Tr("Corra pela rede local ou por uma VPN, ou em tela dividida neste aparelho.", "Race over the local network or a VPN, or in split screen on this device.", "Corre por la red local o por una VPN, o a pantalla dividida en este dispositivo.");
  if (id == "quick") return Tr("Entre em uma partida sem código da rede local. Se não houver, uma é criada.", "Join a match without a code on the local network. If there is none, one is created.", "Entra en una partida sin código de la red local. Si no hay ninguna, se crea una.");
  if (id == "find") return Tr("Veja as partidas abertas na rede local.", "See the open matches on the local network.", "Mira las partidas abiertas en la red local.");
  if (id == "host") {
    const auto code = lan::LobbyCode();
    return code.empty() ? Tr("Crie uma partida para os jogadores da rede local.", "Create a match for the players on the local network.", "Crea una partida para los jugadores de la red local.")
                        : Tr("Crie uma partida. Só entra quem tem o código ", "Create a match. To join, players need the code ", "Crea una partida. Solo entra quien tiene el código ") + code + ".";
  }
  if (id == "address") return Tr("Entrar por endereço", "Join by address", "Entrar por dirección");
  if (id == "code") return Tr("Código da sala: ", "Lobby code: ", "Código de la sala: ") + (lan::LobbyCode().empty() ? Tr("nenhum", "none", "ninguno") : lan::LobbyCode());
  if (id == "address_i") return Tr("Digite o endereço de quem criou a partida. Para uma VPN como a Radmin, ou se a busca não a encontra.", "Type the address of the match's host. For a VPN such as Radmin, or if the search does not find it.", "Escribe la dirección de quien creó la partida. Para una VPN como Radmin, o si la búsqueda no la encuentra.");
  if (id.starts_with("code_i")) return Tr("Para as partidas que você cria: deixa de fora quem não foi convidado. Não é uma senha forte, pois nada é criptografado.", "For the matches you create: keeps out players who were not invited. It is no strong password, as nothing is encrypted.", "Para las partidas que creas: deja fuera a quien no fue invitado. No es una contraseña fuerte, pues nada va cifrado.");
  if (id == "name_i") return Tr("O nome que os outros veem: ", "The name the others see: ", "El nombre que ven los demás: ") + Menu().NameOf(0);
  if (id == "name") return Tr("Nome do jogador", "Player name", "Nombre del jugador");
  if (id == "net") return Tr("Rede local", "Local network", "Red local");  // in place of "XBOX LIVE"
  if (id == "sub") {
    const auto code = lan::MatchCode();
    return code.empty() ? Tr("Rede local", "Local network", "Red local") : Tr("Código da sala: ", "Lobby code: ", "Código de la sala: ") + code;
  }
  return id;
}
inline std::string LanTypingWords(const std::string& id) {
  const bool code = PlayerTyping() == kTypeCode;
  if (id == "Rwt_player") return code ? Tr("Código da sala", "Lobby code", "Código de la sala") : LanWords("address");
  return code ? Tr("Esta sala pede um código de 6 letras e números. Quem a criou sabe qual é.", "This lobby asks for a code of 6 letters and numbers. Its host knows it.", "Esta sala pide un código de 6 letras y números. Quien la creó lo sabe.")
              : Tr("O endereço de quem criou a partida, como 192.168.1.20. Em uma VPN, o que ela mostra.", "The address of the match's host, like 192.168.1.20. On a VPN, the one it shows.", "La dirección de quien creó la partida, como 192.168.1.20. En una VPN, la que esta muestra.");
}

inline void LanTyped(const PPCContext& ctx, uint8_t* base) {
  auto& l = Lan();
  const std::string text = garage::Now().text;
  if (PlayerTyping() == kTypeCode) {
    const auto code = lan::CleanLobbyCode(text);
    if (code.empty()) return Say(ctx, base, Tr("Um código tem 6 letras e números, sem 0, 1, I, L e O.", "A code has 6 letters and numbers, without 0, 1, I, L and O.", "Un código tiene 6 letras y números, sin 0, 1, I, L ni O."));
    lan::TryCode(l.match, code);
    l.until = LanTalk::Clock::now() + std::chrono::seconds(3);
  } else {
    uint32_t ip = 0;
    l.address = text;
    std::erase(l.address, ' ');
    if (!lan::CheckPeerAddress(l.address, &ip).empty()) return Say(ctx, base, Tr("Isto não é um endereço IPv4, como 192.168.1.20.", "This is not an IPv4 address, like 192.168.1.20.", "Esto no es una dirección IPv4, como 192.168.1.20."));
    lan::Look(ip);
    l.until = LanTalk::Clock::now() + std::chrono::seconds(4);
  }
  Say(ctx, base, Tr("Perguntando...", "Asking...", "Preguntando..."));
}
inline void LanType(const PPCContext& ctx, uint8_t* base, int what) {
  auto& l = Lan();
  l.ready = false;
  l.until = {};
  Player().player = what;
  Player().done = &LanTyped;
  garage::Now().text = what == kTypeAddress ? rex::cvar::GetFlagByName("ht_lan_last_address") : "";
  OnLetters() = {};
  OnLetters().plain = true;
  OnLetters().most = what == kTypeAddress ? 15 : int(lan::kCodeLength) + 1;  // some write it with a hyphen
  Emit(ctx, base, "RwGoRwPlayer");
}
inline void LanRun(const PPCContext& ctx, uint8_t* base, const std::string& command) {
  static unsigned turn = 0;
  if (command == "quick") lan::Enter(lan::Way::kQuick);
  else if (command == "find") lan::Enter(lan::Way::kFind);
  else if (command == "host") lan::Enter(lan::Way::kHost);
  else if (command == "out") lan::Leave();
  else if (command == "RwAddress") LanType(ctx, base, kTypeAddress);
  else if (command == "RwAddress_i") ShowInfo(ctx, base, "Rwt_lan_address_i");
  else if (command == "RwCode") { lan::SwitchLobbyCode(); LanRun(ctx, base, "RwCode_i"); }
  else if (command == "RwCode_i") ShowInfo(ctx, base, "Rwt_lan_code_i" + std::to_string(turn++ % 8));
  else if (command == "RwName") { TypeFor(0); Emit(ctx, base, "RwGoRwPlayer"); }
  else if (command == "RwName_i") ShowInfo(ctx, base, "Rwt_lan_name_i");
}

// ---- the list of matches -----------------------------------------------------------------------------------------
// The game's list (AkHostListEntity): +116 its rows (first, count), +704 it is in use, +708 the chosen row. A row has
// at +104 its place in what the search found.
inline uint32_t LanRow(uint8_t* base, uint32_t list, uint32_t row) { return row < REX_LOAD_U32(list + 120) ? REX_LOAD_U32(REX_LOAD_U32(list + 116) + row * 4) : 0; }
inline uint64_t LanMatchOf(uint8_t* base, uint32_t row) { return row ? lan::MatchAt(REX_LOAD_U32(row + 104)) : 0; }
// The answers of the network, and what comes after them.
inline void LanFrame(const PPCContext& ctx, uint8_t* base);
}  // namespace ht::menu_screens

// An event for the list: (list, event). ACCEPT joins the chosen match.
REX_EXTERN(rex_original_sub_82222288);
REX_HOOK_RAW(sub_82222288) {
  using namespace ht::menu_screens;
  const PPCContext local = ctx;
  const uint32_t list = local.r3.u32, event = local.r4.u32;
  if (ht::lan::Active() && REX_LOAD_U32(event) == 4 && REX_LOAD_U8(list + 704) && ht::paint::CText(base, event + 4) == "PadA") {
    auto& l = Lan();
    const uint32_t row = LanRow(base, list, REX_LOAD_U32(list + 708));
    l.match = LanMatchOf(base, row);
    if (l.match && ht::lan::NeedsCode(l.match)) return LanType(local, base, kTypeCode);
  }
  rex_original_sub_82222288(ctx, base);
}
// The list (112 bytes before) gets the rows of what a search found.
REX_EXTERN(rex_original_sub_82221F80);
REX_HOOK_RAW(sub_82221F80) {
  auto& l = ht::menu_screens::Lan();
  l.list = ctx.r3.u32 - 112;
  l.press = ht::menu_screens::LanTalk::Clock::now() + std::chrono::milliseconds(500);  // the box about the search closes first
  rex_original_sub_82221F80(ctx, base);
}
// The list goes away with its screen.
REX_EXTERN(rex_original_sub_82221E40);
REX_HOOK_RAW(sub_82221E40) {
  if (auto& l = ht::menu_screens::Lan(); l.list == ctx.r3.u32) l.list = 0;
  rex_original_sub_82221E40(ctx, base);
}

namespace ht::menu_screens {
inline void LanFrame(const PPCContext& ctx, uint8_t* base) {
  auto& l = Lan();
  const auto now = LanTalk::Clock::now();
  if (l.until != LanTalk::Clock::time_point{}) {
    if (!Player().on || Player().leaving) { l.until = {}; return; }
    const bool over = now >= l.until;
    std::string no;
    if (PlayerTyping() == kTypeCode) {
      const auto answer = lan::TriedCode();
      if (answer == lan::Answer::kWelcome) l.ready = true;
      else if (over || (answer && *answer > lan::Answer::kNeedsCode)) no = lan::WhyNot(answer);
    } else {
      const auto seen = lan::Looked();
      if (seen == lan::Seen::kMatch) { l.ready = true; Menu().Remember("ht_lan_last_address", l.address); }
      else if (seen == lan::Seen::kOtherVersion) no = Tr("A partida de lá é de outra versão do jogo.", "The match there is of another version of the game.", "La partida de allí es de otra versión del juego.");
      else if (over) no = Tr("Nenhuma partida responde lá. Ela está aberta? O firewall de lá libera o jogo?", "No match answers there. Is it open? Does the firewall there let the game through?", "Ninguna partida responde allí. ¿Está abierta? ¿El cortafuegos de allí deja pasar el juego?");
    }
    if (!no.empty()) { l.until = {}; Say(ctx, base, no); }
    if (l.ready) { l.until = {}; PlayerLeave(ctx, base); }
    return;
  }
  if (l.ready && !Player().on) {
    l.ready = false;
    if (PlayerTyping() == kTypeAddress) return Emit(ctx, base, "RwGoStagingCustomMatch");
    l.join = now + std::chrono::seconds(8);
  }
  if (now < l.join && !lan::MatchCode().empty()) l.join = {};  // in
  if (now < l.join && now >= l.press && l.list && REX_LOAD_U8(l.list + 704))
    for (uint32_t i = 0; const uint32_t row = LanRow(base, l.list, i); ++i) {
      if (LanMatchOf(base, row) != l.match) continue;
      l.press = now + std::chrono::milliseconds(1500);
      REX_STORE_U32(l.list + 708, i);
      const uint32_t at = sub_822F8BC0_call(ctx, base, 144);
      PPCContext call = ctx;
      call.r3.u64 = l.list;
      call.r4.u64 = Text4(ctx, base, at, "PadA");
      rex_original_sub_82222288(call, base);
      sub_822C43A8_call(ctx, base, at);
      return;
    }
}
}  // namespace ht::menu_screens
