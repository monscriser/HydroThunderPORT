#pragma once
// The game's achievements (A7): one list for the launcher and the game. Names, texts and pictures are read from the
// player's own default.xex, in the language of the interface; the dates come from the ledger the game keeps.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <rex/ui/image_decode.h>
#include <rex/ui/imgui_drawer.h>

#include "ht_prizes.h"
#include "ht_say.h"
#include "ht_theme.h"

namespace ht::trophies {
namespace fs = std::filesystem;

struct Item {
  uint32_t id = 0;
  std::string title, locked_text, unlocked_text;
  unsigned score = 0;
  bool secret = false;      // hidden until unlocked, as on the console
  bool unlocked = false;
  uint64_t when = 0;        // FILETIME
  std::vector<uint8_t> picture;  // PNG
};

// The title database is stored plain inside the prepared default.xex. Every offset is checked against the file.
class Database {
 public:
  explicit Database(std::string bytes) : b_(std::move(bytes)) {
    for (size_t at = b_.find("XDBF"); at != std::string::npos; at = b_.find("XDBF", at + 4)) {
      const uint64_t table = U(at + 8, 4), used = U(at + 12, 4), free = U(at + 16, 4);
      if (U(at + 4, 4) != 0x10000 || used > table || table > 4096 || free > 4096) continue;
      for (uint64_t i = 0; i < used; ++i) {
        const size_t e = at + 24 + i * 18;
        const uint64_t start = at + 24 + table * 18 + free * 8 + U(e + 10, 4), size = U(e + 14, 4);
        if (start + size <= b_.size()) blocks_[{U(e, 2), U(e + 2, 8)}] = {size_t(start), size_t(size)};
      }
      return;
    }
  }
  std::string_view Block(uint64_t section, uint64_t id) const {
    const auto found = blocks_.find({section, id});
    return found == blocks_.end() ? std::string_view{} : std::string_view(b_).substr(found->second.first, found->second.second);
  }
  static uint64_t Number(std::string_view s, size_t at, int size) {
    uint64_t value = 0;
    if (at + size > s.size()) return 0;
    for (int i = 0; i < size; ++i) value = value << 8 | uint8_t(s[at + i]);
    return value;
  }
  std::string Text(int language, uint64_t id) const {
    const auto table = Block(3, uint64_t(language));
    size_t at = 14;
    for (uint64_t i = 0, count = Number(table, 12, 2); i < count && at + 4 <= table.size(); ++i) {
      const size_t size = size_t(Number(table, at + 2, 2));
      if (Number(table, at, 2) == id) return std::string(table.substr(at + 4, size));
      at += 4 + size;
    }
    return {};
  }

 private:
  uint64_t U(size_t at, int size) const { return Number(b_, at, size); }
  std::string b_;
  std::map<std::pair<uint64_t, uint64_t>, std::pair<size_t, size_t>> blocks_;
};

inline std::string ReadAll(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

// "[unlocked.N]" followed by "filetime = T", as the SDK writes it.
inline std::map<uint32_t, uint64_t> Ledger(const fs::path& file) {
  std::map<uint32_t, uint64_t> dates;
  std::ifstream in(file);
  uint32_t id = 0;
  for (std::string line; std::getline(in, line);) {
    unsigned long long number = 0;
    if (std::sscanf(line.c_str(), "[unlocked.%llu]", &number) == 1) dates[id = uint32_t(number)] = 0;
    else if (id && std::sscanf(line.c_str(), "filetime = %llu", &number) == 1) dates[id] = number;
  }
  return dates;
}

// The prizes of all that is done and was not paid yet.
inline prizes::Prize PayAll(const fs::path& user_data) {
  std::vector<uint32_t> ids;
  for (const auto& [id, date] : Ledger(user_data / "achievements" / "5841096A.toml")) ids.push_back(id);
  return prizes::Pay(ids);
}

// The SDK replaces the ledger by removing the old one and renaming the new one. If the power went out between the two
// steps, the complete new file is still there under its temporary name.
inline bool RepairLedger(const fs::path& user_data) {
  const auto file = user_data / "achievements" / "5841096A.toml";
  auto temporary = file;
  temporary += ".tmp";
  std::error_code ec;
  if (fs::exists(file, ec) || !fs::is_regular_file(temporary, ec) || Ledger(temporary).empty()) return false;
  fs::rename(temporary, file, ec);
  return !ec;
}

// language: 0 Portuguese, 1 English, 2 Spanish, like the rest of the interface; `own`: the number of the console for the names of
// the achievements, which the game has in nine languages.
inline std::vector<Item> Load(const fs::path& xex, const fs::path& user_data, int language, int own = 0) {
  const Database data(ReadAll(xex));
  const auto dates = Ledger(user_data / "achievements" / "5841096A.toml");
  const int codes[] = {9, 1, 5};
  const auto text = [&](uint64_t id) {
    auto words = data.Text(own ? own : codes[std::clamp(language, 0, 2)], id);
    return words.empty() ? std::string(own ? Said(data.Text(1, id).c_str()) : data.Text(1, id)) : words;  // not one of the console: translations/port-*.txt
  };
  const auto table = data.Block(1, 0x58414348);  // XACH
  std::vector<Item> items;
  for (uint64_t i = 0, count = Database::Number(table, 12, 2); i < count && 14 + (i + 1) * 36 <= table.size(); ++i) {
    const auto field = [&](size_t at, int size) { return Database::Number(table, 14 + i * 36 + at, size); };
    Item item;
    item.id = uint32_t(field(0, 2));
    item.title = text(field(2, 2));
    item.unlocked_text = text(field(4, 2));
    item.locked_text = text(field(6, 2));
    if (item.id == 17) {  // Taste My Wake: online in the file, split screen here (ht_offline_wins.h)
      static constexpr const char* kWins[] = {"Vença 10 corridas em tela dividida.", "Win 10 races in split screen.", "Gana 10 carreras a pantalla dividida."};
      item.unlocked_text = item.locked_text = Say(kWins, std::clamp(language, 0, 2));
    }
    item.score = unsigned(field(12, 2));
    item.secret = !(field(16, 4) & 8);
    const auto picture = data.Block(2, field(8, 4));
    item.picture.assign(picture.begin(), picture.end());
    if (const auto found = dates.find(item.id); found != dates.end()) {
      item.unlocked = true;
      item.when = found->second;
    }
    items.push_back(std::move(item));
  }
  return items;
}

inline std::string Date(uint64_t filetime, int language) {
  if (filetime < 116444736000000000ull) return {};
  const auto seconds = std::time_t((filetime - 116444736000000000ull) / 10000000ull);
  const std::tm* local = std::localtime(&seconds);
  char text[40];
  return local && std::strftime(text, sizeof text, language == 1 ? "%Y-%m-%d %H:%M" : "%d/%m/%Y %H:%M", local) ? text : "";
}

class View {
 public:
  bool empty() const { return items_.empty(); }
  void Set(std::vector<Item> items) {
    items_ = std::move(items);
    pictures_.clear();
  }
  // scale: pixels per unit of the caller's layout.
  // How many there are, and which ones the list shows.
  void DrawTotal(int language, float scale, float size = theme::kSizeHero) {
    const auto tr = [&](const char* pt, const char* en, const char* es) { return Say(pt, en, es, language); };
    int count = 0;
    unsigned earned = 0, total = 0;
    for (const auto& item : items_) {
      total += item.score;
      if (item.unlocked) { ++count; earned += item.score; }
    }
    theme::PushSize(size);
    ImGui::Text("%d / %d", count, int(items_.size()));
    ImGui::PopFont();
    ImGui::Text("%u / %u G", earned, total);
    ImGui::ProgressBar(items_.empty() ? 0.f : float(count) / float(items_.size()), ImVec2(-1, 0));
    const char* filters[] = {tr("Todas", "All", "Todos"), tr("Desbloqueadas", "Unlocked", "Desbloqueados"),
                             tr("Bloqueadas", "Locked", "Bloqueados")};
    ImGui::SetNextItemWidth(220 * scale);
    ImGui::Combo(tr("Filtro", "Filter", "Filtro"), &filter_, filters, 3);
  }
  void DrawList(rex::ui::ImGuiDrawer* drawer, int language, float scale, bool prizes = false) {
    const auto tr = [&](const char* pt, const char* en, const char* es) { return Say(pt, en, es, language); };
    if (pictures_.empty())
      for (const auto& item : items_) {
        int width = 0, height = 0;
        const auto pixels = rex::ui::DecodeImageRGBA(item.picture.data(), item.picture.size(), width, height);
        pictures_.push_back(pixels.empty() ? nullptr : drawer->CreateTextureRGBA(width, height, pixels.data()));
      }
    int shown = 0;
    const float side = 56 * scale;
    for (size_t i = 0; i < items_.size(); ++i) {
      const auto& item = items_[i];
      if ((filter_ == 1 && !item.unlocked) || (filter_ == 2 && item.unlocked)) continue;
      ++shown;
      const bool hidden = item.secret && !item.unlocked;
      ImGui::PushID(int(item.id));
      ImGui::Separator();
      const ImVec2 at = ImGui::GetCursorScreenPos();
      const ImVec2 end(at.x + side, at.y + side);
      if (pictures_[i] && !hidden)
        ImGui::GetWindowDrawList()->AddImageRounded(reinterpret_cast<ImTextureID>(pictures_[i].get()), at, end, ImVec2(0, 0),
                                                    ImVec2(1, 1), item.unlocked ? IM_COL32_WHITE : IM_COL32(150, 165, 180, 140), 6 * scale);
      else
        ImGui::GetWindowDrawList()->AddRect(at, end, ImGui::GetColorU32(theme::kCardBorder), 6 * scale);
      // Also a stop for the keyboard and the controller, so the list scrolls without a mouse.
      ImGui::InvisibleButton("##stop", ImVec2(side, side), ImGuiButtonFlags_EnableNav);
      ImGui::SameLine(0, 12 * scale);
      ImGui::BeginGroup();
      ImGui::PushStyleColor(ImGuiCol_Text, item.unlocked ? theme::kText : theme::kTextMuted);
      ImGui::TextUnformatted(hidden ? tr("Conquista secreta", "Secret achievement", "Logro secreto") : item.title.c_str());
      ImGui::SameLine();
      ImGui::TextColored(item.unlocked ? theme::kReady : theme::kTextDisabled, "%u G", item.score);
      if (const auto prize = prizes::Of(item.id); prizes && (prize.credits || prize.points))
        ImGui::TextColored(item.unlocked ? theme::kReady : theme::kText, "%s", prizes::Words(prize.credits, prize.points, language).c_str());
      const auto& about = item.unlocked ? item.unlocked_text : item.locked_text;
      if (!hidden && !about.empty()) ImGui::TextWrapped("%s", about.c_str());
      ImGui::PopStyleColor();
      if (const auto date = Date(item.when, language); item.unlocked && !date.empty())
        ImGui::TextColored(theme::kReady, "%s %s", tr("Desbloqueada em", "Unlocked on", "Desbloqueado el"), date.c_str());
      ImGui::EndGroup();
      ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("%s", tr("Nenhum resultado", "No results", "Sin resultados"));
  }

 private:
  std::vector<Item> items_;
  std::vector<std::unique_ptr<rex::ui::ImmediateTexture>> pictures_;
  int filter_ = 0;
};
}  // namespace ht::trophies
