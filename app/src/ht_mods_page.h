// The boats of the launcher: the ones installed, the ones of the site and the screen that corrects one of them.
// Part of ht_setup_wizard.cpp, which includes it after its helpers (S, TR, BeginCard...): no includes here.
// Everything slow runs on one worker; the window only draws what is ready.

// Files the system hands over: dragged on the window or chosen in its dialog. They come on any thread.
struct GivenFiles {
  std::mutex mutex;
  std::vector<std::filesystem::path> paths;
  static GivenFiles& Get(){static GivenFiles g;return g;}
  void Add(const char* path){std::lock_guard lock(mutex);if(path&&*path&&paths.size()<64)paths.push_back(rex::to_path(path));}
  std::vector<std::filesystem::path> Take(){std::lock_guard lock(mutex);return std::exchange(paths,{});}
  static bool SDLCALL Watch(void*,SDL_Event* event){if(event->type==SDL_EVENT_DROP_FILE)Get().Add(event->drop.data);return true;}
  static void SDLCALL Chosen(void*,const char* const* files,int){for(;files&&*files;++files)Get().Add(*files);}
};
// Pictures decoded away from the window and kept as textures.
inline std::mutex& PackBusy(){static std::mutex busy;return busy;}  // this page and the save editor read the packs in threads of their own
class PictureShelf {
 public:
  using Load=std::function<std::optional<texture::Image>()>;
  ~PictureShelf(){{std::lock_guard lock(mutex_);stop_=true;wake_.notify_one();}if(worker_.joinable())worker_.join();}
  // The texture, or null while it is being read or when there is none.
  rex::ui::ImmediateTexture* Get(rex::ui::ImGuiDrawer* drawer,const std::string& key,const Load& load){
    auto [it,fresh]=shown_.try_emplace(key);
    if(fresh){
      std::lock_guard lock(mutex_);
      wanted_.push_back({key,load});
      if(!worker_.joinable())worker_=std::thread([this]{Loop();});
      wake_.notify_one();
    }
    std::vector<std::pair<std::string,texture::Image>> done;
    {std::lock_guard lock(mutex_);done.swap(done_);}
    for(auto& [name,image]:done)if(image.width)shown_[name]=drawer->CreateTextureRGBA(image.width,image.height,reinterpret_cast<const uint8_t*>(image.pixels.data()));
    return shown_[key].get();
  }
  void Forget(const std::string& start){for(auto it=shown_.begin();it!=shown_.end();)if(it->first.starts_with(start))it=shown_.erase(it);else ++it;}
 private:
  void Loop(){
    for(;;){
      std::pair<std::string,Load> one;
      {std::unique_lock lock(mutex_);wake_.wait(lock,[&]{return stop_||!wanted_.empty();});if(stop_)return;one=std::move(wanted_.front());wanted_.pop_front();}
      texture::Image image;
      try{if(auto i=one.second())image=std::move(*i);}catch(const std::exception&){}
      while(image.width>960)image=texture::Half(image);
      std::lock_guard lock(mutex_);done_.push_back({std::move(one.first),std::move(image)});
    }
  }
  std::map<std::string,std::unique_ptr<rex::ui::ImmediateTexture>> shown_;
  std::mutex mutex_;std::condition_variable wake_;
  std::deque<std::pair<std::string,Load>> wanted_;
  std::vector<std::pair<std::string,texture::Image>> done_;
  bool stop_=false;
  std::thread worker_;
};

class ModsPages {
 public:
  ~ModsPages(){
    SDL_RemoveEventWatch(GivenFiles::Watch,nullptr);
    {std::lock_guard lock(mutex_);stop_=true;cancel_=true;jobs_.clear();wake_.notify_one();}
    if(worker_.joinable())worker_.join();
  }
  // Every frame, before the page: the folder of the program and of the game may have changed.
  void Follow(rex::ui::ImGuiDrawer* drawer,const std::filesystem::path& program,const std::filesystem::path& library){
    drawer_=drawer;
    if(!watching_){watching_=true;SDL_AddEventWatch(GivenFiles::Watch,nullptr);if(const char* zip=std::getenv("HT_TEST_MOD_ZIP"))GivenFiles::Get().Add(zip);}
    if(library!=library_||!open_){
      open_=true;{std::lock_guard lock(mutex_);library_=library;}
      store_.Open(mods::FolderOf(library,program),SettingsDirectory()/"mods",&pack::Files(),mods::Decoded);
      catalog_.Open(SettingsDirectory()/"mods",REXCVAR_GET(ht_mod_catalog));
      catalog_.Refresh();
      account_.Open(SettingsDirectory()/"mods",catalog_.Origin());
      Add(TR("Conferindo os barcos...","Checking the boats...","Revisando los barcos..."),[library]{std::lock_guard one(PackBusy());pack::Files().Open(GameDirectory(library)/"Base.apf",dlc::Folder(UserDataRoot(library))/"Pack01.apf");return std::string();});
    }
    if(voted_!=account_.Voted()&&catalog_.State()!=mods::Network::kAsking){voted_=account_.Voted();catalog_.Refresh();}  // the average and the order changed
    const double now=ImGui::GetTime();
    if(now>next_look_){  // a ZIP copied by hand, or taken away
      next_look_=now+2;
      const auto seen=Seen();
      if(seen!=seen_){seen_=seen;if(!Busy())Add(TR("Conferindo os barcos...","Checking the boats...","Revisando los barcos..."),[]{return std::string();});}
    }
    if(!Busy()){
      auto given=GivenFiles::Get().Take();
      for(const auto& file:given)InstallFile(file);
    }
    {std::optional<mods::Item> seen;{std::lock_guard lock(mutex_);seen=std::exchange(peek_,std::nullopt);}if(seen){See(*seen);passing_=seen->from;}}
    if(const char* id=std::getenv("HT_LAUNCHER_MOD");id&&!test_done_&&!Busy())for(const auto& i:Items())if(i.about.id==id){test_done_=true;Configure(i);}  // screenshots only
  }
  bool Busy(){std::lock_guard lock(mutex_);return busy_||!jobs_.empty();}
  bool Configuring()const{return configuring_;}
  const char* Title()const{return looking_?TR("Ver em 3D","See in 3D","Ver en 3D"):TR("Corrigir o barco","Correct the boat","Corregir el barco");}
  int Go(){return std::exchange(go_,-1);}  // another sub-page asked for
  size_t Updates(){size_t n=0;for(const auto& i:Items())if(const auto* o=OfferOf(i.about.id);o&&Newer(*o,i))++n;return n;}

  // Three columns: the boats, the one picked, and what can be done with it.
  void Installed(bool game_ready){
    if(!game_ready){Muted(mods::Reason("no-game",g_ui_lang).c_str());return;}
    const auto items=Items();
    if(gone_turn_!=store_.Turn()&&!Busy()){gone_turn_=store_.Turn();gone_=store_.Gone();}
    const mods::Item* on=nullptr;
    for(const auto& i:items)if(i.file==chosen_)on=&i;
    if(!on&&!items.empty())on=&items.front();
    BeginColumn("mod_list",ImVec2(S(136+16+10),0));
    for(const auto& i:items){
      ImGui::PushID(i.file.c_str());
      const bool bad=i.state==mods::State::kError,off=i.state==mods::State::kOff||i.state==mods::State::kOther;
      if(BoatCard("boat",Photo(i),i.about.name,&i==on,bad?TR("erro","error","error"):off?TR("desligado","off","apagado"):i.state==mods::State::kReview?TR("revisar","check","revisar"):nullptr,ImGui::GetColorU32(bad||!off?kWarn:kMuted)))chosen_=i.file;
      ImGui::PopID();
    }
    ImGui::BeginDisabled(Busy());
    if(BoatCard("add",nullptr,TR("Instalar ZIP...","Install ZIP...","Instalar ZIP..."),false,nullptr,0,true)){
      static const SDL_DialogFileFilter kZip[]={{"ZIP","zip"}};
      SDL_ShowOpenFileDialog(GivenFiles::Chosen,nullptr,nullptr,kZip,1,nullptr,true);
    }
    ImGui::EndDisabled();
    EndColumn();
    const float right=S((g_narrow?240:270)+16),gap=S(g_narrow?0:8);
    ImGui::SameLine(0,gap);
    BeginColumn("mod_view",ImVec2(std::max(S(200),ImGui::GetContentRegionAvail().x-(on?right+gap:0)),0));
    News();Messages();
    if(on){
      PushName();ImGui::TextUnformatted(lv::Shorten(on->about.name,ImGui::GetContentRegionAvail().x).c_str());ImGui::PopFont();
      auto* picture=Photo(*on);
      const float w=ImGui::GetContentRegionAvail().x,h=std::max(S(150),std::min(w*.52f,ImGui::GetContentRegionAvail().y-S(120)));
      Stage(picture,ImVec2(w,h),picture&&picture->width<=480);
      ImGui::Dummy(ImVec2(w,h));
    }else if(!Busy()){
      CardTitle(TR("Nenhum barco instalado","No boat installed","Ningún barco instalado"),
        TR("Pegue barcos prontos na aba Descobrir ou arraste um ZIP para esta janela.","Get ready boats in the Discover tab or drag a ZIP onto this window.","Consigue barcos listos en la pestaña Descubrir o arrastra un ZIP a esta ventana."));
      if(StyledButton(TR("Ver barcos do site###see_site","See the boats of the site###see_site","Ver barcos del sitio###see_site"),ImVec2(0,S(kButtonH)),true))go_=1;
      ImGui::Dummy(ImVec2(1,S(8)));
    }
    {ButtonFlow flow;
     if(flow.Button(TR("Abrir pasta MODS###mod_folder","Open MODS folder###mod_folder","Abrir carpeta MODS###mod_folder"),false)){if(const auto why=store_.Prepare();why.empty())OpenFolder(store_.Folder());else{std::lock_guard lock(mutex_);told_=why;told_what_.clear();}}
     if(!catalog_.Origin().empty()&&flow.Button(TR("Enviar barco###mod_send","Send a boat###mod_send","Enviar barco###mod_send"),false))SDL_OpenURL(catalog_.Origin().c_str());}
    Muted(TR("Você também pode arrastar o ZIP de um barco ou de uma pintura para esta janela ou copiá-lo para a pasta MODS.","You can also drag the ZIP of a boat or a paint onto this window or copy it to the MODS folder.","También puedes arrastrar el ZIP de un barco o de una pintura a esta ventana o copiarlo en la carpeta MODS."));
    if(!gone_.empty()){
      ImGui::Dummy(ImVec2(1,S(6)));
      CardTitle(TR("Removidos","Removed","Quitados"),TR("Pintura, melhorias e ajustes continuam guardados. O ZIP foi apagado.","Paint, upgrades and settings are still kept. The ZIP was deleted.","La pintura, las mejoras y los ajustes siguen guardados. El ZIP se borró."));
      for(const auto& [boat,about]:gone_){
        ImGui::PushID(boat.c_str());
        const auto* o=OfferOf(about.id);
        const bool site=o&&o->fresh&&o->Whole(),kept=store_.HasOld(boat);
        ImGui::AlignTextToFramePadding();ImGui::TextUnformatted((about.name+"  "+about.version).c_str());
        ImGui::BeginDisabled(Busy()||(!site&&!kept));
        if(StyledButton(TR("Baixar de novo###back","Download again###back","Descargar de nuevo###back"),ImVec2(0,S(34)),false)){if(site)InstallOffer(*o);else Back(boat,about.name);}
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(Busy());
        if(StyledButton(TR("Apagar tudo...###wipe","Delete all...###wipe","Borrar todo...###wipe"),ImVec2(0,S(34)),false))ImGui::OpenPopup("###wipe_mod");
        ImGui::EndDisabled();
        if(!site&&!kept)Muted(TR("Não está no site agora. Para voltar, instale o ZIP dele.","Not on the site now. To bring it back, install its ZIP.","No está en el sitio ahora. Para que vuelva, instala su ZIP."));
        ImGui::SetNextWindowSize(ImVec2(std::min(S(520),ImGui::GetIO().DisplaySize.x-S(40)),0));
        if(BeginModal(TR("Apagar tudo###wipe_mod","Delete all###wipe_mod","Borrar todo###wipe_mod"),nullptr,ImGuiWindowFlags_NoResize)){
          CloseOnBack();
          ImGui::TextWrapped("%s",about.name.c_str());
          Muted(TR("Pintura, melhorias, ajustes e estatísticas não voltam, nem os créditos gastos nele.","Paint, upgrades, settings and statistics do not come back, nor the credits spent on it.","La pintura, las mejoras, los ajustes y las estadísticas no vuelven, ni los créditos gastados."));
          ImGui::Spacing();
          if(StyledButton(TR("Apagar tudo###yes_wipe","Delete all###yes_wipe","Borrar todo###yes_wipe"),ImVec2(0,S(kButtonH)),true)){Add(about.name,[this,b=boat,id=about.id]{const auto why=store_.Forget(b,id);Forget();return why;});ImGui::CloseCurrentPopup();}
          ImGui::SameLine();
          if(StyledButton(TR("Manter###no_wipe","Keep###no_wipe","Conservar###no_wipe"),ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();
          ImGui::EndPopup();
        }
        ImGui::PopID();
      }
    }
    EndColumn();
    if(!on)return;
    ImGui::SameLine(0,gap);
    FromList();BeginColumn("mod_actions");ImGui::PushID(on->file.c_str());Actions(*on);ImGui::PopID();EndColumn();
  }
  void Discover(bool game_ready){
    Header();
    const auto state=catalog_.State();
    const auto offers=Offers();
    if(state==mods::Network::kAsking&&offers.empty())Muted(TR("Procurando barcos no site...","Looking for boats on the site...","Buscando barcos en el sitio..."));
    if(state==mods::Network::kOffline)Colored(kWarn,offers.empty()?TR("Sem conexão com o site. Os barcos instalados continuam funcionando.","No connection to the site. The installed boats keep working.","Sin conexión con el sitio. Los barcos instalados siguen funcionando."):
      TR("Sem conexão com o site. Esta é a última lista completa; para instalar, tente de novo com internet.","No connection to the site. This is the last whole list; to install, try again online.","Sin conexión con el sitio. Esta es la última lista completa; para instalar, inténtalo con internet."));
    if(state==mods::Network::kPartial)Colored(kWarn,TR("O site mandou só uma parte da lista. Os barcos que faltam podem ser vistos, mas não instalados agora.","The site sent only part of the list. The missing boats can be seen but not installed now.","El sitio envió solo una parte de la lista. Los barcos que faltan se pueden ver, pero no instalar ahora."));
    if(!game_ready)Colored(kWarn,mods::Reason("no-game",g_ui_lang).c_str());
    if(!offers.empty())Muted(best_?TR("As melhores notas aparecem primeiro. Cada barco tem 60 dias para receber 10 avaliações e ficar no site.","The best rated come first. Each boat has 60 days to get 10 ratings and stay on the site.","Las mejores notas aparecen primero. Cada barco tiene 60 días para recibir 10 valoraciones y quedarse en el sitio."):
      TR("Os mais baixados aparecem primeiro. Cada barco tem 60 dias para receber 10 avaliações e ficar no site.","The most downloaded come first. Each boat has 60 days to get 10 ratings and stay on the site.","Los más descargados aparecen primero. Cada barco tiene 60 días para recibir 10 valoraciones y quedarse en el sitio."));
    size_t shown=0;
    for(const auto& o:offers){
      if(!Matches(o))continue;
      ++shown;Row(o,game_ready);
    }
    if(!shown&&!offers.empty())Muted(TR("Nenhum barco com esse filtro.","No boat with this filter.","Ningún barco con ese filtro."));
  }
  void Modals(){
    RemoveModal();ModelModal();JoinModal();PaintModal();LinkModal();
  }

  // ---- Correcting a boat ----
  void Configure(const mods::Item& item){
    configuring_=true;item_=item;
    plan_=item.about.plan;plan_.id=item.about.id;
    mods::Correct(store_.Fix(item.boat),plan_);
    saved_=plan_;undo_.clear();jet_=-1;adding_=false;turbo_={};open_part_=0;
    look_={};look_.yaw=145;look_.away=.74f;
    bench_.Open(&store_,item_,plan_);
  }
  void See(const mods::Item& item){Leave();Configure(item);looking_=true;look_.grid=false;}  // only to look, with and without the turbo
  // A boat of the site to look at: its ZIP is a passing file, deleted once the boat is in memory.
  void Peek(const mods::Offer& offer){
    Add(std::string(TR("Baixando ","Downloading ","Descargando "))+offer.name,[this,offer]{
      std::filesystem::path zip;
      const auto why=Bring(offer,zip);
      if(!why.empty()){std::error_code ec;if(!zip.empty())std::filesystem::remove(zip,ec);return why;}
      auto item=store_.See(zip);
      std::lock_guard lock(mutex_);peek_=std::move(item);
      return std::string();
    });
  }
  void Leave(){configuring_=looking_=false;bench_.Close();view_.reset();view_turn_=0;DropPassing();}
  void DropPassing(){std::error_code ec;if(!passing_.empty())std::filesystem::remove(std::exchange(passing_,{}),ec);}
  void Workshop(){
    const auto report=bench_.About();
    const auto picture=bench_.Now();
    if(const auto t=bench_.Touched();t&&adding_){
      adding_=false;
      if(t->hit){Own(report);if(plan_.jets.size()<8){Change();auto n=t->nozzle;plan_.jets.push_back(n);jet_=int(plan_.jets.size())-1;Push();}}
    }
    if(looking_){
      if(picture||!bench_.Error().empty())DropPassing();
      const mods::Vec size=report.high-report.low;
      CardTitle(item_.about.name.c_str(),picture?(mods::ShapeName(report.shape,g_ui_lang)+"  -  "+Metres(size.y)+" x "+Metres(size.x)+" m  -  "+Nozzles(int(report.jets.size()))).c_str():nullptr);
      ButtonFlow out;
      if(out.Button(TR("Voltar###leave_mod","Back###leave_mod","Volver###leave_mod"),false)){Leave();return;}
      View(report,picture);
      return;
    }
    // Title and the two ways out.
    const bool changed=mods::Text(plan_)!=mods::Text(saved_);
    CardTitle(item_.about.name.c_str(),TR("Arraste para girar, use a roda para aproximar. Corrija só o que estiver errado.","Drag to turn, use the wheel to come closer. Correct only what is wrong.","Arrastra para girar, usa la rueda para acercar. Corrige solo lo que esté mal."));
    ButtonFlow top;
    ImGui::BeginDisabled(!changed||Busy()||bench_.Behind()||!bench_.Error().empty());
    if(top.Button(TR("Salvar###save_mod","Save###save_mod","Guardar###save_mod"),true))Save();
    ImGui::EndDisabled();
    ImGui::BeginDisabled(undo_.empty());
    if(top.Button(TR("Desfazer###undo_mod","Undo###undo_mod","Deshacer###undo_mod"),false)){plan_=undo_.back();undo_.pop_back();jet_=-1;Push();}
    ImGui::EndDisabled();
    ImGui::BeginDisabled(mods::Text(plan_)==mods::Text(Clean()));
    if(top.Button(TR("Restaurar detecção###auto_mod","Restore detection###auto_mod","Restaurar detección###auto_mod"),false)){Change();plan_=Clean();jet_=-1;Push();}
    ImGui::EndDisabled();
    if(top.Button(changed?TR("Sair sem salvar###leave_mod","Leave without saving###leave_mod","Salir sin guardar###leave_mod"):TR("Voltar###leave_mod","Back###leave_mod","Volver###leave_mod"),false)){Leave();return;}
    if(ImGui::BeginTable("Workshop",2,ImGuiTableFlags_SizingStretchProp)){
      ImGui::TableSetupColumn("view",ImGuiTableColumnFlags_WidthStretch,.58f);ImGui::TableSetupColumn("tools",ImGuiTableColumnFlags_WidthStretch,.42f);
      ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
      View(report,picture);
      ImGui::TableSetColumnIndex(1);
      BeginColumn("mod_tools_column",ImVec2(0,std::max(S(160),Room()-S(8))));  // a long list turns here, not the page
      Tools(report);
      EndColumn();
      ImGui::EndTable();
    }
  }

 private:
  struct Job{std::string label;std::function<std::string()> work;};
  // ---- Work ----
  void Add(std::string label,std::function<std::string()> work){
    std::lock_guard lock(mutex_);
    jobs_.push_back({std::move(label),std::move(work)});
    if(!worker_.joinable())worker_=std::thread([this]{Loop();});
    wake_.notify_one();
  }
  void Loop(){
    for(;;){
      Job job;
      {std::unique_lock lock(mutex_);wake_.wait(lock,[&]{return stop_||!jobs_.empty();});if(stop_)return;job=std::move(jobs_.front());jobs_.pop_front();busy_=true;cancel_=false;label_=job.label;part_=-1;}
      std::string problem;
      try{problem=job.work();std::lock_guard one(PackBusy());store_.Scan({},&cancel_);}catch(const std::exception& error){REXLOG_ERROR("[ht-mods] {}",error.what());if(problem.empty())problem="folder-write";}
      if(!problem.empty())REXLOG_WARN("[ht-mods] {} {}",job.label,problem);
      std::lock_guard lock(mutex_);busy_=false;label_.clear();
      if(!problem.empty()&&problem!="stopped"){told_=problem;told_what_=job.label;}
    }
  }
  std::vector<mods::Item> Items(){if(items_turn_!=store_.Turn()){items_turn_=store_.Turn();items_=store_.Items();std::ranges::stable_partition(items_,[](const mods::Item& i){return !i.error.empty();});}return items_;}
  const std::vector<mods::Offer>& Offers(){if(offers_turn_!=catalog_.Turn()){offers_turn_=catalog_.Turn();offers_=catalog_.Offers();if(catalog_.State()==mods::Network::kWhole)mods::News().Look(offers_);mods::Order(offers_,best_);covers_turn_=offers_turn_;}return offers_;}
  const mods::Offer* OfferOf(const std::string& id){for(const auto& o:Offers())if(o.id==id)return &o;return nullptr;}
  static bool Newer(const mods::Offer& o,const mods::Item& i){return o.fresh&&o.Whole()&&i.error.empty()&&mods::Compare(o.version,i.about.version)>0;}
  std::string Seen(){
    std::string out;std::error_code ec;int left=512;
    for(std::filesystem::directory_iterator it(store_.Folder(),ec),end;!ec&&it!=end&&left--;it.increment(ec)){
      std::error_code each;
      out+=U8(it->path().filename())+"|"+std::to_string(it->file_size(each))+"|"+std::to_string((long long)(it->last_write_time(each).time_since_epoch().count()))+"\n";
    }
    return out;
  }
  void InstallFile(const std::filesystem::path& file){
    Add(std::string(TR("Conferindo ","Checking ","Revisando "))+U8(file.filename()),[this,file]{
      const auto kind=mods::detail::Small(U8(file.extension()));
      if(kind==".zip")if(auto o=share::Open(file);o.one){  // a paint, not a boat: it is shown before it goes in
        if(!o.error.empty())return o.error;
        if(!mode::Reworked())return std::string("paint-mode");  // the garage, and what is painted in it, is of the Reworked mode
        bool here=false;
        {std::lock_guard one(PackBusy());for(const auto& b:pack::Boats(pack::Files()))here|=b.id==o.paint.boat;}
        std::lock_guard lock(mutex_);received_.push_back({std::move(o),here});return std::string();
      }
      if(kind!=".zip")return std::string(kind==".blend"?"zip-blend":"zip-no-model");
      const auto look=mods::Look(file,"");
      if(look.error=="zip-many")return CopyIn(file);  // the player picks the model once it is there
      std::string id;const auto why=store_.Install(file,"",&id);
      if(why.empty())Said(look.name);
      return why;
    });
  }
  std::string CopyIn(const std::filesystem::path& file){
    if(const auto why=store_.Prepare();!why.empty())return why;
    std::error_code ec;std::filesystem::copy_file(file,store_.Folder()/file.filename(),std::filesystem::copy_options::skip_existing,ec);
    return ec?"folder-write":"";
  }
  void Said(const std::string& name){std::lock_guard lock(mutex_);done_name_=name;done_paint_=false;told_.clear();}
  std::string Bring(const mods::Offer& offer,std::filesystem::path& zip){
    auto why=catalog_.Download(offer,zip,[&](uint64_t done){std::lock_guard lock(mutex_);part_=float(double(done)/double(offer.bytes));return !cancel_;});
    std::lock_guard lock(mutex_);part_=-1;
    return why;
  }
  void InstallOffer(const mods::Offer& offer){
    Add(std::string(TR("Baixando ","Downloading ","Descargando "))+offer.name,[this,offer]{
      std::filesystem::path zip;
      auto why=store_.Room(offer.id); // before the download
      if(why.empty())why=Bring(offer,zip);
      if(why.empty())why=store_.Install(zip,offer.id,nullptr,offer.version);
      std::error_code ec;if(!zip.empty())std::filesystem::remove(zip,ec);
      if(why.empty())Said(offer.name);
      return why;
    });
  }
  void Forget(){std::filesystem::path library;{std::lock_guard lock(mutex_);library=library_;}if(!instance::Running(OriginalUserDataRoot(library)))mods::ForgetBoats(reworked_profile::Folder(library),OriginalUserDataRoot(library),SettingsDirectory()/"mods");}  // else the game does it, the next time it opens
  void Back(const std::string& boat,const std::string& name){Add(name,[this,boat,name]{const auto why=store_.Back(boat);if(why.empty())Said(name);return why;});}

  // ---- Pieces of the pages ----
  void Header(){
    ButtonFlow flow;
    ImGui::BeginDisabled(catalog_.State()==mods::Network::kAsking);
    if(flow.Button(catalog_.State()==mods::Network::kAsking?TR("Procurando...###mod_refresh","Looking...###mod_refresh","Buscando...###mod_refresh"):TR("Procurar de novo###mod_refresh","Look again###mod_refresh","Buscar de nuevo###mod_refresh"),false)){catalog_.Refresh();account_.Refresh();shelf_.Forget("site ");}
    ImGui::EndDisabled();
    if(!catalog_.Origin().empty()){
      if(flow.Button(TR("Enviar barco###mod_send","Send a boat###mod_send","Enviar barco###mod_send"),false))SDL_OpenURL(catalog_.Origin().c_str());
      if(account_.Linked()){if(flow.Button(TR("Desligar conta###mod_leave","Unlink account###mod_leave","Desvincular cuenta###mod_leave"),false))account_.Leave();}
      else if(flow.Button(TR("Ligar conta do site###mod_link","Link account of the site###mod_link","Vincular cuenta del sitio###mod_link"),false))AskLink();
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##mod_search",TR("Procurar por nome, autor ou casco","Search by name, author or hull","Buscar por nombre, autor o casco"),search_.data(),search_.size());
    // Only the categories that have a boat.
    const auto offers=Offers();
    const auto has=[&](int k){return std::any_of(offers.begin(),offers.end(),[k](const mods::Offer& o){return o.category==k;});};
    if(category_>=0&&!offers.empty()&&!has(category_))category_=-1;
    const char* all=TR("Todas as categorias","All categories","Todas las categorías");
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(TR("Categoria","Category","Categoría"));ImGui::SameLine();ImGui::SetNextItemWidth(S(240));
    if(ImGui::BeginCombo("##mod_category",category_<0?all:Say(mods::kCategories[category_].name,g_ui_lang))){
      if(ImGui::Selectable(all,category_<0))category_=-1;
      for(int k=0;k<mods::kCategoryCount;++k)if(has(k)&&ImGui::Selectable(Say(mods::kCategories[k].name,g_ui_lang),category_==k))category_=k;
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    if(ImGui::Checkbox(TR("Mais bem avaliados primeiro###mod_best","Best rated first###mod_best","Mejor valorados primero###mod_best"),&best_)){Offers();mods::Order(offers_,best_);}
    if(account_.Linked())Muted((TR("Conta do site: ","Account of the site: ","Cuenta del sitio: ")+account_.Name()).c_str());
    if(!linking_&&account_.Problem()!=mods::Account::Trouble::kNone)Colored(kWarn,LinkTrouble());
    News();Messages();
  }
  // What is being done, and how the last one ended.
  void Messages(){
    std::string label,told,what,done;float part;bool busy,paint;
    {std::lock_guard lock(mutex_);label=label_;told=told_;what=told_what_;done=done_name_;paint=done_paint_;part=part_;busy=busy_;}
    if(busy){
      ImGui::TextUnformatted(label.c_str());
      if(part>=0){
        ImGui::ProgressBar(part,ImVec2(std::max(S(120),ImGui::GetContentRegionAvail().x-S(130)),S(24)));ImGui::SameLine();
        if(StyledButton(TR("Cancelar###mod_cancel","Cancel###mod_cancel","Cancelar###mod_cancel"),ImVec2(-1,S(28)),false))cancel_=true;
      }
    }else if(!told.empty())Colored(kWarn,((what.empty()||told=="mod-full"?"":what+": ")+mods::Reason(told,g_ui_lang)).c_str());
    else if(!done.empty()&&paint)Colored(kGreen,(done+TR(" foi guardada. Use na garagem do barco, em Minhas pinturas."," was kept. Use it in the garage of the boat, in My paints."," se guardó. Úsala en el garaje del barco, en Mis pinturas.")).c_str());
    else if(!done.empty())Colored(kGreen,(done+TR(" está pronto. Ele aparece na seleção de barcos do jogo."," is ready. It is in the boat selection of the game."," está listo. Aparece en la selección de barcos del juego.")).c_str());
  }
  // A picture of 16:9 at the left; the rest goes at its right. Returns its height.
  float Picture(rex::ui::ImmediateTexture* t){
    const ImVec2 size(S(176),S(99)),at=ImGui::GetCursorScreenPos();
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 to(at.x+size.x,at.y+size.y);
    draw->AddRectFilled(at,to,IM_COL32(10,26,44,255),S(6));
    if(t){
      const float have=float(t->width)/float(t->height),want=size.x/size.y;
      const float cut=have>want?(1-want/have)/2:0,trim=have<want?(1-have/want)/2:0;
      draw->AddImageRounded(reinterpret_cast<ImTextureID>(t),at,to,ImVec2(cut,trim),ImVec2(1-cut,1-trim),IM_COL32_WHITE,S(6));
    }else lv::DrawIcon(draw,lv::Icon::Mods,ImVec2((at.x+to.x)/2,(at.y+to.y)/2),S(16),IM_COL32(110,160,200,160));
    ImGui::Dummy(size);
    return size.y;
  }
  static std::string Metres(double v){char b[32];std::snprintf(b,sizeof b,"%.1f",v);std::string t=b;if(g_ui_lang!=1)for(auto& c:t)if(c=='.')c=',';return t;}
  static std::string Size(uint64_t bytes){char b[32];std::snprintf(b,sizeof b,"%.1f MB",double(bytes)/1048576);std::string t=b;if(g_ui_lang!=1)for(auto& c:t)if(c=='.')c=',';return t;}
  static std::string Nozzles(int n){return std::to_string(n)+(n==1?TR(" bocal de turbo"," turbo nozzle"," boquilla de turbo"):TR(" bocais de turbo"," turbo nozzles"," boquillas de turbo"));}
  template<class F> void Card(const std::string& id,rex::ui::ImmediateTexture* picture,F body){
    ImGui::PushID(id.c_str());
    BeginCard("mod",ImVec2(0,0));
    if(ImGui::BeginTable("row",2,ImGuiTableFlags_SizingFixedFit)){
      ImGui::TableSetupColumn("p",ImGuiTableColumnFlags_WidthFixed,S(182));ImGui::TableSetupColumn("t",ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);Picture(picture);
      ImGui::TableSetColumnIndex(1);body();
      ImGui::EndTable();
    }
    EndCard();
    ImGui::PopID();
  }
  // The boat cut out over the scene when the game can open it, its photo otherwise.
  rex::ui::ImmediateTexture* Photo(const mods::Item& i){
    if(i.build.empty())return nullptr;
    const bool ready=i.state==mods::State::kReady||i.state==mods::State::kReview;
    return shelf_.Get(drawer_,(ready?"cut ":"mine ")+i.build,[this,i,ready]()->std::optional<texture::Image>{
      if(ready){
        std::lock_guard one(PackBusy());
        const auto listed=[&]{return std::ranges::any_of(pack::Boats(pack::Files()),[&](const auto& b){return b.id==i.boat;});};
        if(!listed()&&HtStartMods){HtStartMods(rex::filesystem::GetExecutableFolder(),SettingsDirectory()/"mods");paint::Forget();}  // built after the files were opened
        if(const auto boat=listed()?paint::Open(i.boat):nullptr)for(const auto& b:pack::Boats(pack::Files()))
          if(b.id==i.boat&&!b.skins.empty())if(auto shot=paint::Shown(*boat,b.skins[0].diffuse,paint::Design{},35,960,540);shot.width)return shot;
      }
      auto r=store_.Boat(i,false);return r?std::optional(std::move(r->photo)):std::nullopt;});
  }
  // The five bars, as many in a line as fit.
  static void Bars(const std::array<int,5>& bars){
    PushSize(kFontSmall);
    float word=0;
    for(int k=0;k<5;++k)word=std::max(word,ImGui::CalcTextSize(mods::BarName(k,g_ui_lang)).x+S(12));
    const float step=S(10),wide=word+step*10+S(20),high=ImGui::GetTextLineHeightWithSpacing(),room=ImGui::GetContentRegionAvail().x;
    const int across=std::clamp(int((room+S(20))/wide),1,5);
    const auto from=ImGui::GetCursorScreenPos();
    for(int k=0;k<5;++k){
      const ImVec2 at(from.x+wide*float(k%across),from.y+high*float(k/across));
      ImGui::SetCursorScreenPos(at);
      ImGui::TextUnformatted(mods::BarName(k,g_ui_lang));
      mods::DrawBar(ImGui::GetWindowDrawList(),ImVec2(at.x+word,at.y+(ImGui::GetFontSize()-S(9))/2+S(1)),step,S(9),bars[size_t(k)]);
    }
    ImGui::PopFont();
  }
  void Actions(const mods::Item& i){
    const auto* offer=i.about.declared?OfferOf(i.about.id):nullptr;
    using mods::State;
    switch(i.state){
      case State::kReady:{const ImVec2 p=ImGui::GetCursorScreenPos();FilledCheck(ImGui::GetWindowDrawList(),ImVec2(p.x+S(9),p.y+ImGui::GetFontSize()/2+S(1)),S(9));}ImGui::Indent(S(26));Colored(kGreen,i.corrected?TR("Pronto, com as suas correções","Ready, with your corrections","Listo, con tus correcciones"):TR("Pronto","Ready","Listo"));ImGui::Unindent(S(26));break;
      case State::kReview:Colored(kWarn,TR("Revisar propulsores. O barco funciona; confira os bocais em Configurar.","Review the thrusters. The boat works; check the nozzles in Set up.","Revisar propulsores. El barco funciona; revisa las boquillas en Configurar."));break;
      case State::kOff:Colored(kMuted,TR("Desativado","Turned off","Desactivado"));break;
      case State::kOther:Colored(kMuted,TR("Outra versão deste barco está em uso","Another version of this boat is in use","Otra versión de este barco está en uso"));break;
      default:Colored(theme::kError,mods::Reason(i.error,g_ui_lang).c_str());
    }
    PushSize(kFontSmall);
    const auto line=[](const std::string& t){if(!t.empty()){ImGui::PushStyleColor(ImGuiCol_Text,kMuted);ImGui::TextWrapped("%s",t.c_str());ImGui::PopStyleColor();}};
    if(i.error.empty())line(TR("Versão ","Version ","Versión ")+i.about.version);
    line(i.about.author);
    if(i.error.empty()&&i.size.y>0){line(mods::ShapeName(i.shape,g_ui_lang));line(Metres(i.size.y)+" x "+Metres(i.size.x)+" m");line(Nozzles(i.jets));if(i.looks.size()>1)line(mods::SkinsLine(int(i.looks.size()),i.about.paid,mods::Tiers(i.wears),g_ui_lang));}
    ImGui::PopFont();if(i.error.empty())Bars(mods::Strength(i.about.plan.specs,i.shape));PushSize(kFontSmall);
    line(offer?TR("Do site","From the site","Del sitio"):i.file);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1,S(6)));
    if(i.state==State::kReady||i.state==State::kReview)for(const auto& n:i.notes)if(!n.starts_with("paint-"))Muted(mods::Reason(n,g_ui_lang).c_str());
    // One under the other, the whole width.
    struct{bool Button(const char* label,bool primary){return StyledButton(label,ImVec2(-1,S(44)),primary);}} flow;
    ImGui::BeginDisabled(Busy());
    if(offer&&Newer(*offer,i)){if(flow.Button((std::string(TR("Atualizar para ","Update to ","Actualizar a "))+offer->version+"###update").c_str(),true))InstallOffer(*offer);}
    if(i.error=="zip-many"&&flow.Button(TR("Escolher modelo...###models","Choose the model...###models","Elegir modelo...###models"),true)){models_=i;open_models_=true;}
    if(!i.about.declared&&(i.state==State::kReady||i.state==State::kReview)){
      if(i.about.id!=mods::Store::OwnId(i.about)){if(flow.Button(TR("Separar###split","Make it a boat apart###split","Separar###split"),false)){const auto a=i.about;Add(a.name,[this,a]{store_.Join(a,mods::Store::OwnId(a));return std::string();});}}
      else if(flow.Button(TR("É versão nova de...###join","It is a new version of...###join","Es versión nueva de...###join"),false)){joining_=i;open_join_=true;}
    }
    if(i.state==State::kOther&&flow.Button(TR("Usar esta versão###use","Use this version###use","Usar esta versión###use"),false)){const auto id=i.about.id,sha=i.about.sha;Add(i.about.name,[this,id,sha]{store_.Pick(id,sha);return std::string();});}
    if((i.state==State::kReady||i.state==State::kReview)&&flow.Button(TR("Configurar###setup","Set up###setup","Configurar###setup"),!(offer&&Newer(*offer,i))))Configure(i);
    if(i.state==State::kReady||i.state==State::kReview||i.state==State::kOff){
      if(flow.Button(TR("Ver em 3D###see","See in 3D###see","Ver en 3D###see"),false))See(i);
      const bool off=i.state==State::kOff;const auto id=i.about.id;
      if(flow.Button(off?TR("Ativar###toggle","Turn on###toggle","Activar###toggle"):TR("Desativar###toggle","Turn off###toggle","Desactivar###toggle"),false))Add(i.about.name,[this,id,off]{store_.SetOff(id,!off);return std::string();});
    }
    if(i.old&&i.error.empty()&&flow.Button(TR("Versão anterior###old","Previous version###old","Versión anterior###old"),false))Back(i.boat,i.about.name);
    if(flow.Button(TR("Remover...###remove","Remove...###remove","Quitar...###remove"),false)){removing_=i;open_remove_=true;}
    ImGui::EndDisabled();
  }
  bool Matches(const mods::Offer& o)const{
    if(category_>=0&&o.category!=category_)return false;
    const std::string want=mods::detail::Small(search_.data());
    if(want.empty())return true;
    for(const auto* t:{&o.name,&o.author,&o.hull,&o.description})if(mods::detail::Small(*t).find(want)!=t->npos)return true;
    return false;
  }
  void Row(const mods::Offer& o,bool game_ready){
    // The picture comes from the site once and stays; until then it is asked for again when something new arrived.
    const auto key="site "+o.id+o.version+(has_cover_.contains(o.id+o.version)?"":" "+std::to_string(covers_turn_));
    auto* picture=shelf_.Get(drawer_,key,[this,o]()->std::optional<texture::Image>{const auto bytes=catalog_.Cover(o);return bytes.empty()?std::nullopt:mods::Decoded(bytes);});
    if(picture)has_cover_.emplace(o.id+o.version);
    if(picture&&!key.ends_with(o.version))kept_cover_[o.id+o.version]=key;
    if(!picture)if(const auto it=kept_cover_.find(o.id+o.version);it!=kept_cover_.end())picture=shelf_.Get(drawer_,it->second,{});
    const mods::Item* mine=nullptr;
    for(const auto& i:items_)if(i.about.id==o.id&&i.error.empty()&&i.state!=mods::State::kOther)mine=&i;
    Card(o.id,picture,[&]{
      PushSize(kFontTitle);ImGui::TextWrapped("%s",o.name.c_str());ImGui::PopFont();
      if(mods::News().Is(o.id)){new_.insert(o.id);if(ImGui::IsItemVisible()&&ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))mods::News().Saw(o.id);}
      if(new_.contains(o.id))Colored(kGreen,TR("Novo","New","Nueva"));
      std::string line=std::string(TR("Versão ","Version ","Versión "))+o.version;
      if(!o.author.empty())line+="  -  "+o.author;else if(!o.community)line+=TR("  -  oficial","  -  official","  -  oficial");
      if(o.bytes)line+="  -  "+Size(o.bytes);
      if(o.downloads)line+="  -  "+mods::DownloadsLine(o.downloads,g_ui_lang);
      std::string more=Say(mods::kCategories[o.category].name,g_ui_lang);
      if(!o.hull.empty())more+="  -  "+mods::HullName(o.hull,g_ui_lang);
      if(o.length>0)more+=(more.empty()?"":"  -  ")+Metres(o.length)+" x "+Metres(o.width)+" m";
      if(o.jets)more+=(more.empty()?"":"  -  ")+Nozzles(o.jets);
      if(o.skins>1)more+=(more.empty()?"":"  -  ")+mods::SkinsLine(o.skins,o.paid,o.tiers,g_ui_lang);
      if(o.votes)more+=(more.empty()?"":"  -  ")+std::string(TR("nota ","rated ","nota "))+Metres(o.rating)+TR(" de 5"," of 5"," de 5")+" ("+std::to_string(o.votes)+(o.votes==1?TR(" voto"," vote"," voto"):TR(" votos"," votes"," votos"))+")";
      Muted((more.empty()?line:line+"\n"+more).c_str());
      Bars(mods::Strength(o.bars,o.hull));
      if(!o.description.empty())ImGui::TextWrapped("%s",o.description.c_str());
      if(o.community)Stars(o);
      ButtonFlow flow;
      ImGui::BeginDisabled(Busy()||!game_ready||!o.fresh||!o.Whole());
      if(!mine){if(flow.Button(TR("Instalar###get","Install###get","Instalar###get"),true))InstallOffer(o);}
      else if(Newer(o,*mine)){if(flow.Button(TR("Atualizar###get","Update###get","Actualizar###get"),true))InstallOffer(o);}
      ImGui::EndDisabled();
      ImGui::BeginDisabled(Busy()||!game_ready||(!mine&&(!o.fresh||!o.Whole())));
      if(flow.Button(TR("Ver em 3D###see","See in 3D###see","Ver en 3D###see"),false)){if(mine&&mine->error.empty()&&!Newer(o,*mine))See(*mine);else Peek(o);}
      ImGui::EndDisabled();
      if(mine){
        ImGui::BeginDisabled(Busy());
        if(flow.Button(TR("Remover...###drop","Remove...###drop","Quitar...###drop"),false)){removing_=*mine;open_remove_=true;}
        ImGui::EndDisabled();
      }
      if(const auto& url=o.viewer.empty()?o.page:o.viewer;!url.empty()&&flow.Button(TR("Abrir no site###view","Open on the site###view","Abrir en el sitio###view"),false))SDL_OpenURL(url.c_str());
    });
  }
  // ---- Stars ----
  static void Star(ImDrawList* draw,ImVec2 c,float r,ImU32 fill,ImU32 line){
    std::array<ImVec2,10> p;
    for(int i=0;i<10;++i){const float a=-1.5707963f+float(i)*.62831853f,reach=i%2?r*.45f:r;p[i]=ImVec2(c.x+std::cos(a)*reach,c.y+std::sin(a)*reach);}
    if(fill){const auto flags=draw->Flags;draw->Flags&=~ImDrawListFlags_AntiAliasedFill;for(int i=0;i<10;++i)draw->AddTriangleFilled(c,p[i],p[(i+1)%10],fill);draw->Flags=flags;}  // no seams between the pieces
    draw->AddPolyline(p.data(),10,line,ImDrawFlags_Closed,std::max(1.f,S(1.3f)));
  }
  void Stars(const mods::Offer& o){
    if(o.needed&&o.ends>0){
      const int days=std::max(1,int(std::ceil((o.ends-double(std::time(nullptr)))/86400)));
      Muted(((o.status=="low"?std::string(TR("Nota baixa: sai do site se não melhorar, ","Low rating: it leaves the site unless it improves, ","Nota baja: sale del sitio si no mejora, ")):
        o.votes>=o.needed?std::string(TR("Aprovado até agora, ","Approved so far, ","Aprobado por ahora, ")):
        TR("Em avaliação: ","Being rated: ","En valoración: ")+std::to_string(o.votes)+TR(" de "," of "," de ")+std::to_string(o.needed)+TR(" avaliações, "," ratings, "," valoraciones, "))+
        (days==1?std::string(TR("último dia","last day","último día")):std::to_string(days)+TR(" dias restantes"," days left"," días restantes"))).c_str());
    }
    const bool own=account_.Own(o.id);
    if(own){Muted(TR("Este barco é seu. As estrelas vêm dos outros jogadores.","This boat is yours. The stars come from the other players.","Este barco es tuyo. Las estrellas vienen de los demás jugadores."));return;}
    const int mine=account_.Stars(o.id);
    const float side=S(32);
    const auto at=ImGui::GetCursorScreenPos();
    const auto mouse=ImGui::GetIO().MousePos;
    ImGui::BeginDisabled(account_.Busy()||!o.fresh);
    int lit=mine;
    if(!account_.Busy()&&o.fresh&&ImGui::IsWindowHovered()&&mouse.y>=at.y&&mouse.y<at.y+side&&mouse.x>=at.x&&mouse.x<at.x+side*5)lit=1+int((mouse.x-at.x)/side);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(0,ImGui::GetStyle().ItemSpacing.y));
    for(const auto c:{ImGuiCol_Button,ImGuiCol_ButtonHovered,ImGuiCol_ButtonActive})ImGui::PushStyleColor(c,ImVec4(0,0,0,0));
    for(int n=1;n<=5;++n){
      if(n>1)ImGui::SameLine();
      if(ImGui::Button(("##star"+std::to_string(n)).c_str(),ImVec2(side,side)))account_.Vote(o.id,n);
      if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",(std::to_string(n)+(n==1?TR(" estrela"," star"," estrella"):TR(" estrelas"," stars"," estrellas"))).c_str());
      const auto a=ImGui::GetItemRectMin();
      const bool on=n<=lit;
      Star(ImGui::GetWindowDrawList(),ImVec2(a.x+side/2,a.y+side/2+S(1)),side*.38f,on?IM_COL32(255,196,40,255):0,on?IM_COL32(255,196,40,255):IM_COL32(150,175,200,255));
    }
    ImGui::PopStyleColor(3);ImGui::PopStyleVar();
    ImGui::SameLine();
    if(mine){if(StyledButton(TR("Retirar nota###unrate","Remove rating###unrate","Quitar nota###unrate"),ImVec2(0,side),false))account_.Vote(o.id,0);}
    else{ImGui::AlignTextToFramePadding();Muted(TR("Dê sua nota","Give your rating","Da tu nota"));}
    ImGui::EndDisabled();
  }
  const char* LinkTrouble()const{
    switch(account_.Problem()){
      case mods::Account::Trouble::kCode:return TR("O código venceu. Peça outro.","The code expired. Ask for another one.","El código venció. Pide otro.");
      case mods::Account::Trouble::kRefused:return Say(mods::kVoteRefused,g_ui_lang);
      case mods::Account::Trouble::kEnded:return TR("A ligação com a conta do site terminou. Ligue de novo se quiser.","The link to the account of the site ended. Link it again if you want.","La vinculación con la cuenta del sitio terminó. Vincúlala de nuevo si quieres.");
      default:return TR("Sem conexão com o site. A nota não foi enviada.","No connection to the site. The rating was not sent.","Sin conexión con el sitio. La nota no se envió.");
    }
  }
  void AskLink(){account_.Link();open_link_=true;}
  // What the site tells the owner: a boat left it, and why.
  void News(){
    for(const auto& n:account_.News()){
      ImGui::PushID(n.id.c_str());
      BeginCard("GoneFromSite",ImVec2(0,0));
      CardTitle((TR("Seu barco saiu do site: ","Your boat left the site: ","Tu barco salió del sitio: ")+n.name).c_str(),"");
      const auto count=std::to_string(n.votes)+(n.votes==1?TR(" avaliação"," rating"," valoración"):TR(" avaliações"," ratings"," valoraciones"));
      if(n.reason=="nota")ImGui::TextWrapped("%s",(TR("A nota ficou baixa demais: média ","The rating was too low: average ","La nota fue demasiado baja: media ")+Metres(n.rating)+TR(" de 5 em "," of 5 in "," de 5 en ")+count+".").c_str());
      else ImGui::TextWrapped("%s",(TR("Ele recebeu ","It got ","Recibió ")+count+TR(" em 60 dias e precisava de 10. Você pode publicar de novo."," in 60 days and needed 10. You can publish it again."," en 60 días y necesitaba 10. Puedes publicarlo de nuevo.")).c_str());
      ImGui::BeginDisabled(account_.Busy());
      if(StyledButton(TR("Entendi###read","Got it###read","Entendido###read"),ImVec2(0,S(kButtonH)),true))account_.Read(n.id);
      ImGui::EndDisabled();
      EndCard();ImGui::PopID();
    }
  }
  void LinkModal(){
    if(open_link_){ImGui::OpenPopup("###link_site");open_link_=false;linking_=true;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(540),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Ligar à conta do site###link_site","Link to the account of the site###link_site","Vincular a la cuenta del sitio###link_site"),nullptr,ImGuiWindowFlags_NoResize)){
      if(linking_&&!ImGui::IsPopupOpen("###link_site")){linking_=false;if(!account_.Linked())account_.StopLinking();}
      return;
    }
    CloseOnBack();
    if(account_.Linked()){linking_=false;ImGui::CloseCurrentPopup();ImGui::EndPopup();return;}
    ImGui::TextWrapped("%s",TR("Para avaliar não precisa de conta. Com ela, suas notas ficam guardadas no site e você recebe os avisos dos seus barcos.","You do not need an account to rate. With one, your ratings are kept on the site and you get the notices of your boats.","Para valorar no necesitas cuenta. Con ella, tus notas quedan guardadas en el sitio y recibes los avisos de tus barcos."));
    ImGui::Spacing();
    const auto code=account_.Code();
    ButtonFlow flow;
    if(!code.empty()){
      PushSize(kFontTitle*1.9f);
      ImGui::SetCursorPosX(std::max(0.f,(ImGui::GetWindowWidth()-ImGui::CalcTextSize(code.c_str()).x)/2));
      ImGui::TextUnformatted(code.c_str());ImGui::PopFont();
      auto host=catalog_.Origin();host=host.substr(host.find("//")+2);if(!host.empty())host.pop_back();
      ImGui::TextWrapped("%s",(TR("Clique em Abrir o site e confirme este código. Se preferir usar o celular, abra ","Click Open the site and confirm this code. To use your phone, open ","Haz clic en Abrir el sitio y confirma este código. Para usar el teléfono, abre ")+host+TR(" e toque em Ligar o launcher."," and tap Ligar o launcher."," y toca Ligar o launcher.")).c_str());
      Muted(TR("Esperando a confirmação... Esta janela fecha sozinha.","Waiting for the confirmation... This window closes by itself.","Esperando la confirmación... Esta ventana se cierra sola."));
      ImGui::Spacing();
      if(flow.Button(TR("Abrir o site###link_open","Open the site###link_open","Abrir el sitio###link_open"),true))SDL_OpenURL((catalog_.Origin()+"?ligar="+code).c_str());
    }else if(account_.Problem()!=mods::Account::Trouble::kNone){
      Colored(kWarn,account_.Problem()==mods::Account::Trouble::kCode?LinkTrouble():TR("Sem conexão com o site.","No connection to the site.","Sin conexión con el sitio."));
      if(flow.Button(TR("Tentar de novo###link_again","Try again###link_again","Intentar de nuevo###link_again"),true))account_.Link();
    }else Muted(TR("Pedindo um código ao site...","Asking the site for a code...","Pidiendo un código al sitio..."));
    if(flow.Button(TR("Cancelar###link_stop","Cancel###link_stop","Cancelar###link_stop"),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  void RemoveModal(){
    if(open_remove_){ImGui::OpenPopup("###remove_mod");open_remove_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(520),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Remover barco###remove_mod","Remove boat###remove_mod","Quitar barco###remove_mod"),nullptr,ImGuiWindowFlags_NoResize))return;
    CloseOnBack();
    ImGui::TextWrapped("%s",removing_.about.name.c_str());
    const auto remove=[&](bool all){
      Add(removing_.about.name,[this,item=removing_,all]{const auto why=store_.Remove(item,all);Forget();return why;});
      {std::lock_guard lock(mutex_);done_name_.clear();told_.clear();}
      ImGui::CloseCurrentPopup();
    };
    if(!removing_.error.empty()||removing_.state==mods::State::kOther){
      Muted((removing_.file+TR(" será apagado da pasta MODS."," will be deleted from the MODS folder."," se borrará de la carpeta MODS.")).c_str());
      ImGui::Spacing();
      if(StyledButton(TR("Apagar###yes_mod","Delete###yes_mod","Borrar###yes_mod"),ImVec2(0,S(kButtonH)),true))remove(false);
    }else{
      ImGui::Spacing();
      if(StyledButton(TR("Só tirar da seleção###yes_mod","Only from the selection###yes_mod","Solo de la selección###yes_mod"),ImVec2(-1,S(kButtonH)),true))remove(false);
      Muted(TR("Apaga o ZIP. Pintura, melhorias, ajustes e estatísticas ficam guardados para quando ele voltar.","Deletes the ZIP. Paint, upgrades, settings and statistics are kept for when it comes back.","Borra el ZIP. Pintura, mejoras, ajustes y estadísticas quedan guardados para cuando vuelva."));
      ImGui::Spacing();
      if(StyledButton(TR("Remover para sempre###all_mod","Remove for good###all_mod","Quitar para siempre###all_mod"),ImVec2(-1,S(kButtonH)),false))remove(true);
      Muted(TR("Apaga tudo do barco, sem volta: ZIP, pintura, melhorias, ajustes e estatísticas. Os créditos gastos nele não voltam.","Deletes all of the boat, with no way back: ZIP, paint, upgrades, settings and statistics. The credits spent on it do not come back.","Borra todo de la lancha, sin vuelta atrás: ZIP, pintura, mejoras, ajustes y estadísticas. Los créditos gastados no vuelven."));
      ImGui::Spacing();
    }
    if(!removing_.error.empty()||removing_.state==mods::State::kOther)ImGui::SameLine();
    if(StyledButton(TR("Manter###no_mod","Keep###no_mod","Conservar###no_mod"),ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  // A ZIP with several models: one is chosen by its picture.
  void ModelModal(){
    if(open_models_){ImGui::OpenPopup("###mod_models");open_models_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(640),ImGui::GetIO().DisplaySize.x-S(40)),std::min(S(520),ImGui::GetIO().DisplaySize.y-S(40))));
    if(!BeginModal(TR("Escolha o modelo###mod_models","Choose the model###mod_models","Elige el modelo###mod_models"),nullptr,ImGuiWindowFlags_NoResize))return;
    CloseOnBack();
    Muted(models_.file.c_str());
    int left=24;
    for(const auto& model:models_.about.models){
      if(!left--)break;
      ImGui::PushID(model.c_str());
      auto item=models_;item.about.model=model;
      auto* picture=shelf_.Get(drawer_,"model "+models_.about.sha+model,[this,item,model]()->std::optional<texture::Image>{
        std::string error;auto one=item;const auto about=mods::Look(item.from,model);
        auto built=store_.Try(one,about.plan,error);return built?std::optional(mods::Store::Portrait(*built)):std::nullopt;});
      Picture(picture);ImGui::SameLine();ImGui::BeginGroup();
      ImGui::TextWrapped("%s",model.substr(model.rfind('/')+1).c_str());
      if(StyledButton(TR("Usar este###pick","Use this one###pick","Usar este###pick"),ImVec2(0,S(kButtonH)),true)){const auto sha=models_.about.sha;Add(models_.file,[this,sha,model]{store_.PickModel(sha,model);return std::string();});ImGui::CloseCurrentPopup();}
      ImGui::EndGroup();ImGui::PopID();
    }
    if(StyledButton(TR("Fechar###close_models","Close###close_models","Cerrar###close_models"),ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  // A model without an id that is another version of a boat: the player says which, a name is never enough.
  void JoinModal(){
    if(open_join_){ImGui::OpenPopup("###mod_join");open_join_=false;}
    const float width=std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40));ImGui::SetNextWindowSizeConstraints(ImVec2(width,0),ImVec2(width,FLT_MAX));
    if(!BeginModal(TR("Versão nova de qual barco?###mod_join","A new version of which boat?###mod_join","¿Versión nueva de qué lancha?###mod_join"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    CloseOnBack();
    ImGui::TextWrapped("%s",joining_.about.name.c_str());
    Muted(TR("Este modelo não traz identificação. Escolha o barco que ele substitui: nome, pintura, melhorias e pontos passam para ele.","This model brings no identification. Choose the boat it replaces: name, paint, upgrades and points go to it.","Este modelo no trae identificación. Elige la lancha que reemplaza: nombre, pintura, mejoras y puntos pasan a ella."));
    std::map<std::string,std::string> boats;
    for(const auto& i:store_.Items())if(i.error.empty()&&i.about.id!=joining_.about.id)boats[i.about.id]=i.about.name+"  "+i.about.version;
    for(const auto& [boat,about]:gone_)if(mods::BoatId(about.id)==boat)boats.emplace(about.id,about.name+"  "+about.version+TR(" (removido)"," (removed)"," (quitada)"));
    if(boats.empty())Muted(TR("Não há outro barco de mod instalado ou removido.","There is no other mod boat, installed or removed.","No hay otra lancha de mod, instalada o quitada."));
    for(const auto& [id,name]:boats){
      ImGui::PushID(id.c_str());
      if(StyledButton(name.c_str(),ImVec2(-1,S(kButtonH)),false)){const auto a=joining_.about;const auto to=id;Add(a.name,[this,a,to]{store_.Join(a,to);return std::string();});ImGui::CloseCurrentPopup();}
      ImGui::PopID();
    }
    if(StyledButton(TR("Cancelar###close_join","Cancel###close_join","Cancelar###close_join"),ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }

  // A paint that came in a ZIP: seen first, kept as a new one unless told otherwise.
  void PaintModal(){
    {std::lock_guard lock(mutex_);if(received_.empty())return;}
    const auto& [o,here]=received_.front();const auto& p=o.paint;  // only this thread takes from the front; the worker adds after it
    if(!ImGui::IsPopupOpen("###paint_in")){
      ImGui::OpenPopup("###paint_in");over_.clear();sure_=false;paint_turn_="paint "+std::to_string(++paint_number_);
      paint::Mine().Open(UserDataRoot(library_));
      for(const auto& k:share::Mine(p.boat))if(k.name==p.name)over_=k.file;
      paint_boat_=here;
      for(const auto& i:Items())if(i.boat==p.boat&&i.error.empty())paint_boat_=true;
    }
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Pintura recebida###paint_in","Paint received###paint_in","Pintura recibida###paint_in"),nullptr,ImGuiWindowFlags_NoResize))return;
    auto* picture=shelf_.Get(drawer_,paint_turn_,[bytes=o.picture]()->std::optional<texture::Image>{return bytes.empty()?std::nullopt:stickers::Decode({bytes.begin(),bytes.end()});});
    Picture(picture);ImGui::SameLine();ImGui::BeginGroup();
    ImGui::TextWrapped("%s",p.name.empty()?TR("Pintura","Paint","Pintura"):p.name.c_str());
    Muted((std::string(TR("Barco: ","Boat: ","Barco: "))+(p.boat_name.empty()?p.boat:p.boat_name)).c_str());
    Muted((std::to_string(p.design.stickers.size())+TR(" adesivos"," stickers"," adhesivos")+(p.custom.empty()?"":"  ·  "+p.custom)).c_str());
    ImGui::EndGroup();
    if(!p.missing.empty())Colored(kWarn,(std::to_string(p.missing.size())+TR(" imagem de quem fez a pintura não veio junto; esse adesivo fica vazio."," picture of the author did not come along; that sticker stays empty."," imagen del autor no vino incluida; ese adhesivo queda vacío.")).c_str());
    const mods::Offer* offer=nullptr;
    if(!paint_boat_){
      for(const auto& f:Offers())if(mods::BoatId(f.id)==p.boat)offer=&f;
      Colored(kWarn,TR("Você ainda não tem este barco. A pintura fica guardada e aparece quando ele for instalado; ela não libera o barco.","You do not have this boat yet. The paint is kept and shows up once it is installed; it does not unlock the boat.","Aún no tienes este barco. La pintura queda guardada y aparece cuando se instale; no desbloquea el barco."));
    }
    std::string why;bool close=false;
    if(StyledButton(TR("Guardar como nova###paint_keep","Keep as a new one###paint_keep","Guardar como nueva###paint_keep"),ImVec2(0,S(kButtonH)),true)){why=share::Take(o);close=true;}
    if(!over_.empty()){
      ImGui::SameLine();
      if(StyledButton(sure_?TR("Substituir mesmo###paint_over","Yes, replace###paint_over","Sí, reemplazar###paint_over"):TR("Substituir a que tenho###paint_over","Replace mine###paint_over","Reemplazar la mía###paint_over"),ImVec2(0,S(kButtonH)),false)){if(sure_){why=share::Take(o,nullptr,over_);close=true;}sure_=true;}
    }
    if(offer){ImGui::SameLine();if(StyledButton(TR("Ver o barco###paint_boat","See the boat###paint_boat","Ver el barco###paint_boat"),ImVec2(0,S(kButtonH)),false)){std::snprintf(search_.data(),search_.size(),"%s",offer->name.c_str());category_=-1;go_=1;why=share::Take(o);close=true;}}
    ImGui::SameLine();
    if(StyledButton(TR("Cancelar###paint_no","Cancel###paint_no","Cancelar###paint_no"),ImVec2(0,S(kButtonH)),false)){close=true;why="-";}
    if(close){
      std::lock_guard lock(mutex_);
      if(why.empty()){done_name_=p.name;done_paint_=true;told_.clear();}else if(why!="-")told_=why;
      received_.pop_front();ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  // ---- Correcting a boat: pieces ----
  mods::Plan Clean()const{return mods::Untouched(item_);}
  void Change(){if(undo_.empty()||mods::Text(undo_.back())!=mods::Text(plan_)){undo_.push_back(plan_);if(undo_.size()>60)undo_.erase(undo_.begin());}}
  void Push(){bench_.Set(plan_);}
  void Own(const mods::Report& r){if(!plan_.own_jets){Change();plan_.own_jets=true;plan_.jets=r.jets;}}
  void Save(){
    const auto item=item_;const auto fix=mods::Changes(plan_,Clean());
    Add(item.about.name,[this,item,fix]{store_.SetFix(item.boat,fix);Said(item.about.name);return std::string();});
    Leave();
  }
  void View(const mods::Report& report,const std::shared_ptr<const mods::Shown>& picture){
    const float w=ImGui::GetContentRegionAvail().x;
    // The buttons below stay in sight: the picture takes what they leave, as they were in the last frame.
    const float room=Room()-(controls_>0?controls_:S(158));
    const float h=std::floor(std::clamp(room,S(90),w*.62f));
    const float density=std::clamp(lv::WindowDensity(),1.f,2.f);
    const double now=ImGui::GetTime();
    const bool flame=turbo_.Play(mods::Worn(report,look_.skin),now,open_part_,look_);
    const ImVec2 at=ImGui::GetCursorScreenPos(),to(at.x+w,at.y+h);
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##boat3d",ImVec2(w,h));
    touch::Keep();
    const bool hot=ImGui::IsItemHovered(),held=ImGui::IsItemActive();
    const auto& io=ImGui::GetIO();
    bool moving=turbo_.On();
    if(held&&!adding_&&(io.MouseDelta.x||io.MouseDelta.y)){look_.yaw=std::fmod(look_.yaw-io.MouseDelta.x*.45f+360,360.f);look_.pitch=std::clamp(look_.pitch+io.MouseDelta.y*.35f,-60.f,89.f);moved_at_=now;}
    if(hot&&io.MouseWheel){look_.away=std::clamp(look_.away*std::pow(.88f,io.MouseWheel),.2f,2.5f);moved_at_=now;ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);}
    if(adding_&&hot&&ImGui::IsMouseClicked(0))bench_.Pick((io.MousePos.x-at.x)/w,(io.MousePos.y-at.y)/h);
    moving|=now-moved_at_<.25;
    look_.width=std::clamp(int(w*density),320,960);look_.height=std::max(180,int(look_.width*h/w));look_.fine=!moving;
    if(moving&&density>1){look_.width/=2;look_.height/=2;}
    bench_.Set(look_);
    auto* draw=ImGui::GetWindowDrawList();
    draw->AddRectFilled(at,to,IM_COL32(16,34,58,255),S(6));
    if(picture){
      if(view_turn_!=picture->turn){view_turn_=picture->turn;view_=drawer_->CreateTextureRGBA(picture->image.width,picture->image.height,reinterpret_cast<const uint8_t*>(picture->image.pixels.data()));}
      if(view_)draw->AddImageRounded(reinterpret_cast<ImTextureID>(view_.get()),at,to,ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,S(6));
      PushSize(kFontSmall);mods::DrawJets(draw,*picture,at,w,h,looking_?-2:jet_,flame,S(1));ImGui::PopFont();
    }
    if(adding_)draw->AddRect(at,to,IM_COL32(255,214,70,255),S(6),0,S(2));
    const auto error=bench_.Error();
    if(!error.empty()||bench_.Behind()){
      PushSize(kFontBody);const std::string text=error.empty()?TR("Analisando...","Analysing...","Analizando..."):mods::Reason(error,g_ui_lang);
      const auto size=ImGui::CalcTextSize(text.c_str(),nullptr,false,w-S(40));
      draw->AddRectFilled(ImVec2(at.x+S(10),at.y+S(10)),ImVec2(at.x+S(26)+size.x,at.y+S(20)+size.y),IM_COL32(4,14,26,215),S(6));
      draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(at.x+S(18),at.y+S(15)),error.empty()?IM_COL32(230,242,255,255):IM_COL32(255,150,130,255),text.c_str(),nullptr,w-S(40));ImGui::PopFont();
    }
    const float below=ImGui::GetCursorScreenPos().y;
    ButtonFlow flow;
    const auto to_side=[&](const char* label,float yaw,float pitch){if(flow.Button(label,false,28)){look_.yaw=yaw;look_.pitch=pitch;look_.flat=true;look_.away=yaw==90||pitch>0?.7f:.42f;}};
    to_side(TR("Popa###stern","Stern###stern","Popa###stern"),180,0);
    to_side(TR("Proa###bow","Bow###bow","Proa###bow"),0,0);
    to_side(TR("Lado###side","Side###side","Lado###side"),90,0);
    to_side(TR("Cima###top","Top###top","Arriba###top"),180,89);
    if(flow.Button("3D",false,28)){look_.yaw=145;look_.pitch=18;look_.flat=false;look_.away=.74f;}
    if(flow.Button("+",false,28))look_.away=std::max(.2f,look_.away*.82f);
    if(flow.Button("-",false,28))look_.away=std::min(2.5f,look_.away/.82f);
    if(flow.Button(turbo_.Blowing()?TR("Parar turbo###turbo","Stop turbo###turbo","Parar turbo###turbo"):TR("Testar turbo###turbo","Try the turbo###turbo","Probar turbo###turbo"),true,28)){
      turbo_.Toggle(mods::Worn(report,look_.skin),now);
    }
    if(const auto names=bench_.Looks();names.size()>1){  // each one with its pieces, its turbo and its rarity
      const auto title=[&](size_t k){return mods::SkinTitle(names[k].empty()?"Skin "+std::to_string(k+1):names[k],k<report.wears.size()?report.wears[k].tier:std::string(),g_ui_lang);};
      look_.skin=std::clamp(look_.skin,0,int(names.size())-1);
      ImGui::SetNextItemWidth(-1);
      if(ImGui::BeginCombo("##skin3d",title(size_t(look_.skin)).c_str())){
        for(size_t k=0;k<names.size();++k)if(ImGui::Selectable((title(k)+"###skin"+std::to_string(k)).c_str(),int(k)==look_.skin)){look_.skin=int(k);moved_at_=now;}
        ImGui::EndCombo();
      }
    }
    ImGui::Checkbox(TR("Água###water","Water###water","Agua###water"),&look_.water);ImGui::SameLine();
    ImGui::Checkbox(TR("Grade de 1 m###grid","1 m grid###grid","Cuadrícula de 1 m###grid"),&look_.grid);
    if(!looking_){
      ImGui::SetNextItemWidth(-1);
      float percent=open_part_*100;
      if(ImGui::SliderFloat("##open",&percent,0,100,TR("Abertura do turbo: %.0f%%","Turbo opening: %.0f%%","Apertura del turbo: %.0f%%"),ImGuiSliderFlags_AlwaysClamp))open_part_=percent/100;
      touch::Keep();
    }
    controls_=ImGui::GetCursorScreenPos().y-below+ImGui::GetStyle().ItemSpacing.y;
  }
  static float Room(){return ImGui::GetWindowPos().y+ImGui::GetWindowHeight()-ImGui::GetStyle().WindowPadding.y-ImGui::GetCursorScreenPos().y-ImGui::GetScrollY();}  // down to the edge of the page
  bool Drag(const char* label,const char* id,float& value,float speed,float low,float high,const char* format){
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);ImGui::SameLine(S(118));ImGui::SetNextItemWidth(-1);
    const float before=value;
    const bool changed=ImGui::DragFloat(id,&value,speed,low,high,format,ImGuiSliderFlags_AlwaysClamp);
    if(ImGui::IsItemActivated()){const float now=value;value=before;Change();value=now;}
    return changed;
  }
  void Tools(const mods::Report& report){
    const char* parts[]={TR("Barco","Boat","Barco"),TR("Propulsores","Thrusters","Propulsores")};
    tool_=lv::SubTabs("mod_tools",parts,2,tool_,g_scale);
    if(!tool_){
      const mods::Vec size=report.high-report.low;
      Muted((std::string(TR("Detectado: ","Detected: ","Detectado: "))+mods::ShapeName(report.shape,g_ui_lang)+", "+Metres(size.y)+" x "+Metres(size.x)+" x "+Metres(size.z)+" m, "+std::to_string(report.triangles)+TR(" triângulos"," triangles"," triángulos")).c_str());
      ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(TR("Frente","Front","Frente"));ImGui::SameLine(S(118));
      if(StyledButton(TR("Girar 90°###turn","Turn 90°###turn","Girar 90°###turn"),ImVec2(-1,S(30)),false)){Change();plan_.turn=((plan_.turn>=0?plan_.turn:report.turn)+1)&3;Push();}
      float length=size.y>0?size.y:7;
      if(edit_length_>0)length=edit_length_;
      const float before=length;
      if(Drag(TR("Comprimento","Length","Largo"),"##length",length,.02f,2.5f,14,"%.2f m")&&before>0)edit_length_=length;
      if(edit_length_>0&&!ImGui::IsItemActive()){if(size.y>0&&report.scale>0){plan_.scale=report.scale*edit_length_/size.y;Push();}edit_length_=0;}
      if(Drag(TR("Altura na água","Height on water","Altura en el agua"),"##height",plan_.height,.005f,-1.5f,1.5f,"%+.2f m"))Push();
      const char* codes[]={"","DeepV","Catamaran","Flatbottom"};int shape=0;
      for(int k=1;k<4;++k)if(plan_.shape==codes[k])shape=k;
      const std::string automatic=std::string(TR("Automático","Automatic","Automático"));
      ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(TR("Casco","Hull","Casco"));ImGui::SameLine(S(118));ImGui::SetNextItemWidth(-1);
      if(ImGui::BeginCombo("##hull",shape?mods::ShapeName(codes[shape],g_ui_lang).c_str():automatic.c_str())){
        for(int k=0;k<4;++k)if(ImGui::Selectable(k?mods::ShapeName(codes[k],g_ui_lang).c_str():automatic.c_str(),k==shape)){Change();plan_.shape=codes[k];Push();}
        ImGui::EndCombo();
      }
      Muted(TR("O casco muda a colisão e o jeito de cortar a água. O plano azul é a superfície. Força, preço e pontos não mudam aqui.","The hull changes collisions and how it cuts the water. The blue sheet is the surface. Strength, price and points do not change here.","El casco cambia la colisión y cómo corta el agua. El plano azul es la superficie. Fuerza, precio y puntos no cambian aquí."));
      return;
    }
    const auto& jets=plan_.own_jets?plan_.jets:report.jets;
    if(jets.empty())Muted(plan_.own_jets?TR("Confirmado: sem chama localizada. O impulso continua funcionando.","Confirmed: no flame at a nozzle. The boost keeps working.","Confirmado: sin llama localizada. El impulso sigue funcionando."):mods::Reason("jets-none",g_ui_lang).c_str());
    else Muted(plan_.own_jets?TR("Bocais corrigidos por você.","Nozzles corrected by you.","Boquillas corregidas por ti."):TR("Bocais encontrados. Escolha um para corrigir.","Nozzles found. Choose one to correct.","Boquillas encontradas. Elige una para corregir."));
    if(jet_>=int(jets.size()))jet_=-1;
    for(size_t i=0;i<jets.size();++i){
      if(i%4)ImGui::SameLine();
      ImGui::PushID(int(i));
      if(StyledButton(std::to_string(i+1).c_str(),ImVec2(S(40),S(32)),jet_==int(i)))jet_=jet_==int(i)?-1:int(i);
      ImGui::PopID();
    }
    ButtonFlow flow;
    ImGui::BeginDisabled(jets.size()>=8);
    if(flow.Button(adding_?TR("Clique no bocal...###add_jet","Click the nozzle...###add_jet","Haz clic en la boquilla...###add_jet"):TR("Adicionar###add_jet","Add###add_jet","Añadir###add_jet"),adding_,30))adding_=!adding_;
    ImGui::EndDisabled();
    if(!jets.empty()&&flow.Button(TR("Sem chama###no_jets","No flame###no_jets","Sin llama###no_jets"),false,30)){Change();plan_.own_jets=true;plan_.jets.clear();jet_=-1;Push();}
    if(jets.empty()&&!plan_.own_jets&&flow.Button(TR("Confirmar sem chama###no_jets","Confirm no flame###no_jets","Confirmar sin llama###no_jets"),false,30)){Change();plan_.own_jets=true;plan_.jets.clear();Push();}
    if(adding_){Muted(TR("Clique no centro do bocal, na imagem. A chama sai para trás e acompanha a peça.","Click the centre of the nozzle in the picture. The flame goes astern and follows the part.","Haz clic en el centro de la boquilla, en la imagen. La llama sale hacia atrás y acompaña la pieza."));return;}
    if(jet_<0)return;
    auto n=jets[size_t(jet_)];
    const float deg=57.29578f;
    float up=std::asin(std::clamp(n.way.z,-1.f,1.f))*deg,side=std::atan2(n.way.x,-n.way.y)*deg;
    const auto keep=[&]{
      if(!plan_.own_jets){plan_.own_jets=true;plan_.jets=report.jets;}
      if(size_t(jet_)<plan_.jets.size())plan_.jets[size_t(jet_)]=n;
      Push();
    };
    bool changed=false;
    changed|=Drag(TR("Lado","Sideways","Lado"),"##jx",n.at.x,.005f,-5,5,"%+.2f m");
    changed|=Drag(TR("Frente","Forward","Frente"),"##jy",n.at.y,.005f,-10,10,"%+.2f m");
    changed|=Drag(TR("Altura","Height","Altura"),"##jz",n.at.z,.005f,-4,4,"%+.2f m");
    bool turned=Drag(TR("Virar","Turn","Girar"),"##js",side,.4f,-80,80,"%+.0f°");
    turned|=Drag(TR("Inclinar","Tilt","Inclinar"),"##ju",up,.4f,-70,70,"%+.0f°");
    if(turned)n.way=model::Unit({std::sin(side/deg)*std::cos(up/deg),-std::cos(side/deg)*std::cos(up/deg),std::sin(up/deg)});
    changed|=Drag(TR("Tamanho","Size","Tamaño"),"##jr",n.size,.003f,.04f,.8f,"%.2f m");
    if(changed||turned)keep();
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(TR("Peça","Part","Pieza"));ImGui::SameLine(S(118));ImGui::SetNextItemWidth(-1);
    const std::string still=TR("Casco (não se move)","Hull (does not move)","Casco (no se mueve)");
    if(ImGui::BeginCombo("##carrier",n.node.empty()?still.c_str():n.node.c_str())){
      if(ImGui::Selectable(still.c_str(),n.node.empty())){Change();n.node.clear();keep();}
      for(const auto& c:bench_.Carriers())if(ImGui::Selectable(c.c_str(),c==n.node)){Change();n.node=c;keep();}
      ImGui::EndCombo();
    }
    ButtonFlow more;
    ImGui::BeginDisabled(jets.size()>=8);
    if(more.Button(TR("Espelhar###mirror","Mirror###mirror","Reflejar###mirror"),false,30)){Own(report);Change();plan_.jets.push_back(bench_.Mirror(n));jet_=int(plan_.jets.size())-1;Push();}
    ImGui::EndDisabled();
    if(more.Button(TR("Excluir###delete_jet","Delete###delete_jet","Eliminar###delete_jet"),false,30)){Own(report);Change();plan_.jets.erase(plan_.jets.begin()+jet_);jet_=-1;Push();}
  }

  rex::ui::ImGuiDrawer* drawer_=nullptr;
  std::filesystem::path library_;
  bool open_=false,watching_=false,test_done_=false;
  mods::Store store_;
  mods::Catalog catalog_;
  mods::Account account_;
  unsigned voted_=0;bool open_link_=false,linking_=false;
  std::vector<mods::Item> items_;
  std::vector<mods::Offer> offers_;
  unsigned items_turn_=~0u,offers_turn_=~0u,covers_turn_=0,gone_turn_=~0u;
  std::vector<std::pair<std::string,mods::About>> gone_;
  std::set<std::string> has_cover_;
  std::map<std::string,std::string> kept_cover_;
  std::deque<std::pair<share::Opened,bool>> received_;std::string over_,paint_turn_;int paint_number_=0;bool paint_boat_=false,sure_=false;  // paints to be seen by the player
  std::set<std::string> new_;  // not seen before this window
  std::string chosen_;  // the file of the boat shown
  std::array<char,64> search_{};
  bool best_=false; // the best rated first
  int category_=-1;  // of mods::kCategories; -1 for all
  std::string seen_;
  double next_look_=0;
  int go_=-1;
  mods::Item removing_,models_,joining_;
  bool open_remove_=false,open_models_=false,open_join_=false;
  // correcting
  bool configuring_=false,adding_=false,looking_=false;
  std::filesystem::path passing_;
  mods::Item item_;
  mods::Plan plan_,saved_;
  std::vector<mods::Plan> undo_;
  mods::Look3D look_;
  int jet_=-1,tool_=0;
  float open_part_=0,edit_length_=0,controls_=0;
  mods::TurboPlay turbo_;double moved_at_=-1;
  unsigned view_turn_=0;
  std::unique_ptr<rex::ui::ImmediateTexture> view_;
  // the worker
  std::mutex mutex_;std::condition_variable wake_;
  std::deque<Job> jobs_;
  bool busy_=false,stop_=false;
  std::atomic<bool> cancel_=false;
  std::optional<mods::Item> peek_;
  std::string label_,told_,told_what_,done_name_;bool done_paint_=false;
  float part_=-1;
  std::thread worker_;
  // Last: they use the store from threads of their own, so they stop first.
  PictureShelf shelf_;
  mods::Bench bench_;
};
