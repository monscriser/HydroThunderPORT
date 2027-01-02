#pragma once
// The statistics of a boat in words, for the garage and for the launcher. Language: 0 Portuguese, 1 English, 2 Spanish.
#include <cstdio>

#include "ht_say.h"
#include "ht_history.h"
#include "ht_wallet.h"

namespace ht::history {
inline constexpr int kLines = 9;
inline const char* Name(int i, int language) {
  static constexpr const char* kNames[kLines][3] = {
      {"Corridas disputadas", "Races started", "Carreras disputadas"}, {"Vitórias", "Wins", "Victorias"}, {"Pódios", "Podiums", "Podios"},
      {"Aproveitamento", "Win rate", "Efectividad"}, {"Abandonos e reinícios", "Abandoned and restarted", "Abandonos y reinicios"}, {"Distância", "Distance", "Distancia"},
      {"Velocidade máxima", "Top speed", "Velocidad máxima"}, {"Tempo de uso", "Time in use", "Tiempo de uso"}, {"Créditos: barco e melhorias", "Credits: boat and upgrades", "Créditos: lancha y mejoras"}};
  return Say(kNames[i], language);
}
inline std::string Value(const Boat& b, wallet::Wallet& money, const std::string& boat, int i, int language) {
  const auto one = [&](double v) { char t[32]; std::snprintf(t, sizeof t, "%.1f", v); std::string s = t; if (language != 1) std::replace(s.begin(), s.end(), '.', ','); return s; };
  switch (i) {
    case 0: return std::to_string(b.races);
    case 1: return std::to_string(b.wins);
    case 2: return std::to_string(b.podiums);
    case 3: return b.races ? one(100.0 * b.wins / b.races) + "%" : "-";
    case 4: return std::to_string(b.abandoned) + " / " + std::to_string(b.restarts);
    case 5: return one(b.metres / 1000) + " km";
    case 6: return std::to_string(int(std::lround(b.top * 3.6))) + " km/h (" + std::to_string(int(std::lround(b.top * 2.23694))) + " MPH)";
    case 7: return std::to_string(int(b.seconds) / 3600) + " h " + std::to_string(int(b.seconds) / 60 % 60) + " min";
    default: return std::to_string(money.Invested("Body:" + boat)) + " / " + std::to_string(money.Invested("Up:" + boat + ":"));
  }
}
inline std::string Day(int64_t when, int language) {
  const std::time_t t = std::time_t(when);
  std::tm at{};
#if defined(_WIN32)
  localtime_s(&at, &t);
#else
  localtime_r(&t, &at);
#endif
  char text[16];
  std::strftime(text, sizeof text, language == 1 ? "%m/%d/%Y" : "%d/%m/%Y", &at);
  return text;
}
inline std::string SinceWords(int64_t since, int language) {
  static constexpr const char *kSince[3] = {"Contagem desde ", "Counting since ", "Contando desde "},
                              *kNot[3] = {"A contagem começa na próxima corrida.", "Counting starts with the next race.", "La cuenta empieza en la próxima carrera."};
  return since ? Say(kSince, language) + Day(since, language) + "." : std::string(Say(kNot, language));
}
}  // namespace ht::history
