#pragma once
// One text in the language of who reads. The port is written in three: 0 Portuguese, 1 English, 2 Spanish. Every other language
// of the game is the English with a line of translations/port-<locale>.txt (ht_ui_text.h), which comes in by g_added.
#include <atomic>

namespace ht {
inline std::atomic<const char* (*)(const char*)> g_added{nullptr};
inline const char* Said(const char* en) { const auto added = g_added.load(std::memory_order_relaxed); return added ? added(en) : en; }
inline const char* Say(const char* pt, const char* en, const char* es, int lang) { return lang == 2 ? es : lang != 1 ? pt : Said(en); }
inline const char* Say(const char* const (&text)[3], int lang) { return Say(text[0], text[1], text[2], lang); }
}  // namespace ht
