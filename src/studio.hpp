#pragma once
#include "studio_state.hpp"
#include "imgui.h"
#include <cfloat>
#include <cstdio>
#include <cstring>
namespace tf {
namespace ui=ImGui;
constexpr ImU32 ink=IM_COL32(241,241,239,255), mutedInk=IM_COL32(158,163,171,255), copper=IM_COL32(202,170,126,255),signal=IM_COL32(115,184,138,255),line=IM_COL32(55,58,64,255),surface=IM_COL32(34,36,42,255),warning=IM_COL32(221,164,65,255),clip=IM_COL32(224,82,82,255);
inline ImVec4 color(ImU32 c){return ui::ColorConvertU32ToFloat4(c);}
struct StageSpec {const char *name,*type,*caption;int control;};
constexpr StageSpec stages[]={
 {"IN","Input trim","Уровень монофонического входа до обработки.",0},
 {"GATE","Noise gate","Порог закрытия шумового гейта.",5},
 {"COMP","Compressor","Компрессия перед перегрузом.",6},
 {"DRIVE","Soft drive","Усиление отдельного каскада перед NAM.",2},
 {"AMP","Amplifier","Монофоническая модель усилителя NAM.",-1},
 {"CAB","Speaker cabinet","Кабинет и микрофон закреплены в импульсной характеристике.",-1},
 {"EQ","Equalizer","Коррекция яркости после кабинета.",3},
 {"MOD","Modulation","Глубина хоруса или тремоло.",7},
 {"DLY","Delay","Громкость повторов относительно основного сигнала.",4},
 {"VERB","Room reverb","Добавляет ранние отражения комнаты.",8},
 {"OUT","Master output","Уровень выхода перед защитным лимитером.",1}
};
constexpr const char* paramNames[]={"Input trim","Output trim","Boost","Brightness","Delay mix","Threshold","Amount","Depth","Room mix"};
constexpr const char* cabinets[]={"Modern 4 × 12","Vintage 4 × 12","Open combo · DSP"};
constexpr const char* models[]={"Comet","Forge","Basalt","Glass","Ember"};
inline const char* driverName(PaHostApiTypeId api){return api==paCwASIO?"ASIO":api==paWASAPI?"WASAPI":"MME";}
inline void textColor(ImU32 c,const char* s){ui::TextColored(color(c),"%s",s);}
inline std::string leaf(const std::string& s){return utf(fs::u8path(s).filename().wstring());}
struct Studio:Session{
 float scale=1,hz=0;int scope=0,nextAction=0,pending=-1;std::string artist,genre,type,song;
 char search[192]{},name[192]{};
 bool changed=true;
 ImFont *display{},*mono{};
 float S(float v)const{return v*scale;}
 ImVec2 sz(float x,float y)const{return {S(x),S(y)};}
 void theme(float s){
    scale=s;ui::GetStyle()=ImGuiStyle{};auto& style=ui::GetStyle();style.WindowPadding={14,12};style.FramePadding={9,6};style.ItemSpacing={8,7};style.WindowRounding=0;style.ChildRounding=2;style.FrameRounding=2;style.GrabRounding=1;style.PopupRounding=2;style.FrameBorderSize=0;style.WindowBorderSize=0;
    auto& c=style.Colors;c[ImGuiCol_WindowBg]=color(IM_COL32(16,17,20,255));c[ImGuiCol_ChildBg]=color(IM_COL32(25,27,32,255));c[ImGuiCol_PopupBg]=color(surface);c[ImGuiCol_Text]=color(ink);c[ImGuiCol_TextDisabled]=color(mutedInk);
    for(auto i:{ImGuiCol_Border,ImGuiCol_Separator,ImGuiCol_Button,ImGuiCol_FrameBg})c[i]=color(line);
    for(auto i:{ImGuiCol_ButtonHovered,ImGuiCol_FrameBgHovered,ImGuiCol_HeaderHovered,ImGuiCol_SliderGrab})c[i]=color(IM_COL32(81,76,66,255));
    for(auto i:{ImGuiCol_FrameBgActive,ImGuiCol_ButtonActive,ImGuiCol_HeaderActive,ImGuiCol_Header})c[i]=color(IM_COL32(97,80,59,255));
    for(auto i:{ImGuiCol_CheckMark,ImGuiCol_NavCursor,ImGuiCol_SliderGrabActive,ImGuiCol_SeparatorActive})c[i]=color(copper);
    style.ScaleAllSizes(s);ui::GetIO().FontGlobalScale=s;
 }
 void tip(const char* text){if(ui::IsItemHovered(ImGuiHoveredFlags_DelayShort))ui::SetTooltip("%s",text);}
 void heading(const char* s){ui::PushFont(display);ui::TextUnformatted(s);ui::PopFont();}
 bool button(const char* s,bool active=false){
    if(active)ui::PushStyleColor(ImGuiCol_Button,color(IM_COL32(101,81,56,255)));
    bool result=ui::Button(s);if(active)ui::PopStyleColor();return result;
 }
 void route(int i){if(i==selected)return;if(dirty()){pending=i;nextAction=5;}else select(i);}
 void step(int direction){route((selected+direction+int(bank.size()))%int(bank.size()));}
 bool contains(std::string value,std::string q){return lower(wide(value)).find(lower(wide(q)))!=std::wstring::npos;}
 void flipFavorite(){auto n=bank[selected].name;if(!stars.erase(n))stars.insert(n);store();}
 void quickMode(){
    if(!quick){GetWindowRect(window,&expanded);quick=true;SetWindowPos(window,nullptr,0,0,int(S(840)),int(S(315)),SWP_NOMOVE|SWP_NOZORDER);}
    else{quick=false;if(expanded.right>expanded.left)SetWindowPos(window,nullptr,expanded.left,expanded.top,expanded.right-expanded.left,expanded.bottom-expanded.top,SWP_NOZORDER);}
    store();
 }
 void actions(int a){nextAction=a;snprintf(name,sizeof(name),"%s",a==2?edit.name.c_str():(edit.name+" copy").c_str());}
 void save(){if(selected<stock)actions(1);else{bank[selected]=edit;store();infoMessage="Пресет сохранён.";}}
 void nav(){
    if(!quick){if(button(library?"Library −":"Library +")){library=!library;store();}ui::SameLine();}
    if(button("<"))step(-1);tip("Предыдущий пресет");ui::SameLine();
    if(button(">"))step(1);tip("Следующий пресет");ui::SameLine();
    if(!quick){if(button("Save"))save();ui::SameLine();
    if(button("Fav",stars.count(edit.name))){flipFavorite();}ui::SameLine();}
    if(button("Bypass",audio.bypass)){audio.bypass=!audio.bypass;audio.rig.engine.control.bypass=audio.bypass;}ui::SameLine();
    if(button("Tuner",view==2)){view=view==2?0:2;}ui::SameLine();
    if(button(quick?"Studio":"Quick Play",quick))quickMode();
    if(!quick){ui::SameLine();if(button("Audio I/O",view==1))view=view==1?0:1;
     if(ui::GetContentRegionAvail().x>S(216)){ui::SameLine();textColor(copper,(edit.name+(dirty()?" *":"")).c_str());}}
 }
 void filter(const char* id,std::string& current,const std::set<std::string>& options,const char* any){
    ui::SetNextItemWidth(-FLT_MIN);if(ui::BeginCombo(id,current.empty()?any:current.c_str())){
      if(ui::Selectable(any,current.empty()))current.clear();
      for(auto& v:options)if(ui::Selectable(v.c_str(),v==current))current=v;ui::EndCombo();}
 }
 void libraryPane(){
    textColor(copper,"PRESET LIBRARY");ui::SetNextItemWidth(-FLT_MIN);
    ui::InputTextWithHint("##search","Поиск песни или исполнителя",search,sizeof(search));
    const char* scopes[]={"Все пресеты","Избранное","Недавние","Мои пресеты"};
    ui::SetNextItemWidth(-FLT_MIN);ui::Combo("##scope",&scope,scopes,4);
    if(ui::CollapsingHeader("Фильтры")){
        std::set<std::string> artists,genres,songs;for(auto& p:bank){auto& v=info(p);artists.insert(v.artist);genres.insert(v.genre);songs.insert(p.name);}
        filter("##artist",artist,artists,"Все исполнители");filter("##song",song,songs,"Все песни");filter("##genre",genre,genres,"Все жанры");filter("##type",type,{"Clean","Crunch","Rhythm","Lead","High Gain","Ambient","Acoustic","Custom"},"Все типы");
        if(button("Сбросить фильтры")){artist.clear();song.clear();genre.clear();type.clear();scope=0;search[0]=0;}
    }
    ui::Separator();std::map<std::string,std::vector<int>> groups;std::vector<int> result;
    for(int i=0;i<int(bank.size());++i){auto& p=bank[i];auto& v=info(p);
        if(scope==1&&!stars.count(p.name)||scope==3&&i<stock||scope==2&&std::find(recent.begin(),recent.end(),p.name)==recent.end())continue;
        if(!artist.empty()&&artist!=v.artist||!genre.empty()&&genre!=v.genre||!type.empty()&&type!=v.type||!song.empty()&&song!=p.name)continue;
        if(!contains(p.name+" "+p.artist+" "+v.artist,search))continue;
        groups[v.artist].push_back(i);result.push_back(i);}
    auto row=[&](int i){ui::PushID(i);if(ui::Selectable(bank[i].name.c_str(),i==selected))route(i);ui::PopID();};
    if(scope==2){for(auto& n:recent)for(int i:result)if(bank[i].name==n)row(i);}
    else for(auto& [key,items]:groups){
        ui::SetNextItemOpen(search[0]||!folds[key],ImGuiCond_Always);bool open=ui::TreeNodeEx(key.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth);
        if(ui::IsItemToggledOpen()&&!search[0])folds[key]=!open;
        if(open){for(int i:items)row(i);ui::TreePop();}
    }
    if(result.empty())ui::TextDisabled("Нет совпадений.");
    ui::Spacing();ui::Separator();
    if(button("Пресет…"))ui::OpenPopup("ops");
    if(ui::BeginPopup("ops")){
        if(ui::MenuItem("Сохранить как…"))actions(1);
        if(ui::MenuItem("Дублировать"))actions(3);
        if(ui::MenuItem("Переименовать",nullptr,false,selected>=stock))actions(2);
        if(ui::MenuItem("Сбросить изменения"))use(bank[selected]);
        if(ui::MenuItem("Удалить",nullptr,false,selected>=stock))actions(4);
        try{if(ui::MenuItem("Импорт JSON…")){auto f=fileDialog(window,L"ToneForge preset\0*.json\0\0");if(!f.empty()){
            auto p=parse(loadJSON(fs::u8path(f)));auto n=p.name;int suffix=1;while(std::any_of(bank.begin(),bank.end(),[&](const auto& v){return contains(v.name,n)&&lower(wide(v.name))==lower(wide(n));}))n=p.name+" "+std::to_string(++suffix);
            if(use(p))saveAs(n,false);}}
        if(ui::MenuItem("Экспорт JSON…")){auto f=fileDialog(window,L"ToneForge preset\0*.json\0\0",true);if(!f.empty())writeJSON(fs::u8path(f),serialize(edit));}}catch(const std::exception& e){infoMessage=e.what();}
        ui::EndPopup();
    }
 }
 void dialogs(){
    if(nextAction){ui::OpenPopup("Пресет");pendingAction=nextAction;nextAction=0;}
    if(ui::BeginPopupModal("Пресет",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        if(pendingAction<=3){ui::TextUnformatted(pendingAction==2?"Новое имя":"Имя личного пресета");ui::InputText("##name",name,sizeof(name));if(button("Сохранить")){try{saveAs(name,pendingAction==2);ui::CloseCurrentPopup();}catch(const std::exception& e){infoMessage=e.what();}}}
        if(pendingAction==4){ui::Text("Удалить «%s»?",edit.name.c_str());if(button("Удалить")){remove();ui::CloseCurrentPopup();}}
        if(pendingAction==5){ui::TextUnformatted("Текущий пресет изменён.");if(button("Перейти без сохранения")){select(pending);ui::CloseCurrentPopup();}}
        ui::SameLine();if(button("Отмена"))ui::CloseCurrentPopup();ui::EndPopup();
    }
 }
 int pendingAction{};
 void knob(int index,bool compact=false){
    ui::PushID(index);int& value=edit.p[index];int lo=mins[index],hi=maxs[index];
    const char* unit=(index<3||index==5)?"dB":"%";ui::BeginGroup();textColor(mutedInk,paramNames[index]);
    float r=S(compact?22:40),pad=S(7);auto pos=ui::GetCursorScreenPos();ImVec2 c{pos.x+r+pad,pos.y+r+pad};
    ui::InvisibleButton("dial",{2*(r+pad),2*(r+pad)},ImGuiButtonFlags_EnableNav);
    bool hover=ui::IsItemHovered(),focus=ui::IsItemFocused();auto& io=ui::GetIO();
    auto id=ui::GetItemID();auto storage=ui::GetStateStorage();
    if(ui::IsItemActivated())storage->SetFloat(id,float(value));
    if(hover&&ui::IsMouseDoubleClicked(0))value=bank[selected].p[index];
    else if(ui::IsItemActive() && io.MouseDown[0]){
        float f=std::clamp(storage->GetFloat(id,float(value))-io.MouseDelta.y*(io.KeyShift?.08f:.5f)/scale,float(lo),float(hi));storage->SetFloat(id,f);value=int(std::round(f));}
    if(hover&&io.MouseWheel)value+=int(io.MouseWheel)*(io.KeyShift?1:2);
    if(focus){if(ui::IsKeyPressed(ImGuiKey_LeftArrow))--value;if(ui::IsKeyPressed(ImGuiKey_RightArrow))++value;}
    value=std::clamp(value,lo,hi);
    if(hover)ui::SetTooltip("%s\nПеретащите вверх/вниз · Shift: точно · Двойной щелчок: сброс",stages[index==0?Input:index==1?Output:index==2?Drive:index==3?EQ:index==4?Delay:index==5?Gate:index==6?Comp:index==7?Mod:Reverb].caption);
    auto d=ui::GetWindowDrawList();float start=2.35f,end=7.07f,angle=start+(end-start)*(value-lo)/float(hi-lo);
    d->AddCircleFilled(c,r,IM_COL32(13,14,16,255),48);d->AddCircle(c,r,focus?copper:line,48,S(1));d->AddCircleFilled(c,r*.80f,IM_COL32(64,65,65,255),48);d->AddCircle(c,r*.77f,IM_COL32(91,91,88,255),48);
    d->PathArcTo(c,r*.96f,start,end,40);d->PathStroke(line,0,S(3));d->PathArcTo(c,r*.96f,start,angle,40);d->PathStroke(copper,0,S(3));
    d->AddLine({c.x+std::cos(angle)*r*.39f,c.y+std::sin(angle)*r*.39f},{c.x+std::cos(angle)*r*.75f,c.y+std::sin(angle)*r*.75f},ink,S(3));
    ui::SetNextItemWidth(2*(r+pad));char fmt[24];snprintf(fmt,sizeof(fmt),"%%d %s",unit[0]=='%'?"%%":unit);
    if(ui::DragInt("##value",&value,1,lo,hi,fmt,ImGuiSliderFlags_AlwaysClamp))value=std::clamp(value,lo,hi);
    tip("Ctrl+щелчок для ввода числа");ui::EndGroup();ui::PopID();
 }
 void chooseAsset(bool amp){
    auto f=fileDialog(window,amp?L"NAM model\0*.nam\0\0":L"Cabinet WAV\0*.wav\0\0");if(f.empty())return;
    auto p=edit;if(amp)p.modelPath=f;else{p.irPath=f;p.fullRig=false;}
    try{Rig validation;validation.prepare(p,audio.sampleRate);use(p);}catch(const std::exception& e){infoMessage=e.what();}
 }
 void equipment(){
    auto& v=info(edit);textColor(copper,(std::string(v.artist)+"   /   "+v.type).c_str());heading((edit.name+(dirty()?"  *":"")).c_str());
    ui::TextWrapped("%s",v.hint);ui::TextDisabled("%s  ·  Inspired tone",v.pickup);
    if(*v.player && std::string(v.player)!=v.artist){ui::SameLine();ui::TextDisabled(" / %s",v.player);}
    ui::Spacing();ui::Separator();ui::Spacing();auto& m=stages[stage];
    ui::PushStyleColor(ImGuiCol_ChildBg,color(stage==CabStage?IM_COL32(37,39,38,255):surface));
    ui::BeginChild("equipment",{0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
    auto pos=ui::GetCursorScreenPos();float span=ui::GetContentRegionAvail().x;
    auto d=ui::GetWindowDrawList();d->AddRectFilled(pos,{pos.x+span,pos.y+S(4)},copper);
    ui::Dummy(sz(1,4));textColor(mutedInk,stage==AmpStage?"TONEFORGE    /    AMPLIFIER":stage==CabStage?"TONEFORGE    /    CABINET":"TONEFORGE    /    SIGNAL PROCESSOR");
    if(stage==AmpStage||stage==CabStage){
        bool amp=stage==AmpStage;
        std::string asset=amp?(edit.modelPath.empty()?models[edit.model-101]:leaf(edit.modelPath)):(edit.irPath.empty()?cabinets[edit.cab-106]:leaf(edit.irPath));
        heading(asset.c_str());
        auto g=ui::GetCursorScreenPos();float w=std::min(span,S(580)),h=S(42);
        d->AddRectFilled(g,{g.x+w,g.y+h},IM_COL32(18,20,21,255),S(2));
        for(float x=S(5);x<w-S(5);x+=S(7))for(float y=S(5);y<h-S(3);y+=S(6))
            d->AddCircleFilled({g.x+x,g.y+y},S(1.3f),IM_COL32(60,62,61,255),5);
        ui::Dummy({w,h});ui::TextWrapped("%s",amp?"NAM · усиление и эквализация доступны в отдельных блоках Drive и EQ.":edit.cab==108&&edit.irPath.empty()?"Открытое комбо · расчётный фильтр.":"WAV IR · положение микрофона записано в импульсе.");
        if(button(amp?"Загрузить NAM…":"Загрузить IR…"))chooseAsset(amp);
        ui::SameLine();if(ui::BeginCombo("##model",amp?"Усилитель":"Кабинет")){
            int count=amp?5:3;for(int i=0;i<count;i++)if(ui::Selectable(amp?models[i]:cabinets[i])){
                auto p=edit;if(amp){p.model=101+i;p.modelPath.clear();}else{p.cab=106+i;p.irPath.clear();p.fullRig=false;}use(p);}
            ui::EndCombo();}
        if(!amp){bool full=edit.fullRig;if(ui::Checkbox("Кабинет уже записан в NAM",&full)){auto p=edit;p.fullRig=full;use(p);}}
    }else{
        heading(m.type);
        auto top=ui::GetCursorScreenPos();
        float pedalWidth=S(130),pedalHeight=S(166);
        d->AddRectFilled(top,{top.x+pedalWidth,top.y+pedalHeight},IM_COL32(48,49,50,255),S(4));
        d->AddRect(top,{top.x+pedalWidth,top.y+pedalHeight},IM_COL32(87,88,86,255),S(4));
        for(float x:{top.x+S(6),top.x+pedalWidth-S(6)})for(float y:{top.y+S(6),top.y+pedalHeight-S(6)}){
            d->AddCircleFilled({x,y},S(2),line,8);d->AddLine({x-S(1),y},{x+S(1),y},mutedInk);
        }
        ui::BeginGroup();ui::SetCursorScreenPos({top.x+S(16),top.y+S(8)});knob(m.control);
        ui::SetCursorScreenPos({top.x,top.y+pedalHeight});ui::Dummy({pedalWidth,0});ui::EndGroup();
        ui::SameLine();ui::BeginGroup();ui::TextWrapped("%s",m.caption);
        if(stage==Delay){ui::SetNextItemWidth(S(112));ui::DragInt("Time",&edit.delayMs,1,1,999,"%d ms",ImGuiSliderFlags_AlwaysClamp);}
        if(stage==Reverb){bool h=edit.hall;if(ui::Checkbox("Длинный зал",&h)){auto p=edit;p.hall=h;use(p);}}
        if(stage==Mod)ui::Checkbox("Тремоло",&edit.tremolo);ui::EndGroup();
    }
    bool on=edit.enabled&(1u<<stage);if(ui::Checkbox("Блок включён",&on))edit.enabled^=1u<<stage;
    ui::EndChild();ui::PopStyleColor();
 }
 void chain(){
    float avail=ui::GetContentRegionAvail().x,gap=S(3),width=(avail-10*gap)/11;
    ui::PushStyleVar(ImGuiStyleVar_ItemSpacing,sz(3,2));auto d=ui::GetWindowDrawList();
    for(int i=0;i<StageCount;++i){
        ui::PushID(i);bool enabled=edit.enabled&(1u<<i);auto p=ui::GetCursorScreenPos();float h=S(48);
        if(ui::InvisibleButton("module",{width,h},ImGuiButtonFlags_EnableNav)){stage=i;view=0;}
        if(ui::IsItemClicked(ImGuiMouseButton_Right))edit.enabled^=1u<<i;
        tip("Выбрать модуль · правый щелчок: вкл/выкл");
        ImVec2 end{p.x+width,p.y+h};bool active=stage==i&&view==0;
        d->AddRectFilled(p,end,active?IM_COL32(62,54,44,255):surface,S(2));d->AddRect(p,end,active||ui::IsItemFocused()?copper:line,S(2));
        float cx=p.x+width*.5f,y=p.y+S(13);ImU32 symbol=enabled?ink:mutedInk;
        if(i==AmpStage||i==CabStage){d->AddRect({cx-S(9),y-S(5)},{cx+S(9),y+S(5)},symbol);for(int k:{-4,4})d->AddCircle({cx+S(k),y},S(2.4f),symbol,10);}
        else if(i==Delay||i==Reverb){for(int k=0;k<4;++k)d->AddLine({cx+S(k*4-7),y-S(6-k)},{cx+S(k*4-7),y+S(6-k)},symbol,S(1.4f));}
        else{for(int k=0;k<8;++k){float a=(k-4)*2.f;auto shape=[&](float x){return i==Mod?4*std::sin(x*.5f):i==Gate?(x<0?4.f:-4.f):i==Drive?std::clamp(-x,-3.f,3.f):i==EQ?4*std::cos(x*.32f):x*(i==Input?-.48f:.48f);};d->AddLine({cx+S(a),y+S(shape(a))},{cx+S(a+2),y+S(shape(a+2))},symbol,S(1.2f));}}
        auto label=stages[i].name;float tw=ui::CalcTextSize(label).x;
        d->AddText({cx-tw/2,p.y+S(25)},active?copper:symbol,label);d->AddCircleFilled({end.x-S(6),p.y+S(6)},S(2),enabled?signal:line,8);
        if(i+1<StageCount)ui::SameLine();ui::PopID();
    }ui::PopStyleVar();
 }
 void meter(const char* name,float peak,float width){
    float dbfs=20*std::log10(std::max(.00001f,peak));char s[64];snprintf(s,sizeof(s),"%s   %.1f dB",name,dbfs);
    ui::BeginGroup();ui::TextUnformatted(s);auto p=ui::GetCursorScreenPos();auto d=ui::GetWindowDrawList();
    for(int i=0;i<24;i++){float frac=i/24.f;float x=p.x+frac*width;auto c=frac<.8f?signal:frac<.95f?warning:clip;d->AddRectFilled({x,p.y},{x+width/24-S(1),p.y+S(4)},dbfs>-60+frac*60?c:line);}
    ui::Dummy({width,S(5)});ui::EndGroup();
 }
 void settings(){
    textColor(copper,"AUDIO I/O");heading(first?"Подключение гитары":"Аудиоустройство");
    ui::TextWrapped("Выберите драйвер, подключите гитару и проверьте наушники. Затем включите звук и сыграйте несколько нот.");
    ui::BeginDisabled(audio.stream!=nullptr);
    ui::SetNextItemWidth(S(145));if(ui::BeginCombo("Драйвер",driverName(audio.driver))){
        for(auto api:{paCwASIO,paWASAPI,paMME})if(ui::Selectable(driverName(api),audio.driver==api)){audio.closeTest();audio.driver=api;audio.inputChannel=audio.outputPair=0;audio.chooseDevices();}ui::EndCombo();}
    for(bool capture:{true,false}){auto& id=capture?audio.inputId:audio.outputId;auto n=audio.deviceName(id);
        ui::SetNextItemWidth(std::max(S(110),ui::GetContentRegionAvail().x-S(86)));
        if(ui::BeginCombo(capture?"Вход":"Выход",n.empty()?"Нет устройства":n.c_str())){
            for(int i:audio.available(capture)){if(audio.driver==paCwASIO&&!capture&&i!=audio.inputId)continue;
                ui::PushID(i);if(ui::Selectable(audio.deviceName(i).c_str(),i==id)){audio.closeTest();id=i;if(capture&&audio.driver==paCwASIO)audio.outputId=i;audio.clampChannels();}ui::PopID();}
            ui::EndCombo();}
    }
    auto channelName=[&](int i,bool cap){
        std::string n=std::to_string(i+1);
        if(audio.driver==paCwASIO && (cap?audio.inputId:audio.outputId)>=0){const char* s=nullptr;auto e=cap?PaCwAsio_GetInputChannelName(audio.inputId,i,&s):PaCwAsio_GetOutputChannelName(audio.outputId,i,&s);if(e==paNoError&&s)n+=" · "+std::string(s);}
        return n;
    };
    auto pairName=[&](int i){return channelName(i,false)+" / "+channelName(i+1,false);};
    ui::SetNextItemWidth(S(185));if(ui::BeginCombo("Канал гитары",channelName(audio.inputChannel,true).c_str())){
        auto d=Pa_GetDeviceInfo(audio.inputId);for(int i=0;d && i<d->maxInputChannels;++i)if(ui::Selectable(channelName(i,true).c_str(),i==audio.inputChannel))audio.inputChannel=i;ui::EndCombo();}
    ui::SetNextItemWidth(std::max(S(120),ui::GetContentRegionAvail().x-S(130)));if(ui::BeginCombo("Выходы L / R",pairName(audio.outputPair).c_str())){
        auto d=Pa_GetDeviceInfo(audio.outputId);int max=d?(audio.driver==paCwASIO?d->maxOutputChannels:2):0;
        for(int i=0;i+1<max;i+=2)if(ui::Selectable(pairName(i).c_str(),audio.outputPair==i)){audio.closeTest();audio.outputPair=i;}ui::EndCombo();}
    ui::SetNextItemWidth(S(100));int rateIdx=audio.sampleRate==44100?0:1;if(ui::Combo("Частота",&rateIdx,"44.1 kHz\0""48 kHz\0"))audio.sampleRate=rateIdx?48000:44100;
    ui::SameLine();ui::SetNextItemWidth(S(86));if(ui::BeginCombo("Буфер",std::to_string(audio.bufferSize).c_str())){for(int n:{32,64,128,256,512})if(ui::Selectable(std::to_string(n).c_str(),n==audio.bufferSize))audio.bufferSize=n;ui::EndCombo();}
    if(audio.driver==paWASAPI)ui::Checkbox("Эксклюзивный WASAPI",&audio.exclusiveMode);
    if(audio.driver==paCwASIO && audio.inputId>=0 && button("Панель ASIO…")){
        audio.closeTest();auto e=PaCwAsio_ShowControlPanel(audio.inputId,window);if(e!=paNoError)audio.say(wide(Pa_GetErrorText(e)));else audio.scan();}
    if(button("Обновить"))audio.scan();ui::SameLine();if(button("Тест наушников"))audio.headphoneTest();
    ui::EndDisabled();ui::Separator();knob(0,true);ui::SameLine();knob(1,true);
    if(first&&audio.stream&&audio.rig.engine.inPeak.load()>.001f){first=false;store();}
    if(audio.inputId<0 && audio.driver==paCwASIO)ui::TextWrapped("Нет доступного входа ASIO. Закройте REAPER и нажмите «Обновить». Ниже можно проверить, какие драйверы зарегистрированы в Windows и какие каналы удалось открыть для выбора.");
    if(ui::CollapsingHeader("Диагностика устройств")){
        std::string report=audio.discoveryReport;
        if(audio.stream)if(auto si=Pa_GetStreamInfo(audio.stream)){
            char timing[256];
            snprintf(timing,sizeof(timing),"\nПоток %.0f Гц · запрос %d · блок обработки %u\nОценка драйвера: вход %.2f мс / выход %.2f мс",
                si->sampleRate,audio.bufferSize,audio.callbackFrames.load(),1000*si->inputLatency,1000*si->outputLatency);
            report+=timing;
        }
        if(button("Скопировать отчёт"))ui::SetClipboardText(report.c_str());
        ui::TextWrapped("%s",report.c_str());
    }
 }
 void tuner(){
    textColor(copper,"CHROMATIC TUNER");heading("Тюнер");ui::TextWrapped("Включите звук и сыграйте одну открытую струну. Опорная частота A4 = 440 Hz.");
    auto f=audio.pitch.read(audio.sampleRate);if(f>=0)hz=f;
    if(!audio.stream||hz<=0){ui::TextDisabled("Ожидание ноты");return;}
    float midi=69+12*std::log2(hz/440.f);int note=int(std::round(midi));const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    int cents=int(std::round((midi-note)*100));char label[80];snprintf(label,sizeof(label),"%s%d    %+.0f ct    %.1f Hz",names[(note%12+12)%12],note/12-1,float(cents),hz);heading(label);
    ui::ProgressBar((cents+50)/100.f,{-1,S(9)},"");textColor(std::abs(cents)<5?signal:copper,std::abs(cents)<5?"В строю":cents<0?"Подтяните струну":"Ослабьте струну");
 }
 float statusY=0;
 void footer(){
    statusY=ui::GetCursorScreenPos().y;ui::Separator();
    bool run=audio.stream!=nullptr;float in=run?audio.rig.engine.inPeak.load():0,out=run?audio.rig.engine.outPeak.load():0;
    if(button(run?"Стоп":"Включить звук",run)){if(run)audio.stop();else if(audio.start(edit)){store();}else view=1;}
    ui::SameLine();if(button("Mute",audio.muted)){audio.muted=!audio.muted;audio.rig.engine.control.mute=audio.muted;}
    ui::SameLine();textColor(audio.error?clip:run?signal:mutedInk,audio.error?"Ошибка драйвера":!run?"Остановлен":in>=1?"Перегруз входа":in<.0008f?"Нет сигнала":audio.muted?"Вход активен · Mute":out>.0003f?"Вход и выход активны":"Вход активен");
    auto d=audio.deviceName(audio.inputId);ui::SameLine();ui::TextDisabled("%s / %s",driverName(audio.driver),d.empty()?"—":d.c_str());
    meter("IN",in,S(108));ui::SameLine();meter("OUT",out,S(108));ui::SameLine();
    auto si=run?Pa_GetStreamInfo(audio.stream):nullptr;
    ui::BeginGroup();ui::Text("%.1f kHz   /   %u smp",audio.sampleRate/1000.,run?audio.callbackFrames.load():unsigned(audio.bufferSize));
    if(si)ui::TextDisabled("I/O ~%.1f ms   CPU %.1f%%   XRUN %u",1000*(si->inputLatency+si->outputLatency),100*Pa_GetStreamCpuLoad(audio.stream),audio.xruns.load());else ui::TextDisabled("I/O  —     CPU  —");ui::EndGroup();
    if(audio.error||!infoMessage.empty()||view==1){ui::TextWrapped("%s",audio.error||infoMessage.empty()?audio.message.c_str():infoMessage.c_str());}
 }
 void frame(){
    audio.poll();audio.pitch.wanted=audio.stream&&view==2;
    auto size=ui::GetIO().DisplaySize;ui::SetNextWindowPos({0,0});ui::SetNextWindowSize(size);
    ui::Begin("ToneForge Studio",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
    textColor(copper,"T O N E F O R G E");ui::SameLine();ui::TextDisabled(" /  STUDIO");nav();ui::Separator();
    float available=ui::GetContentRegionAvail().x;
    if(quick){
        if(view==2)tuner();else{
            ui::SetNextItemWidth(std::min(available*.45f,S(240)));if(ui::InputTextWithHint("##quicksearch","Найти пресет",search,sizeof(search)))ui::OpenPopup("matches");
            if(ui::BeginPopup("matches")){ui::SetNextItemWidth(S(220));ui::InputText("Поиск",search,sizeof(search));for(int i=0;i<int(bank.size());++i)if(contains(bank[i].name+" "+bank[i].artist,search)&&ui::Selectable(bank[i].name.c_str())){route(i);ui::CloseCurrentPopup();}ui::EndPopup();}
            ui::SameLine();ui::TextUnformatted(edit.name.c_str());knob(0,true);ui::SameLine();knob(1,true);
        }
    }else{
        float contentH=std::max(S(95),ui::GetContentRegionAvail().y-S(165));
        if(library){
            sidebar=std::clamp(sidebar,155.f,std::max(156.f,std::min(430.f,available/scale*.46f)));
            ui::BeginChild("library",{S(sidebar),contentH},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
            libraryPane();ui::EndChild();ui::SameLine(0,S(2));ui::InvisibleButton("split",{S(5),contentH});if(ui::IsItemActive())sidebar+=ui::GetIO().MouseDelta.x/scale;if(ui::IsItemHovered()||ui::IsItemActive())ui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);ui::SameLine(0,S(3));
        }
        ui::BeginChild("inspector",{0,contentH},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
        if(view==1)settings();else if(view==2)tuner();else equipment();ui::EndChild();
        chain();
    }
    footer();dialogs();audio.rig.apply(edit);ui::End();
 }
};
}
