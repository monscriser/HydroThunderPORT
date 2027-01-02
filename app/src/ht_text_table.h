#pragma once
// Tables of texts beside the executable (translations/), and the languages the game itself never had.
#include <fstream>
#include <map>
#include <string>

#include <rex/filesystem.h>

namespace ht {
// pt-BR tables shipped beside the executable (translations/pt-br-*.txt): one
// "key<TAB>value" per line, value is raw resx XML with \\ \n \t escapes. The
// Portuguese menus of the original game are pt-PT; these replace them at launch
// in a generated copy, never in the game files.
inline std::map<std::string,std::string> LoadPtBrTable(const std::string& name){
  std::map<std::string,std::string> table;
  std::ifstream in(rex::filesystem::GetExecutableFolder()/"translations"/name,std::ios::binary);
  std::string line;
  while(std::getline(in,line)){
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    if(line.empty()||line[0]=='#')continue;
    const auto tab=line.find('\t');if(tab==std::string::npos)continue;
    std::string value;value.reserve(line.size()-tab);
    for(size_t i=tab+1;i<line.size();++i){
      if(line[i]=='\\'&&i+1<line.size()){
        const char c=line[++i];value+=c=='n'?'\n':c=='t'?'\t':c;
      }else value+=line[i];
    }
    table[line.substr(0,tab)]=std::move(value);
  }
  return table;
}
// The number of the console for the languages added here (user_language), or "" for the nine of the game.
inline const char* AddedLocale(int id) { return id == 10 || id == 17 ? "zh-chs" : id == 11 ? "pl-pl" : id == 12 ? "ru-ru" : id == 14 ? "tr-tr" : ""; }
// The languages whose menus of the port are in translations/port-<locale>.txt: all but English, Portuguese and Spanish.
// `code` is the one of ht_ui_language.
struct PortLanguage { int id; const char *locale, *code; };
inline constexpr PortLanguage kPortLanguages[] = {{2, "ja-jp", "ja"}, {3, "de-de", "de"}, {4, "fr-fr", "fr"}, {6, "it-it", "it"}, {7, "ko-kr", "ko"}, {8, "zh-cht", "zh-hant"},
                                                  {17, "zh-chs", "zh-hans"}, {12, "ru-ru", "ru"}, {11, "pl-pl", "pl"}, {14, "tr-tr", "tr"}};
inline const char* PortLocale(int id) {
  for (const auto& l : kPortLanguages) if (l.id == (id == 10 ? 17 : id)) return l.locale;
  return "";
}
inline const char* UiCode(int id) {
  for (const auto& l : kPortLanguages) if (l.id == id) return l.code;
  return id == 9 ? "pt" : id == 5 ? "es" : "en";
}
// The language of the launcher and of what is drawn over the game, as the number of the console. Without a choice it is the one
// of the game. Before the 2.2.0 the launcher had only three and wrote "en" for the others: there it is the one of the game too,
// and who wants English beside a game in another language has "en-us".
inline int UiLanguageOf(const std::string& code, int game) {
  if (code == "pt") return 9;
  if (code == "es") return 5;
  if (code == "en-us") return 1;
  for (const auto& l : kPortLanguages) if (code == l.code) return l.id;
  return code == "en" && !*PortLocale(game) ? 1 : game == 0 ? 1 : game == 10 ? 17 : game;
}
}  // namespace ht
