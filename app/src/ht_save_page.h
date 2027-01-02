// The save editor of Reworked in the launcher (inside ht_setup_wizard.cpp): the boats at the left, the one picked in the
// middle as it looks now, and what can be changed at the right. The data is ht_save_desk.h.

// Draws boats with their paint on a thread of its own: the last big picture asked for first, then the small ones.
class BoatPainter {
 public:
  struct Want{std::string key,boat,texture;paint::Design design;float yaw=35;int width=256,height=144;};
  ~BoatPainter(){{std::lock_guard lock(mutex_);stop_=true;wake_.notify_one();}if(worker_.joinable())worker_.join();}
  void Forget(){std::lock_guard lock(mutex_);small_.clear();big_.reset();done_.clear();shown_.clear();big_key_.clear();}
  rex::ui::ImmediateTexture* Small(rex::ui::ImGuiDrawer* drawer,const Want& w){
    Collect(drawer);
    auto it=shown_.find(w.boat);
    if(it==shown_.end()||it->second.key!=w.key){
      std::lock_guard lock(mutex_);
      shown_[w.boat].key=w.key;std::erase_if(small_,[&](auto& o){return o.boat==w.boat;});small_.push_back(w);Start();
    }
    return shown_[w.boat].texture.get();
  }
  rex::ui::ImmediateTexture* Big(rex::ui::ImGuiDrawer* drawer,const Want& w){
    Collect(drawer);
    if(w.key!=big_key_){std::lock_guard lock(mutex_);if(big_boat_!=w.boat)big_texture_.reset();big_boat_=w.boat;big_key_=w.key;big_=w;Start();}
    return big_texture_.get();
  }
 private:
  struct Shown{std::string key;std::unique_ptr<rex::ui::ImmediateTexture> texture;};
  struct Done{Want want;bool big=false;texture::Image image;};
  void Start(){if(!worker_.joinable())worker_=std::thread([this]{Loop();});wake_.notify_one();}
  void Collect(rex::ui::ImGuiDrawer* drawer){
    std::vector<Done> done;{std::lock_guard lock(mutex_);done.swap(done_);}
    for(auto& d:done){
      if(!d.image.width)continue;
      auto t=drawer->CreateTextureRGBA(d.image.width,d.image.height,reinterpret_cast<const uint8_t*>(d.image.pixels.data()));
      if(d.big){if(d.want.boat==big_boat_)big_texture_=std::move(t);}
      else if(auto& s=shown_[d.want.boat];s.key==d.want.key)s.texture=std::move(t);
    }
  }
  void Loop(){
    for(;;){
      Done d;
      {std::unique_lock lock(mutex_);wake_.wait(lock,[&]{return stop_||big_||!small_.empty();});if(stop_)return;
        if(big_){d.want=std::move(*big_);big_.reset();d.big=true;}else{d.want=std::move(small_.front());small_.pop_front();}}
      try{std::lock_guard one(PackBusy());d.image=Draw(d.want);}catch(const std::exception& e){REXLOG_WARN("[ht-edit] {}: {}",d.want.boat,e.what());}
      std::lock_guard lock(mutex_);done_.push_back(std::move(d));
    }
  }
  texture::Image Draw(const Want& w){
    const auto boat=paint::Open(w.boat);
    if(!boat)return {};
    const bool wide=!w.design.stickers.empty();
    const auto sheet_key=w.boat+"|"+w.texture+"|"+paint::WriteDesign(w.design);
    if(sheet_key!=sheet_key_){sheet_=paint::Bake(*boat,w.texture,w.design,wide,2);sheet_key_=sheet_key;}
    if(!sheet_.width)return {};
    return paint::Shown(*boat,sheet_,wide,w.yaw,w.width,w.height,true,w.texture);
  }
  std::mutex mutex_;std::condition_variable wake_;std::thread worker_;bool stop_=false;
  std::optional<Want> big_;std::deque<Want> small_;std::vector<Done> done_;
  std::map<std::string,Shown> shown_;
  std::string big_key_,big_boat_;std::unique_ptr<rex::ui::ImmediateTexture> big_texture_;
  std::string sheet_key_;texture::Image sheet_;  // of the thread
};

class SavePage {
 public:
  using Say=std::function<void(const std::string&,bool)>;
  ~SavePage(){if(worker_.joinable())worker_.join();}
  // Every frame while the page is open. `fresh`: it was just opened, so the files may be others.
  // True when the page of the players is the one picked: the launcher draws that one.
  enum Rest { kNothing, kPlayers, kCheats };  // what the launcher itself draws under the tabs
  Rest Draw(rex::ui::ImGuiDrawer* drawer,const std::filesystem::path& library,const std::string& player,bool playing,bool fresh,const Say& say){
    drawer_=drawer;say_=say;library_=library;playing_=playing;
    if(working_){if(!worker_done_){if(page_>2)return page_==3?kPlayers:kCheats;Muted(TR("Abrindo o perfil...","Opening the profile...","Abriendo el perfil..."));return kNothing;}Settle();working_=false;if(whole_)painter_.Forget();
      profile_=std::move(next_);if(!profile_.Find(boat_))boat_=profile_.Find(profile_.body)?profile_.body:profile_.boats.empty()?"":profile_.boats[0].id;
      Pick(boat_);balance_=int(profile_.balance);if(!said_.empty()){say_(said_,said_bad_);said_.clear();}}
    if(const auto where=Where(library);where!=where_){where_=where;change_={};Load(true);return kNothing;}
    if(fresh&&!change_.Any()){  // opened again: reads only what is not as it was
      const bool game=profile_.boats.empty()||game_seen_!=GameFiles(library)||mods_seen_!=ModChoices();
      if(game||profile_seen_!=ProfileFiles(library)){Load(game);return kNothing;}
    }
    player_=player;ImGui::Indent(S(8));Notes();ImGui::Unindent(S(8));
    if(profile_.boats.empty()){Muted(TR("Não foi possível ler os barcos do jogo.","The boats of the game could not be read.","No se pudieron leer los barcos del juego."));return kPlayers;}
    if(page_==0)Boats();else if(page_==1)Items();else if(page_==2)Last();
    Confirm();
    return page_==3?kPlayers:page_==4?kCheats:kNothing;
  }
  // Reads it before the page is opened, so that it is ready by then. Not while the game is open.
  void Prepare(const std::filesystem::path& library){
    if((working_&&!worker_done_)||change_.Any())return;
    if(const auto where=Where(library);where!=where_){where_=where;library_=library;Load(true);}
  }
  bool Prepared(const std::filesystem::path& library)const{return Where(library)==where_;}
  void Settle(){if(worker_.joinable())worker_.join();}  // the reading is over: the game may open the same files
  // The parts of the page, for the top of the window.
  static std::array<const char*,5> Tabs(){return {TR("Barcos","Boats","Barcos"),TR("Mapas e barcos","Maps and boats","Mapas y barcos"),TR("Histórico","History","Historial"),TR("Jogadores","Players","Jugadores"),TR("Trapaças","Cheats","Trucos")};}
  int& Page(){return page_;}
  // Save, discard and undo, to the left of a point on the line over the menu. Returns where they start.
  float Buttons(ImVec2 right,float height){
    if(working_||profile_.boats.empty()||page_>2)return right.x;
    const char* labels[]={TR("Salvar alterações###desk_save","Save changes###desk_save","Guardar cambios###desk_save"),TR("Descartar###desk_drop","Discard###desk_drop","Descartar###desk_drop"),TR("Desfazer edição###desk_undo","Undo edit###desk_undo","Deshacer edición###desk_undo")};
    lv::SlantLook look;look.pad=16;look.size=kFontSmall+.5f;
    const float gap=S(3);float x=right.x+gap;for(const char* l:labels)x-=lv::SlantWidth(l,g_scale,look)+gap;
    const float start=x;
    const auto place=[&](int i,bool on,bool enabled){
      look.on=on;look.enabled=enabled&&!playing_;
      const float w=lv::SlantWidth(labels[i],g_scale,look);
      ImGui::SetCursorScreenPos(ImVec2(x,right.y));x+=w+gap;
      return lv::SlantButton(labels[i],ImVec2(w,height),g_scale,look);
    };
    if(place(0,true,change_.Any()))ask_=true;
    if(place(1,false,change_.Any())){change_={};balance_=int(profile_.balance);Pick(boat_);}
    if(place(2,false,profile_.can_undo&&!change_.Any())){
      const bool ok=!instance::Running(OriginalUserDataRoot(library_))&&profile_change::Undo(UserDataRoot(library_));
      said_=ok?TR("A última edição foi desfeita.","The last edit was undone.","La última edición se deshizo."):TR("Não foi possível desfazer. Nada mudou.","It could not be undone. Nothing changed.","No se pudo deshacer. Nada cambió.");said_bad_=!ok;
      Load(false);
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",TR("Volta o perfil a como estava antes da última edição salva. Vale até a próxima corrida.","Puts the profile back as it was before the last saved edit. Until the next race.","Devuelve el perfil a como estaba antes de la última edición guardada. Hasta la próxima carrera."));
    return start;
  }
 private:
  static std::string N(int64_t v){auto s=std::to_string(v);for(int i=int(s.size())-3;i>0;i-=3)s.insert(size_t(i),g_ui_lang==1?",":".");return s;}
  static const char* Level(const std::string& l){return l=="I"?TR("Insana","Insane","Demencial"):l=="A"?TR("Especialista","Expert","Experto"):l=="B"?TR("Profissional","Pro","Profesional"):TR("Novato","Novice","Novato");}
  static const char* Attribute(int a){
    static constexpr const char* kNames[upgrades::kAttributes][3]={{"Velocidade","Top speed","Velocidad"},{"Aceleração","Acceleration","Aceleración"},{"Dirigibilidade","Handling","Manejo"},{"Estabilidade","Stability","Estabilidad"},{"Nitro","Nitro","Nitro"}};
    return ht::Say(kNames[a],g_ui_lang);
  }
  // Names, sizes and dates of files, to know whether they are still the ones that were read.
  static std::string Stamp(const std::filesystem::path& file){
    std::error_code ec;const auto size=std::filesystem::file_size(file,ec);if(ec)return U8(file.filename())+"|-\n";
    return U8(file.filename())+"|"+std::to_string(size)+"|"+std::to_string((long long)(std::filesystem::last_write_time(file,ec).time_since_epoch().count()))+"\n";
  }
  static std::string Stamps(const std::filesystem::path& folder){
    std::set<std::string> all;std::error_code ec;std::string out;
    for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec))if(std::error_code each;it->is_regular_file(each))all.insert(Stamp(it->path()));
    for(const auto& one:all)out+=one;
    return out+"/\n";
  }
  static std::string GameFiles(const std::filesystem::path& library){
    const std::filesystem::path game=GameDirectory(library),extra=dlc::Folder(UserDataRoot(library));
    return Stamp(game/"Base.apf")+Stamp(extra/"Pack01.apf")+Stamps(game/"Strings")+Stamps(extra/"Strings")+Stamps(mods::FolderOf(library,rex::filesystem::GetExecutableFolder()));
  }
  static std::string ModChoices(){const auto data=SettingsDirectory()/"mods";return Stamp(data/"registry.json")+Stamps(data/"fix");}
  static std::string ProfileFiles(const std::filesystem::path& library){const auto at=UserDataRoot(library);return Stamps(at)+Stamps(at/"garage")+Stamps(at/"edicao_anterior");}
  static std::string Where(const std::filesystem::path& library){return U8(library)+"|"+U8(UserDataRoot(library))+"|"+std::to_string(g_ui_lang);}
  void Load(bool whole){
    Settle();
    working_=true;worker_done_=false;whole_=whole;
    worker_=std::thread([this,whole,library=library_,language=g_ui_lang,locale=std::string(PortLocale(g_ui_id))]{
      try{
        std::lock_guard one(PackBusy());
        auto game=GameFiles(library),profile=ProfileFiles(library);  // as they were before: what changes meanwhile is read the next time
        next_=desk::Load(library,language,whole,locale);
        profile_seen_=std::move(profile);
        if(whole){game_seen_=std::move(game);mods_seen_=ModChoices();}  // the reading itself notes the mods it finds
      }catch(const std::exception& e){REXLOG_ERROR("[ht-edit] {}",e.what());next_={};}
      worker_done_=true;
    });
  }
  // The values with what is not saved yet over them.
  upgrades::Levels Levels(const std::string& b){const auto it=change_.levels.find(b);return it==change_.levels.end()?upgrades::Bought(b):it->second;}
  int Points(){return change_.points.value_or(upgrades::PointsLeft());}
  paint::Look Look(const std::string& b){const auto it=change_.looks.find(b);return it==change_.looks.end()?paint::Mine().Get(b):it->second;}
  bool Owned(const std::string& key){const auto it=change_.items.find(key);return it==change_.items.end()?wallet::Mine().Owns(key):it->second;}
  void SetLevels(const std::string& b,const upgrades::Levels& l){if(l==upgrades::Bought(b))change_.levels.erase(b);else change_.levels[b]=l;}
  void SetLook(const std::string& b,const paint::Look& l){if(paint::WriteLook(l)==paint::WriteLook(paint::Mine().Get(b)))change_.looks.erase(b);else change_.looks[b]=l;}
  void SetOwned(const std::string& key,bool on){if(on==wallet::Mine().Owns(key))change_.items.erase(key);else change_.items[key]=on;}
  void Pick(const std::string& b){
    boat_=b;yaw_=35;
    const auto* row=profile_.Find(b);
    skin_=row&&!row->skins.empty()?(b==profile_.body&&std::any_of(row->skins.begin(),row->skins.end(),[&](auto& s){return s.id==profile_.skin;})?profile_.skin:row->skins[0].id):"";
    std::snprintf(name_.data(),name_.size(),"%s",Look(b).name.c_str());
  }
  std::string Shown(const desk::BoatRow& b){const auto own=Look(b.id).name;return own.empty()?b.name:own;}
  BoatPainter::Want Wanted(const desk::BoatRow& b,const std::string& skin,int w,int h,float yaw){
    BoatPainter::Want want;want.boat=b.id;want.width=w;want.height=h;want.yaw=yaw;
    for(const auto& s:b.skins)if(s.id==skin||want.texture.empty())want.texture=s.diffuse;
    const auto look=Look(b.id);if(const auto it=look.skins.find(skin);it!=look.skins.end())want.design=it->second;
    want.key=b.id+"|"+want.texture+"|"+paint::WriteDesign(want.design)+"|"+std::to_string(int(yaw))+"|"+std::to_string(w)+"x"+std::to_string(h);
    return want;
  }
  void Notes(){
    if(playing_)Colored(kWarn,TR("O jogo está aberto: aqui dá só para ver. Feche o jogo para mudar algo.","The game is open: this is view only. Close the game to change something.","El juego está abierto: aquí solo se puede ver. Cierra el juego para cambiar algo."));
    else if(!profile_.started)Muted(TR("O saldo e as melhorias aparecem aqui depois que o jogo for aberto uma vez no Reworked.","The balance and the upgrades show up here once the game has been opened in Reworked.","El saldo y las mejoras aparecen aquí cuando el juego se haya abierto una vez en Reworked."));
  }
  // The profile: its money and the difficulty the game opens with.
  void Money(){
    Rule();
    ImGui::BeginDisabled(playing_);
    ImGui::BeginDisabled(!profile_.started);
    const ImVec2 at=ImGui::GetCursorScreenPos();
    const char* credits=TR("Créditos","Credits","Créditos");
    const float words=std::max(ImGui::CalcTextSize(credits).x,S(64))+S(10),all=ImGui::GetContentRegionAvail().x,stepper=S(38*2+8*2+78);
    ImGui::TextUnformatted(credits);
    PushSize(kFontBadge);ImGui::GetWindowDrawList()->AddText(ImVec2(at.x,at.y+S(20)),ImGui::GetColorU32(kMuted),lv::Shorten(player_,words-S(4)).c_str());ImGui::PopFont();
    ImGui::SetCursorScreenPos(ImVec2(at.x+words,at.y));
    ImGui::BeginGroup();
    if(Stepper("desk_balance",&balance_,0,int(wallet::kMost),100,78)){if(balance_==profile_.balance)change_.balance.reset();else change_.balance=balance_;}
    ImGui::EndGroup();
    ImGui::EndDisabled();
    // Beside it, or under it when there is no room.
    static constexpr const char* kLevels[]={"C","B","A","I"};
    const auto now=change_.difficulty.value_or(profile_.difficulty);
    int level=-1;for(int i=0;i<4;++i)if(now==kLevels[i])level=i;
    const char* names[]={Level("C"),Level("B"),Level("A"),Level("I")};const int before=level;
    const float left=words+stepper+S(16);
    const bool beside=all-left>S(330);
    ImGui::SetCursorScreenPos(beside?ImVec2(at.x+left,at.y-S(5)):ImVec2(at.x,at.y+S(40)));
    Choice("desk_level",TR("Última dificuldade","Last difficulty","Última dificultad"),&level,names,4);
    if(level!=before&&level>=0){if(kLevels[level]==profile_.difficulty)change_.difficulty.reset();else change_.difficulty=kLevels[level];}
    ImGui::EndDisabled();
  }
  // A name in the room there is: smaller when it is long, and with "..." only when that is not enough.
  static void Fitted(ImDrawList* draw,ImVec2 at,float room,ImU32 colour,std::string text){
    auto* font=ImGui::GetFont();const float full=ImGui::GetFontSize(),wide=ImGui::CalcTextSize(text.c_str()).x;
    const float size=wide>room?std::max(full*.78f,full*room/wide):full;
    const auto width=[&](const std::string& t){return font->CalcTextSizeA(size,FLT_MAX,0,t.c_str()).x;};
    if(width(text)>room+1){
      while(!text.empty()&&width(text+"...")>room){while(text.size()>1&&(text.back()&0xC0)==0x80)text.pop_back();text.pop_back();}
      text+="...";
    }
    draw->AddText(font,size,ImVec2(at.x,at.y+(full-size)*.5f),colour,text.c_str());
  }
  // ---- The boats ----
  void Boats(){
    const float left=S(136+16+10),right=S((g_narrow?352:380)+16),gap=S(g_narrow?0:8);
    BeginColumn("desk_list",ImVec2(left,0));
    for(const auto& b:profile_.boats){
      ImGui::PushID(b.id.c_str());
      const bool chosen=b.id==boat_;
      const auto skin=!b.missing&&!b.skins.empty()?(chosen?skin_:b.id==profile_.body?profile_.skin:b.skins[0].id):std::string();
      auto* picture=!b.missing&&ImGui::IsRectVisible(S2(136,110))?painter_.Small(drawer_,Wanted(b,skin,256,144,35)):nullptr;
      if(BoatCard("pick",picture,Shown(b)+(Dirty(b.id)?" *":""),chosen,b.mod?b.missing?TR("faltando","missing","falta"):"mod":nullptr,b.missing?ImGui::GetColorU32(kWarn):IM_COL32(150,215,245,255)))Pick(b.id);
      ImGui::PopID();
    }
    EndColumn();
    const auto* found=profile_.Find(boat_);
    if(!found)return;
    const auto row=*found;
    ImGui::SameLine(0,gap);
    BeginColumn("desk_view",ImVec2(std::max(S(200),ImGui::GetContentRegionAvail().x-right-gap),0));
    PushName();ImGui::TextUnformatted(lv::Shorten(Shown(row),ImGui::GetContentRegionAvail().x).c_str());ImGui::PopFont();
    if(row.missing)Colored(kWarn,TR("Este barco não está instalado. Pintura, melhorias e histórico continuam guardados.","This boat is not installed. Paint, upgrades and history are still kept.","Este barco no está instalado. Pintura, mejoras e historial siguen guardados."));
    else{
      const ImVec2 at=ImGui::GetCursorScreenPos(),size(ImGui::GetContentRegionAvail().x,std::max(S(150),std::min(ImGui::GetContentRegionAvail().y-S(g_narrow?168:124),ImGui::GetContentRegionAvail().x*.60f)));
      const float density=std::clamp(lv::WindowDensity(),1.f,2.f);
      const int pw=std::clamp(int(size.x*.94f*density)/8*8,160,960),ph=std::clamp(int(size.y*.9f*density)/8*8,120,640);
      auto* t=painter_.Big(drawer_,Wanted(row,skin_,pw,ph,yaw_));
      Stage(t,size);
      if(!t){const char* wait=TR("Pintando...","Painting...","Pintando...");const ImVec2 ts=ImGui::CalcTextSize(wait);ImGui::GetWindowDrawList()->AddText(ImVec2(at.x+(size.x-ts.x)/2,at.y+(size.y-ts.y)/2),IM_COL32(190,215,235,255),wait);}
      ImGui::InvisibleButton("turn",size);
      touch::Keep();
      if(ImGui::IsItemActive()&&ImGui::IsMouseDragging(0)){yaw_-=ImGui::GetIO().MouseDelta.x*.5f;}
      const ImVec2 line=ImGui::GetCursorScreenPos(),side=S2(84,38);
      if(StyledButton(TR("< Girar###yl","< Turn###yl","< Girar###yl"),side,false))yaw_-=30;
      ImGui::SameLine();ImGui::SetCursorScreenPos(ImVec2(at.x+size.x-side.x,line.y));
      if(StyledButton(TR("Girar >###yr","Turn >###yr","Girar >###yr"),side,false))yaw_+=30;
      if(row.id==profile_.body){
        const float room=size.x-2*side.x-S(20);
        PushSize(kFontSmall);const char* last=TR("É o barco da última corrida.","It is the boat of the last race.","Es el barco de la última carrera.");
        const ImVec2 ts=ImGui::CalcTextSize(last,nullptr,false,room);
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(at.x+(size.x-ts.x)/2,line.y+(side.y-ts.y)/2),ImGui::GetColorU32(kMuted),last,nullptr,room);ImGui::PopFont();
      }
      ImGui::SetCursorScreenPos(ImVec2(at.x,line.y+side.y+S(10)));
    }
    Money();
    EndColumn();
    ImGui::SameLine(0,gap);
    FromList();BeginColumn("desk_tools");
    const char* tools[]={TR("Melhorias","Upgrades","Mejoras"),TR("Visual","Look","Aspecto"),TR("Estatísticas","Statistics","Estadísticas")};
    tool_=lv::SubTabs("desk_tool",tools,3,tool_,g_scale);
    ImGui::BeginDisabled(playing_&&tool_!=2);
    if(tool_==0)Upgrades(row);else if(tool_==1)Paint(row);else Stats(row);
    ImGui::EndDisabled();
    EndColumn();
  }
  bool Dirty(const std::string& b){return change_.levels.contains(b)||change_.looks.contains(b);}
  void Upgrades(const desk::BoatRow& row){
    ImGui::BeginDisabled(!profile_.started);
    const auto now=upgrades::Bought(row.id);
    auto next=Levels(row.id);
    const auto limits=upgrades::LimitsOf(row.id);
    const char* colours=TR("Azul: o que o barco tem. Verde: o que você está dando. Laranja: o que está tirando.","Blue: what the boat has. Green: what you are adding. Orange: what you are taking.","Azul: lo que tiene. Verde: lo que añades. Naranja: lo que quitas.");
    auto* draw=ImGui::GetWindowDrawList();
    for(int a=0;a<upgrades::kAttributes;++a){
      ImGui::PushID(a);
      const ImVec2 at=ImGui::GetCursorScreenPos(),side=S2(36,34);
      const float right=at.x+ImGui::GetContentRegionAvail().x,x0=at.x+S(g_narrow?102:110),tail=S(48),b0=x0+side.x+S(8),b1=right-tail-side.x-S(8);
      const float cy=at.y+side.y/2;
      draw->AddText(ImVec2(at.x,cy-ImGui::GetFontSize()/2),ImGui::GetColorU32(ImGuiCol_Text),Attribute(a));
      ImGui::SetCursorScreenPos(ImVec2(x0,at.y));
      ImGui::BeginDisabled(next[a]<=upgrades::kFactory);if(StyledButton("-###less",side,false))next[a]-=upgrades::kStep;ImGui::EndDisabled();
      ImGui::SameLine();ImGui::SetCursorScreenPos(ImVec2(b1+S(8),at.y));
      ImGui::BeginDisabled(next[a]>=limits[a]);if(StyledButton("+###more",side,false))next[a]+=upgrades::kStep;ImGui::EndDisabled();
      // The whole bar is 100%: what it leaves the factory with, and the steps this boat can still take.
      const float w=b1-b0,h=S(9);const auto x=[&](int percent){return b0+w*float(percent)/100;};
      draw->AddRectFilled(ImVec2(b0,cy-h),ImVec2(b1,cy+h),IM_COL32(10,44,73,255),S(3));
      draw->AddRectFilled(ImVec2(b0,cy-h),ImVec2(x(upgrades::kFactory),cy+h),IM_COL32(47,154,224,255),S(3));
      for(int step=upgrades::kFactory+upgrades::kStep;step<=std::max({limits[a],now[a],next[a]});step+=upgrades::kStep){
        const bool had=now[a]>=step,has=next[a]>=step;
        draw->AddRectFilled(ImVec2(x(step-upgrades::kStep)+S(1.4f),cy-h),ImVec2(x(step),cy+h),has?had?IM_COL32(47,154,224,255):IM_COL32(79,220,158,255):had?IM_COL32(240,146,58,255):IM_COL32(58,109,147,255),S(1));
      }
      char text[16];std::snprintf(text,sizeof text,"%d%%",next[a]);
      draw->AddText(ImVec2(right-ImGui::CalcTextSize(text).x,cy-ImGui::GetFontSize()/2),next[a]>now[a]?IM_COL32(79,220,158,255):next[a]<now[a]?IM_COL32(240,166,88,255):IM_COL32(240,248,255,255),text);
      ImGui::SetCursorScreenPos(ImVec2(at.x,at.y+S(43)));ImGui::Dummy(ImVec2(0,0));ImGui::SetCursorScreenPos(ImVec2(at.x,at.y+S(43)));
      ImGui::PopID();
    }
    Rule();
    int points=Points();
    {const ImVec2 at=ImGui::GetCursorScreenPos();
     draw->AddText(ImVec2(at.x,at.y+(S(36)-ImGui::GetFontSize())/2),ImGui::GetColorU32(ImGuiCol_Text),TR("Pontos grátis (todos os barcos)","Free points (all boats)","Puntos gratis (todas)"));
     ImGui::SetCursorScreenPos(ImVec2(at.x+ImGui::GetContentRegionAvail().x-S(38*2+8*2+70),at.y));}
    ImGui::BeginGroup();
    if(Stepper("points",&points,0,50,1)){if(points==upgrades::PointsLeft())change_.points.reset();else change_.points=points;}
    ImGui::EndGroup();
    ButtonFlow flow;
    if(flow.Button(TR("Tudo no máximo###max","All to the top###max","Todo al máximo###max"),false))next=limits;
    if(flow.Button(TR("De fábrica###stock","Factory###stock","De fábrica###stock"),false))next=upgrades::kStock;
    if(flow.Button(TR("Como está no save###asis","As in the save###asis","Como en la partida###asis"),false))next=now;
    Muted(colours);
    SetLevels(row.id,next);
    ImGui::EndDisabled();
    Muted(TR("Isto não gasta nem devolve créditos. Fica anotado como ajuste do editor.","This neither spends nor gives back credits. It is noted as an adjustment of the editor.","Esto no gasta ni devuelve créditos. Queda anotado como ajuste del editor."));
  }
  void Paint(const desk::BoatRow& row){
    if(row.missing){Muted(TR("Instale o barco para mudar o visual.","Install the boat to change its look.","Instala el barco para cambiar su aspecto."));return;}
    auto look=Look(row.id);
    ImGui::TextUnformatted(TR("Nome do barco","Name of the boat","Nombre del barco"));
    ImGui::SetNextItemWidth(-1);
    if(ImGui::InputTextWithHint("##boat_name",row.name.c_str(),name_.data(),name_.size()))look.name=paint::CleanName(name_.data());
    ImGui::TextUnformatted("Skin");
    const auto title=[&](const desk::SkinRow& s,size_t i){if(paint::OwnSkin(s.id)){const auto it=look.titles.find(s.id);return it==look.titles.end()||it->second.empty()?std::string(TR("Minha pintura","My paint","Mi pintura")):it->second;}return mods::SkinTitle(s.name.empty()?s.first?std::string("Original"):"Skin "+std::to_string(i+1):s.name,s.tier,g_ui_lang);};
    size_t index=0;for(size_t i=0;i<row.skins.size();++i)if(row.skins[i].id==skin_)index=i;
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##skin",row.skins.empty()?"-":title(row.skins[index],index).c_str())){
      for(size_t i=0;i<row.skins.size();++i)if((!paint::OwnSkin(row.skins[i].id)||look.Has(row.skins[i].id))&&ImGui::Selectable((title(row.skins[i],i)+"###"+row.skins[i].id).c_str(),i==index)){skin_=row.skins[i].id;index=i;}
      ImGui::EndCombo();
    }
    if(!row.skins.empty()&&!row.skins[index].first&&(!row.mod||row.skins[index].price)&&!paint::OwnSkin(skin_)&&profile_.started){
      bool on=Owned("Skin:"+skin_);
      if(ImGui::Checkbox(TR("Liberar esta skin###own_skin","Unlock this skin###own_skin","Desbloquear esta skin###own_skin"),&on))SetOwned("Skin:"+skin_,on);
      if(const int price=row.skins[index].price;price&&ImGui::IsItemHovered())ImGui::SetTooltip(TR("Desmarcada, ela custa %d créditos no jogo.","Unchecked, it costs %d credits in the game.","Sin marcar, cuesta %d créditos en el juego."),price);
      else if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",TR("Desmarcada, ela depende do desafio do jogo.","Unchecked, it depends on the challenge of the game.","Sin marcar, depende del desafío del juego."));
    }
    const auto next=change_.next.value_or(std::pair{profile_.body,profile_.skin});
    bool race=next.first==row.id&&next.second==skin_;
    if(ImGui::Checkbox(TR("Usar na próxima corrida###race_skin","Use in the next race###race_skin","Usar en la próxima carrera###race_skin"),&race)){
      if(race&&!(profile_.body==row.id&&profile_.skin==skin_))change_.next=std::pair{row.id,skin_};else change_.next.reset();
    }
    paint::Design design;if(const auto it=look.skins.find(skin_);it!=look.skins.end())design=it->second;
    const auto before=design;
    Kept(row,design);
    ImGui::SeparatorText(TR("Cores e adesivos","Colours and stickers","Colores y adhesivos"));
    static constexpr const char* kPaints[3][3]={{"Principal","Main","Principal"},{"Secundária","Secondary","Secundaria"},{"Detalhe","Detail","Detalle"}};
    for(int k=0;k<paint::kColours;++k){
      ImGui::PushID(k);
      bool own=design.colours[size_t(k)]>=0;
      if(ImGui::Checkbox(ht::Say(kPaints[k],g_ui_lang),&own))design.colours[size_t(k)]=own?0x2090E0:-1;
      if(own){
        const auto c=uint32_t(design.colours[size_t(k)]);float rgb[3]={float(c>>16&255)/255,float(c>>8&255)/255,float(c&255)/255};
        ImGui::SameLine(S(130));ImGui::SetNextItemWidth(-1);
        if(ImGui::ColorEdit3("##c",rgb,ImGuiColorEditFlags_DisplayHex))design.colours[size_t(k)]=int32_t(uint32_t(std::lround(rgb[0]*255))<<16|uint32_t(std::lround(rgb[1]*255))<<8|uint32_t(std::lround(rgb[2]*255)));
        touch::Keep();
      }
      ImGui::PopID();
    }
    ImGui::Checkbox(TR("Casco liso, sem os desenhos da skin###clean","Plain hull, without the drawings of the skin###clean","Casco liso, sin los dibujos de la skin###clean"),&design.clean);
    ImGui::TextUnformatted((std::string(TR("Adesivos: ","Stickers: ","Adhesivos: "))+std::to_string(design.stickers.size())).c_str());
    int gone=-1;
    for(size_t i=0;i<design.stickers.size();++i){
      auto& s=design.stickers[i];ImGui::PushID(int(100+i));
      auto label=s.image.substr(s.image.find(':')+1);
      {const auto at=ImGui::GetCursorScreenPos();Fitted(ImGui::GetWindowDrawList(),ImVec2(at.x,at.y+ImGui::GetStyle().FramePadding.y),S(122),ImGui::GetColorU32(ImGuiCol_Text),label);ImGui::Dummy(ImVec2(S(122),ImGui::GetFrameHeight()));}
      ImGui::SameLine(S(130));
      int see=int(std::lround(s.opacity*100));ImGui::SetNextItemWidth(std::max(S(60),ImGui::GetContentRegionAvail().x-S(82)));
      if(ImGui::SliderInt("##o",&see,0,100,TR("visível %d%%","visible %d%%","visible %d%%")))s.opacity=float(see)/100;
      touch::Keep();
      ImGui::SameLine();if(StyledButton(TR("Tirar###gone","Remove###gone","Quitar###gone"),ImVec2(-1,0),false))gone=int(i);
      ImGui::PopID();
    }
    if(gone>=0)design.stickers.erase(design.stickers.begin()+gone);
    ButtonFlow flow;
    ImGui::BeginDisabled(design.Empty());if(flow.Button(TR("Pintura de fábrica###plain","Factory paint###plain","Pintura de fábrica###plain"),false,32))design={};ImGui::EndDisabled();
    if(!(design==before)){  // a paint made on a skin of the game goes on the list beside it
      if(design.Empty()){look.skins.erase(skin_);look.titles.erase(skin_);skin_=paint::BaseSkin(skin_);}
      else if(const auto place=look.Place(skin_);place.empty())say_(TR("Esta skin já tem 2 pinturas suas. Escolha uma delas para mudar.","This skin already has 2 paints of yours. Pick one of them to change it.","Esta skin ya tiene 2 pinturas tuyas. Elige una de ellas para cambiarla."),true);
      else{
        const auto old=std::find_if(kept_.begin(),kept_.end(),[&](const auto& p){return p.design==design;});
        look.skins[place]=design;
        if(auto& name=look.titles[place];name.empty()||old!=kept_.end())name=look.Free(old!=kept_.end()&&!old->name.empty()?old->name:std::string(TR("Minha pintura","My paint","Mi pintura")),place);
        skin_=place;
      }
    }
    if(paint::OwnSkin(skin_)&&look.Has(skin_)){
      std::array<char,96> name{};std::snprintf(name.data(),name.size(),"%s",look.titles[skin_].c_str());
      ImGui::TextUnformatted(TR("Nome na lista de skins","Name on the list of skins","Nombre en la lista de skins"));ImGui::SetNextItemWidth(-1);
      if(ImGui::InputText("##title",name.data(),name.size()))look.titles[skin_]=paint::CleanName(name.data());
    }
    SetLook(row.id,look);
    Muted(TR("Adesivos novos são colocados na garagem do jogo.","New stickers are placed in the garage of the game.","Los adhesivos nuevos se colocan en el garaje del juego."));
  }
  // The paints kept for this boat: worn, kept under a name, sent to others.
  void Kept(const desk::BoatRow& row,paint::Design& design){
    if(sharing_.valid()&&sharing_.wait_for(std::chrono::seconds(0))==std::future_status::ready){const auto [text,bad]=sharing_.get();say_(text,bad);kept_boat_.clear();}
    if(kept_boat_!=row.id||ImGui::GetTime()>kept_next_){kept_=share::Mine(row.id);kept_boat_=row.id;kept_next_=ImGui::GetTime()+3;}
    ImGui::SeparatorText(TR("Minhas pinturas","My paints","Mis pinturas"));
    const share::Paint* on=nullptr;for(const auto& p:kept_)if(!on&&p.design==design)on=&p;
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##kept",on?on->name.c_str():kept_.empty()?TR("Nenhuma guardada","None kept","Ninguna guardada"):TR("Escolher uma guardada...","Pick a kept one...","Elegir una guardada..."))){
      for(const auto& p:kept_)if(ImGui::Selectable(((p.name.empty()?"-":p.name)+"###"+p.file).c_str(),&p==on)){
        std::lock_guard one(PackBusy());const auto note=share::Suit(p,skin_,design,g_ui_lang);if(!note.empty())say_(note,false);}
      ImGui::EndCombo();
    }
    ButtonFlow flow;
    ImGui::BeginDisabled(sharing_.valid());
    if(flow.Button(TR("Salvar como...###keep_as","Save as...###keep_as","Guardar como...###keep_as"),false,32)){keep_name_={};ImGui::OpenPopup("###keep_paint");}
    if(flow.Button(TR("Exportar...###send_paint","Export...###send_paint","Exportar...###send_paint"),false,32))ImGui::OpenPopup("###send_paint");
    ImGui::EndDisabled();
    share::Paint p;p.boat=row.id;p.boat_name=row.name;p.skin=skin_;p.name=on?on->name:TR("Pintura","Paint","Pintura");p.custom=Look(row.id).name;p.design=design;
    ImGui::SetNextWindowSize(ImVec2(std::min(S(460),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(BeginModal(TR("Guardar a pintura###keep_paint","Keep the paint###keep_paint","Guardar la pintura###keep_paint"),nullptr,ImGuiWindowFlags_NoResize)){
      CloseOnBack();
      ImGui::TextUnformatted(TR("Nome da pintura","Name of the paint","Nombre de la pintura"));
      if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
      ImGui::SetNextItemWidth(-1);ImGui::InputText("##keep_name",keep_name_.data(),keep_name_.size());
      p.name=paint::CleanName(keep_name_.data());
      ImGui::BeginDisabled(p.name.empty());
      if(StyledButton(TR("Guardar###keep_ok","Keep###keep_ok","Guardar###keep_ok"),ImVec2(S(120),S(kButtonH)),true)){
        sharing_=std::async(std::launch::async,[p]{std::lock_guard one(PackBusy());const bool ok=!share::Keep(p).empty();
          return std::pair{ok?std::string(TR("Pintura guardada: ","Paint kept: ","Pintura guardada: "))+p.name:std::string(TR("Não foi possível guardar a pintura.","The paint could not be kept.","No se pudo guardar la pintura.")),!ok};});
        ImGui::CloseCurrentPopup();}
      ImGui::EndDisabled();
      ImGui::SameLine();if(StyledButton(TR("Cancelar###no","Cancel###no","Cancelar###no"),ImVec2(S(120),S(kButtonH)),false))ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::SetNextWindowSize(ImVec2(std::min(S(460),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(BeginModal(TR("Exportar pintura###send_paint","Export paint###send_paint","Exportar pintura###send_paint"),nullptr,ImGuiWindowFlags_NoResize)){
      CloseOnBack();
      ImGui::TextWrapped("%s",TR("Cria um ZIP na pasta PINTURAS, ao lado do jogo. Nada é publicado.","Makes a ZIP in the PINTURAS folder, beside the game. Nothing is published.","Crea un ZIP en la carpeta PINTURAS, junto al juego. No se publica nada."));
      ImGui::Checkbox(TR("Levar minhas imagens (só se eu puder distribuir)###with_own","Send my pictures along (only if I may share them)###with_own","Incluir mis imágenes (solo si puedo distribuirlas)###with_own"),&send_images_);
      ImGui::BeginDisabled(p.custom.empty());ImGui::Checkbox(TR("Levar o nome que dei ao barco###with_name","Send the name I gave the boat###with_name","Incluir el nombre que di al barco###with_name"),&send_name_);ImGui::EndDisabled();
      if(StyledButton(TR("Criar o ZIP###send_ok","Make the ZIP###send_ok","Crear el ZIP###send_ok"),ImVec2(S(140),S(kButtonH)),true)){
        sharing_=std::async(std::launch::async,[p,images=send_images_,name=send_name_]{std::lock_guard one(PackBusy());const auto file=share::Export(p,images,name);
          if(!file.empty())OpenFolder(file.parent_path());
          return std::pair{file.empty()?std::string(TR("Não foi possível gravar na pasta PINTURAS.","Could not write in the PINTURAS folder.","No se pudo guardar en la carpeta PINTURAS.")):std::string(TR("Pronta em PINTURAS: ","Ready in PINTURAS: ","Lista en PINTURAS: "))+U8(file.filename()),file.empty()};});
        ImGui::CloseCurrentPopup();}
      ImGui::SameLine();if(StyledButton(TR("Cancelar###no","Cancel###no","Cancelar###no"),ImVec2(S(120),S(kButtonH)),false))ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  void Stats(const desk::BoatRow& row){
    const auto b=history::Mine().Of(row.id);
    if(ImGui::BeginTable("stats",2,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_SizingStretchProp)){
      for(int i=0;i<history::kLines;++i){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted(history::Name(i,g_ui_lang));
        ImGui::TableSetColumnIndex(1);ImGui::TextUnformatted(history::Value(b,wallet::Mine(),row.id,i,g_ui_lang).c_str());
      }
      ImGui::EndTable();
    }
    Muted(history::SinceWords(history::Mine().Since(),g_ui_lang).c_str());
  }
  // ---- What the credits open ----
  void Items(){
    ImGui::BeginDisabled(playing_||!profile_.started);
    static constexpr const char* kKinds[3][3]={{"Barcos","Boats","Barcos"},{"Mapas e provas","Maps and events","Mapas y pruebas"},{"Campeonatos","Championships","Campeonatos"}};
    for(int kind=0;kind<3;++kind){
      ImGui::PushID(kind);
      BeginCard("items",ImVec2(0,0));
      CardTitle(ht::Say(kKinds[kind],g_ui_lang),nullptr);
      const auto label=[&](const auto& i){return i.name+(i.price?"  ("+N(i.price)+")":TR("  (grátis)","  (free)","  (gratis)"));};
      float widest=1;for(const auto& i:profile_.items)if(i.kind==kind)widest=std::max(widest,ImGui::CalcTextSize(label(i).c_str()).x);
      widest+=ImGui::GetFrameHeight()+ImGui::GetStyle().ItemInnerSpacing.x+2*ImGui::GetStyle().CellPadding.x;  // as many columns as show every name whole
      if(ImGui::BeginTable("t",std::clamp(int(ImGui::GetContentRegionAvail().x/widest),1,3),ImGuiTableFlags_SizingStretchSame)){
        for(const auto& i:profile_.items){
          if(i.kind!=kind)continue;
          ImGui::TableNextColumn();
          bool on=!i.price||Owned(i.key);
          ImGui::BeginDisabled(!i.price);
          if(ImGui::Checkbox((label(i)+"###"+i.key).c_str(),&on))SetOwned(i.key,on);
          ImGui::EndDisabled();
        }
        ImGui::EndTable();
      }
      EndCard();
      ImGui::PopID();
    }
    ImGui::EndDisabled();
    Muted(TR("Marcar ou desmarcar aqui não compra nem devolve créditos. Os itens grátis ficam sempre abertos, então sempre há um barco e um mapa para jogar.",
      "Checking or unchecking here neither buys nor gives credits back. Free items stay open, so there is always a boat and a map to play.",
      "Marcar o desmarcar aquí no compra ni devuelve créditos. Los elementos gratis quedan siempre abiertos, así que siempre hay un barco y un mapa para jugar."));
  }
  std::string ItemName(const std::string& key){
    for(const auto& i:profile_.items)if(i.key==key)return i.name;
    const auto boat=[&](const std::string& id){const auto* b=profile_.Find(id);return b?Shown(*b):id;};
    if(key.starts_with("Up:")){
      std::vector<std::string> part;std::istringstream in(key);for(std::string one;std::getline(in,one,':');)part.push_back(one);
      if(part.size()==4)for(int a=0;a<upgrades::kAttributes;++a)if(part[2]==upgrades::kIds[size_t(a)])return boat(part[1])+", "+Attribute(a)+" "+part[3]+"%";
    }
    if(key.starts_with("Points:*:"))return TR("Pontos grátis: ","Free points: ","Puntos gratis: ")+key.substr(9);
    if(key.starts_with("Points:"))if(const auto cut=key.rfind(':');cut>7)return boat(key.substr(7,cut-7))+": "+key.substr(cut+1)+TR(" pontos"," points"," puntos");
    if(key.starts_with("Skin:"))for(const auto& b:profile_.boats)for(size_t i=0;i<b.skins.size();++i)if(b.skins[i].id==key.substr(5))return b.name+", "+(b.skins[i].name.empty()?"Skin "+std::to_string(i+1):b.skins[i].name);
    return key=="-"||key.starts_with("Trophy:")||key.starts_with("Gift:")||key.starts_with("Day:")?"":key;
  }
  void Last(){
    const auto lines=wallet::Mine().Last(120);
    if(lines.empty()){Muted(TR("Nada aconteceu ainda neste perfil.","Nothing has happened in this profile yet.","Todavía no pasó nada en este perfil."));return;}
    if(ImGui::BeginTable("last",4,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_SizingStretchProp)){
      for(const auto& l:lines){
        const char* what=l.kind=="earn"?TR("Prêmio de corrida","Race prize","Premio de carrera"):l.kind=="buy"?l.change?TR("Compra","Purchase","Compra"):TR("Ponto grátis","Free point","Punto gratis"):l.kind=="prize"&&l.item.starts_with("Gift:")?TR("Bônus de carreira","Career bonus","Bono de carrera"):l.kind=="prize"&&l.item.starts_with("Day:")?TR("Desafio do dia","Challenge of the day","Reto del día"):l.kind=="prize"?TR("Prêmio de conquista","Achievement prize","Premio de logro"):l.kind=="edit"?TR("Editor: saldo","Editor: balance","Editor: saldo"):
          l.kind=="set"?TR("Editor: liberado","Editor: given","Editor: dado"):l.kind=="drop"?TR("Editor: retirado","Editor: taken","Editor: quitado"):l.kind=="points"?TR("Pontos de melhoria","Upgrade points","Puntos de mejora"):TR("Save lido","Save read","Partida leída");
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted(l.when>1000000000?history::Day(l.when,g_ui_lang).c_str():"-");
        ImGui::TableSetColumnIndex(1);ImGui::TextUnformatted(what);
        ImGui::TableSetColumnIndex(2);ImGui::TextUnformatted(ItemName(l.item).c_str());
        ImGui::TableSetColumnIndex(3);if(l.change)ImGui::TextUnformatted(((l.change>0?"+":"-")+N(std::abs(l.change))).c_str());
      }
      ImGui::EndTable();
    }
  }
  // ---- Saving ----
  void Confirm(){
    const std::string title=std::string(TR("Salvar alterações","Save changes","Guardar cambios"))+"###desk_confirm";
    if(ask_){ask_=false;ImGui::OpenPopup(title.c_str());}
    ImGui::SetNextWindowSizeConstraints(ImVec2(S(460),0),ImVec2(S(640),S(520)));
    if(!BeginModal(title.c_str(),nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    std::vector<std::string> progress,look;
    const auto boat=[&](const std::string& id){const auto* b=profile_.Find(id);return b?Shown(*b):id;};
    if(change_.balance)progress.push_back(std::string(TR("Créditos: ","Credits: ","Créditos: "))+N(profile_.balance)+" > "+N(*change_.balance));
    for(const auto& [b,l]:change_.levels){
      std::string text=boat(b)+": ";const auto now=upgrades::Bought(b);bool first=true;
      for(int a=0;a<upgrades::kAttributes;++a)if(l[a]!=now[a]){text+=(first?"":", ")+std::string(Attribute(a))+" "+std::to_string(now[a])+"% > "+std::to_string(l[a])+"%";first=false;}
      progress.push_back(text);
    }
    if(change_.points)progress.push_back(TR("Pontos grátis: ","Free points: ","Puntos gratis: ")+std::to_string(*change_.points));
    for(const auto& [key,on]:change_.items)progress.push_back(ItemName(key)+": "+(on?TR("liberado","given","abierto"):TR("bloqueado","locked","bloqueado")));
    if(change_.difficulty)look.push_back(std::string(TR("Dificuldade: ","Difficulty: ","Dificultad: "))+Level(*change_.difficulty));
    if(change_.next)look.push_back(std::string(TR("Próxima corrida: ","Next race: ","Próxima carrera: "))+boat(change_.next->first));
    for(const auto& [b,l]:change_.looks)look.push_back(boat(b)+TR(": nome ou pintura",": name or paint",": nombre o pintura"));
    const auto show=[&](const char* head,const std::vector<std::string>& lines){
      if(lines.empty())return;
      Colored(kAccentHover,head);
      for(size_t i=0;i<lines.size()&&i<14;++i)ImGui::TextWrapped("%s",lines[i].c_str());
      if(lines.size()>14)Muted((std::string(TR("e mais ","and ","y "))+std::to_string(lines.size()-14)+TR(""," more"," más")).c_str());
    };
    show(TR("Muda o progresso","Changes the progress","Cambia el progreso"),progress);
    show(TR("Muda só a aparência e as escolhas","Changes only looks and choices","Cambia solo el aspecto y las elecciones"),look);
    Muted(TR("Uma cópia de tudo é guardada antes. Dá para desfazer até a próxima corrida.","A copy of everything is kept first. It can be undone until the next race.","Antes se guarda una copia de todo. Se puede deshacer hasta la próxima carrera."));
    ButtonFlow flow;
    if(flow.Button(TR("Salvar###desk_yes","Save###desk_yes","Guardar###desk_yes"),true)){ImGui::CloseCurrentPopup();Write();}
    if(flow.Button(TR("Cancelar###desk_no","Cancel###desk_no","Cancelar###desk_no"),false))ImGui::CloseCurrentPopup();
    CloseOnBack();
    ImGui::EndPopup();
  }
  void Write(){
    if(instance::Running(OriginalUserDataRoot(library_))){playing_=true;return;}
    std::string why;
    {std::lock_guard one(PackBusy());why=desk::Save(library_,profile_,change_,nullptr);}
    said_bad_=!why.empty();
    said_=why.empty()?TR("Alterações salvas. O estado anterior foi guardado.","Changes saved. The state before was kept.","Cambios guardados. El estado anterior quedó guardado."):
      why=="changed"?TR("O perfil mudou enquanto você editava. Ele foi lido de novo; nada foi gravado.","The profile changed while you were editing. It was read again; nothing was written.","El perfil cambió mientras editabas. Se leyó de nuevo; no se escribió nada."):
      why=="backup"?TR("Não foi possível guardar a cópia de segurança. Nada mudou.","The backup could not be made. Nothing changed.","No se pudo hacer la copia de seguridad. Nada cambió."):
      TR("Não foi possível gravar. O perfil voltou a como estava.","It could not be written. The profile is back as it was.","No se pudo escribir. El perfil volvió a como estaba.");
    change_={};Load(false);
  }
  rex::ui::ImGuiDrawer* drawer_=nullptr;
  Say say_;
  std::filesystem::path library_;
  std::future<std::pair<std::string,bool>> sharing_;std::vector<share::Paint> kept_;std::string kept_boat_;double kept_next_=0;std::array<char,64> keep_name_{};bool send_images_=true,send_name_=false;
  std::string where_,boat_,skin_,said_,player_;
  std::string game_seen_,mods_seen_,profile_seen_;  // written by the worker, read after it is done
  bool playing_=false,said_bad_=false,ask_=false,working_=false,whole_=false;
  std::atomic<bool> worker_done_=false;
  std::thread worker_;
  desk::Profile profile_,next_;
  desk::Pending change_;
  BoatPainter painter_;
  int page_=0,tool_=0,balance_=0;
  float yaw_=35;
  std::array<char,96> name_{};
};
