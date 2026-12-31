#pragma once
namespace ht::video {
// The swap limit and guest time source are independent. Removing the swap
// limit must never switch the virtual console clock to the old 1000 Hz mode.
constexpr int Rates[]={60,30,40,90,120,0};
constexpr int RateCount=int(sizeof(Rates)/sizeof(Rates[0]));
// RateCount itself stands for a value of the player's own, typed in the configuration.
constexpr int SwapLimit(int selection,int own=60){return selection==RateCount?own:selection>=0&&selection<RateCount?Rates[selection]:60;}
constexpr int ClockRate(int selection,int own=60){return SwapLimit(selection,own)>0?SwapLimit(selection,own):60;}
// The rate the game runs at: the console clock, or 0 without a limit. Both menus read it here.
constexpr int Current(int limit,int clock){return limit<=0?0:clock>0?clock:60;}
constexpr int Selection(int limit){
  if(limit<=0)return RateCount-1;
  for(int i=0;i<RateCount;++i)if(Rates[i]==limit)return i;
  return RateCount;
}
// `tr(pt,en,es)` picks the language.
template<class T> const char* RateLabel(int i,const T& tr){
  switch(i){
    case 0: return tr("60 FPS (original)","60 FPS (original)","60 FPS (original)");
    case 1: return tr("30 FPS (economia máxima de GPU)","30 FPS (maximum GPU savings)","30 FPS (máximo ahorro de GPU)");
    case 2: return tr("40 FPS (Steam Deck / tela 40 Hz)","40 FPS (Steam Deck / 40 Hz screen)","40 FPS (Steam Deck / pantalla 40 Hz)");
    case 3: return "90 FPS";
    case 4: return "120 FPS";
    case 5: return tr("Sem limite (experimental)","Unlimited (experimental)","Sin límite (experimental)");
    default: return tr("Outro valor","Other value","Otro valor");
  }
}
}
