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
}  // namespace ht
