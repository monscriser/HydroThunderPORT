#include "ht_launch.h"
#include "ht_cpu.h"
#include "ht_update_swap.h"
#include <cstdio>
#include <cstring>
#if defined(_WIN32)
#include <shellapi.h>
#include "ht_library_paths.h"
// A line for each time the game is opened, always on: a game that closes before it can write its own log leaves a trace.
static void Note(const std::string& text){
  try{
    const auto file=ht::SettingsDirectory()/"start-log.txt";std::error_code ec;
    std::filesystem::create_directories(file.parent_path(),ec);
    const bool fresh=std::filesystem::file_size(file,ec)>32768||ec;
    SYSTEMTIME t;GetLocalTime(&t);char when[32];
    std::snprintf(when,sizeof when,"%04d-%02d-%02d %02d:%02d:%02d ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    std::ofstream(file,fresh?std::ios::trunc:std::ios::app)<<when<<text<<"\n";
  }catch(const std::exception&){}
}
static void Say(const std::wstring& detail){
  MessageBoxW(nullptr,(L"O jogo n\u00e3o conseguiu abrir ("+detail+L"). Veja se o antiv\u00edrus bloqueou ou est\u00e1 analisando os arquivos e se a pasta foi extra\u00edda inteira do ZIP.\n\n"
    L"The game could not open ("+detail+L"). Check whether the antivirus blocked or is scanning the files, and that the whole folder was extracted from the ZIP.\n\n"
    L"%APPDATA%\\HydroThunderRecompiled\\start-log.txt").c_str(),L"HydroThunderPORT",MB_OK|MB_ICONERROR);
}
// Opens it and stays until its window answers, or 20 seconds. Meanwhile another click opens nothing: when something holds
// the start, as an antivirus does, each click left two more processes waiting (issue 21).
static int OpenAndWatch(const std::filesystem::path& root,bool launcher){
  const HANDLE one=CreateMutexW(nullptr,TRUE,L"Local\\HydroThunderPORT-start");
  if(one&&GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(one);Note("already opening: this click opens nothing");return 0;}
  void* process=nullptr;
  Note(launcher?"opening the launcher":"opening the game");
  try{ht::LaunchGame(root,launcher,&process);}
  catch(const std::exception& error){const std::string text=error.what();Note("not opened: "+text);Say(std::wstring(text.begin(),text.end()));return 1;}
  DWORD code=0;bool gone=false,ready=false;
  for(int i=0;i<100&&!gone&&!ready;++i){
    gone=WaitForSingleObject(process,200)==WAIT_OBJECT_0;
    ready=!gone&&WaitForInputIdle(process,0)==0;
  }
  if(gone)GetExitCodeProcess(process,&code);
  CloseHandle(process);
  if(one){ReleaseMutex(one);CloseHandle(one);}
  if(!gone){Note(ready?"opened":"still starting after 20 seconds");return 0;}
  char text[32];std::snprintf(text,sizeof text,"0x%08lX",static_cast<unsigned long>(code));
  Note(std::string("closed before its window opened, code ")+text);
  if(code)Say(std::wstring(text,text+std::strlen(text)));
  return code?1:0;
}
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
    return OpenAndWatch(root,false);}
#else
    return OpenAndWatch(root,true);}
#endif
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
