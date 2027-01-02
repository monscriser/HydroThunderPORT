#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <stdexcept>
#include <fstream>
#include <cstdlib>
#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace ht {
// Opens this same program again with the same arguments, straight into the game: the last thing before leaving.
// On Linux it takes the place of this process, so the AppImage stays mounted and Steam still sees the same game.
inline void Relaunch() {
  constexpr const char* kDirect="--ht_direct_launch=true";
#if defined(_WIN32)
  wchar_t exe[32768];const auto size=GetModuleFileNameW(nullptr,exe,32768);
  if(!size||size>=32768)return;
  std::wstring command=GetCommandLineW();
  if(command.find(L"--ht_direct_launch=true")==std::wstring::npos)command+=L" --ht_direct_launch=true";
  SetEnvironmentVariableW(L"HT_RESTART_PID",std::to_wstring(GetCurrentProcessId()).c_str());
  STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION process{};
  if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&start,&process))return;
  AllowSetForegroundWindow(process.dwProcessId);
  CloseHandle(process.hThread);CloseHandle(process.hProcess);
#else
  std::vector<std::string> words;
  {std::ifstream in("/proc/self/cmdline",std::ios::binary);for(std::string word;std::getline(in,word,'\0');)words.push_back(word);}
  std::error_code error;const auto exe=std::filesystem::read_symlink("/proc/self/exe",error).string();
  if(error||words.empty())return;
  bool direct=false;for(const auto& word:words)direct|=word==kDirect;
  if(!direct)words.push_back(kDirect);
  std::vector<char*> args;for(auto& word:words)args.push_back(word.data());
  args.push_back(nullptr);
  // Nothing open crosses over, except pipes: one of them keeps the AppImage mounted.
  const int last=int(sysconf(_SC_OPEN_MAX));
  for(int file=3;file<last&&file<65536;++file){
    struct stat info;
    if(fstat(file,&info)==0&&!S_ISFIFO(info.st_mode))fcntl(file,F_SETFD,FD_CLOEXEC);
  }
  sigset_t none;sigemptyset(&none);sigprocmask(SIG_SETMASK,&none,nullptr);
  execv(exe.c_str(),args.data());
#endif
}
// After Relaunch on Windows: the old game still holds the saves, and the cache until it is gone.
inline void WaitForPreviousGame() {
#if defined(_WIN32)
  wchar_t text[16];const auto size=GetEnvironmentVariableW(L"HT_RESTART_PID",text,16);
  if(!size||size>=16)return;
  SetEnvironmentVariableW(L"HT_RESTART_PID",nullptr);
  if(const HANDLE old=OpenProcess(SYNCHRONIZE,FALSE,DWORD(_wtoi(text)))){WaitForSingleObject(old,10000);CloseHandle(old);}
#endif
}
// `opened` (Windows): the handle of the new process, for the caller to close.
inline void LaunchGame(const std::filesystem::path& root, bool launcher=false, [[maybe_unused]] void** opened=nullptr) {
#if defined(_WIN32)
  const auto exe=root/L"hydrothunder.exe";
  std::wstring command=L"\""+exe.wstring()+L"\" "+(launcher ? L"--ht_import_on_start=true" : L"--ht_direct_launch=true");
  STARTUPINFOW start{};start.cb=sizeof(start);start.dwFlags=STARTF_USESHOWWINDOW;
  start.wShowWindow=SW_SHOWNORMAL;PROCESS_INFORMATION process{};
  if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,root.c_str(),&start,&process))
    throw std::runtime_error("Windows "+std::to_string(GetLastError()));
  if(std::getenv("HT_LAUNCH_TRACE")){
    std::ofstream log(root/"launcher-test.log",std::ios::app);log<<"child="<<process.dwProcessId<<" launcher="<<launcher<<"\n";
    WaitForSingleObject(process.hProcess,5000);DWORD code;GetExitCodeProcess(process.hProcess,&code);log<<"exit="<<code<<"\n";
  }
  CloseHandle(process.hThread);if(opened)*opened=process.hProcess;else CloseHandle(process.hProcess);
#else
  auto exe=root/"hydrothunder";
  if(const char* image=std::getenv("APPIMAGE");image && std::filesystem::is_regular_file(image))
    exe=std::filesystem::u8path(image);
  std::string name=exe.string(),option=launcher ? "--ht_import_on_start=true" : "--ht_direct_launch=true";
  char* args[]={name.data(),option.data(),nullptr};pid_t pid;
  posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);
  const auto directory=root.string();posix_spawn_file_actions_addchdir_np(&actions,directory.c_str());
  const auto error=posix_spawn(&pid,exe.c_str(),&actions,nullptr,args,environ);
  posix_spawn_file_actions_destroy(&actions);
  if(error)throw std::runtime_error("Nao foi possivel abrir o jogo.");
#endif
}
}
