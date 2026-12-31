#include "ht_launch.h"
#include "ht_cpu.h"
#include "ht_update_swap.h"
#include <cstdio>
#if defined(_WIN32)
#include <shellapi.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int) {
  // --ht-update apply|back <launcher process> <update folder> <installation> <user_data>: started by the launcher as it
  // closes, from a copy of this program.
  int count=0;
  if(wchar_t** words=CommandLineToArgvW(GetCommandLineW(),&count);words && count==7 && std::wcscmp(words[1],L"--ht-update")==0)
    try{return ht::update::Apply(words[4],words[5],words[6],std::wcstoul(words[3],nullptr,10),std::wcscmp(words[2],L"back")==0);}
    catch(const std::exception&){return 3;}
  if(!ht::cpu::Supported()){
    MessageBoxW(nullptr,L"Este processador n\u00e3o tem as instru\u00e7\u00f5es que o jogo usa (SSSE3 e SSE4.1).\n\n"
                        L"This processor lacks the instructions the game uses (SSSE3 and SSE4.1).",L"Hydro Thunder",MB_OK|MB_ICONERROR);
    return 1;
  }
  wchar_t path[32768];auto size=GetModuleFileNameW(nullptr,path,32768);
  if(!size || size>=32768)return 1;
  try{
    auto root=std::filesystem::path(path).parent_path();
    // Before looking for the game: an update cut short may have left it half changed.
    if(root.filename()!=L"data" && std::filesystem::exists(root/"data/update/state.txt"))ht::update::Recover(root/"data/update",root);
    if(std::filesystem::exists(root/"data/hydrothunder.exe"))root/="data";
#if defined(HT_DIRECT_ENTRY)
    ht::LaunchGame(root,false);
#else
    ht::LaunchGame(root,true);
#endif
    return 0;}
  catch(const std::exception&){MessageBoxW(nullptr,L"Nao foi possivel abrir o configurador. Mantenha este arquivo junto do hydrothunder.exe.",L"Hydro Thunder",MB_OK|MB_ICONERROR);return 1;}
}
#else
#include <unistd.h>
// What the closing AppImage set for its own mount must not reach the next one.
static void CleanEnvironment(){
  const char* own=std::getenv("APPDIR");const std::string mount=own ? own : "";
  for(const char* name:{"LD_LIBRARY_PATH","PATH","XDG_DATA_DIRS"}){
    const char* value=std::getenv(name);if(!value || mount.empty())continue;
    std::string kept,text=value;
    for(size_t at=0;at<=text.size();){
      auto stop=text.find(':',at);if(stop==text.npos)stop=text.size();
      const auto part=text.substr(at,stop-at);at=stop+1;
      if(!part.empty() && !part.starts_with(mount))kept+=(kept.empty() ? "" : ":")+part;
    }
    if(kept.empty())unsetenv(name);else setenv(name,kept.c_str(),1);
  }
  for(const char* name:{"APPDIR","APPIMAGE","ARGV0","OWD"})unsetenv(name);
}
int main(int count,char** words){
  if(count==7 && std::string(words[1])=="--ht-update")
    try{
      CleanEnvironment();
      return ht::update::Apply(words[4],words[5],words[6],std::strtoul(words[3],nullptr,10),std::string(words[2])=="back");
    }catch(const std::exception&){return 3;}
  if(!ht::cpu::Supported()){std::fputs("This processor lacks the instructions the game uses (SSSE3 and SSE4.1).\n",stderr);return 1;}
  char path[8192];auto size=readlink("/proc/self/exe",path,sizeof(path));if(size<=0 || size==sizeof(path))return 1;
  try{ht::LaunchGame(std::filesystem::path(std::string(path,size)).parent_path(),true);return 0;}catch(...){return 1;}}
#endif
