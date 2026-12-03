#pragma once
#include "audio.hpp"
#include <commdlg.h>
#include <map>
namespace tf {
struct Info {const char *artist,*player,*genre,*type,*hint,*pickup;};
constexpr Info voices[]={
 {"Avenged Sevenfold","Synyster Gates","Metal","Lead","Плотная середина и короткое эхо для быстрых пассажей.","Бриджевый хамбакер"},
 {"Avenged Sevenfold","Synyster Gates","Metal","Rhythm","Сухая атака для ритмических рисунков.","Бриджевый хамбакер"},
 {"Deftones","Stephen Carpenter","Alternative","High Gain","Припев · Drop C. Плотные низкие аккорды, без хоруса и эха.","Бриджевый хамбакер"},
 {"Red Hot Chili Peppers","John Frusciante","Funk rock","Clean","Упругая атака и короткая комната.","Нековый сингл"},
 {"Audioslave","Tom Morello","Alternative","Crunch","Пульсирующее тремоло для аккомпанемента.","Нековый датчик"},
 {"Jeff Buckley","Jeff Buckley","Alternative","Clean","Grace · вступление. Играйте перебором, оставляя струны звучать в паузах.","Нековый сингл"},
 {"Jeff Buckley","Jeff Buckley","Alternative","Ambient","Вступление · чистая атака, неглубокая модуляция и тихие отражения.","Нековый сингл"},
 {"Deftones","Chino Moreno / Stephen Carpenter","Alternative","Crunch","Вступление и куплет · Drop C. Лёгкий край перегруза, медленное движение.","Попробуйте оба датчика"}
};
inline fs::path statePath(){wchar_t p[32768]{};auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",p,32768);if(!n||n>=32768)throw std::runtime_error("LocalAppData unavailable");return fs::path(p)/L"ToneForge/settings.json";}
inline void writeJSON(const fs::path& path,const Json& j){
 fs::create_directories(path.parent_path());auto tmp=path;tmp+=L".tmp";
 std::ofstream out(tmp,std::ios::binary);out<<j.dump(2);out.close();
 if(!out||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Не удалось записать файл.");
}
inline Json loadJSON(const fs::path& file){auto bytes=readFile(file,2*1024*1024);return Json::parse(bytes.begin(),bytes.end());}
inline std::string fileDialog(HWND w,const wchar_t* filter,bool save=false){
 wchar_t path[32768]{};OPENFILENAMEW f{};f.lStructSize=sizeof(f);f.hwndOwner=w;f.lpstrFilter=filter;f.lpstrFile=path;f.nMaxFile=32768;f.lpstrDefExt=save?L"json":nullptr;f.Flags=OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
 return (save?GetSaveFileNameW(&f):GetOpenFileNameW(&f))?utf(path):"";
}
struct Session {
 HWND window{};Audio audio;
 std::vector<Preset> bank=factory();const int stock=int(bank.size());
 int selected=0,stage=AmpStage,view=0;bool quick=false,library=true,first=true;
 float sidebar=260;RECT expanded{},bounds{};std::set<std::string> stars;std::vector<std::string> recent;
 Preset edit;std::string infoMessage;std::map<std::string,bool> folds;
 Session(){for(int i=0;i<stock;i++)bank[i].voice=i;edit=bank[0];}
 const Info& info(const Preset& p)const{
    static const Info custom={"Personal","","User","Custom","Личный пресет.","По вкусу"};
    return p.voice>=0 && p.voice<stock?voices[p.voice]:custom;
 }
 bool dirty()const{return edit!=bank[selected];}
 void load(){
    audio.scan();auto file=statePath();if(!fs::exists(file)){view=1;return;}
    auto j=loadJSON(file);int v=j.at("version");if(v<1||v>4)throw std::runtime_error("Неизвестный формат настроек.");
    auto list=bank;for(auto& p:j.at("presets"))list.push_back(parse(p));
    int idx=j.value("selected",0);int oldStock=v==1?5:v<=3?7:stock;if(idx>=oldStock)idx+=stock-oldStock;
    selected=std::clamp(idx,0,int(list.size())-1);bank=std::move(list);edit=bank[selected];stars=j.at("favorites").get<decltype(stars)>();
    recent=j.value("recent",recent);quick=j.value("quick",false);library=j.value("library",true);sidebar=std::clamp(j.value("sidebar",260.f),190.f,430.f);
    folds=j.value("folds",folds);auto r=j.value("bounds",std::array<long,4>{});bounds={r[0],r[1],r[2],r[3]};
    auto ex=j.value("expanded",std::array<long,4>{});expanded={ex[0],ex[1],ex[2],ex[3]};
    std::string in=j.value("input",std::string{}),out=j.value("output",std::string{});
    int host=j.value("driver",in.starts_with("MME / ")?int(paMME):in.starts_with("WASAPI / ")?int(paWASAPI):int(paCwASIO));audio.driver=PaHostApiTypeId(host);
    if(v<3){for(auto ptr:{&in,&out})if(auto pos=ptr->find(" / ");pos!=std::string::npos)ptr->erase(0,pos+3);}
    audio.inputChannel=j.value("channel",0);audio.outputPair=j.value("outputPair",0);audio.chooseDevices(in,out);
    audio.sampleRate=j.value("rate",44100)==48000?48000:44100;audio.bufferSize=std::clamp(j.value("buffer",256),32,512);audio.exclusiveMode=j.value("exclusive",false);
    first=!j.value("configured",v<3);if(first)view=1;
 }
 void store()try{
    Json list=Json::array();for(int i=stock;i<int(bank.size());i++)list.push_back(serialize(bank[i]));
    if(window&&!IsIconic(window)&&!IsZoomed(window))GetWindowRect(window,&bounds);
    writeJSON(statePath(),{{"version",4},{"presets",list},{"selected",selected},{"favorites",stars},{"recent",recent},{"folds",folds},{"library",library},{"sidebar",sidebar},{"quick",quick},{"configured",!first},
      {"expanded",{expanded.left,expanded.top,expanded.right,expanded.bottom}},{"bounds",{bounds.left,bounds.top,bounds.right,bounds.bottom}},{"driver",int(audio.driver)},{"input",audio.deviceName(audio.inputId)},{"output",audio.deviceName(audio.outputId)},{"outputPair",audio.outputPair},{"channel",audio.inputChannel},{"rate",audio.sampleRate},{"buffer",audio.bufferSize},{"exclusive",audio.exclusiveMode}});
 }
 catch(const std::exception& e){infoMessage=e.what();}
 void touch(){auto n=edit.name;std::erase(recent,n);recent.insert(recent.begin(),n);if(recent.size()>16)recent.pop_back();}
 bool use(Preset next){
    if(audio.stream){bool muted=audio.muted;if(!audio.start(next,muted))return false;}
    edit=std::move(next);audio.rig.apply(edit);return true;
 }
 bool select(int i){if(i<0||i>=int(bank.size())||!use(bank[i]))return false;selected=i;touch();store();return true;}
 void renameRefs(std::string old,std::string name){if(stars.erase(old))stars.insert(name);for(auto& n:recent)if(n==old)n=name;}
 void saveAs(std::string name,bool rename){
    if(name.empty()||name.size()>160)throw std::runtime_error("Введите имя длиной до 160 байт.");
    for(int i=0;i<int(bank.size());++i)if(lower(wide(bank[i].name))==lower(wide(name)) && !(rename && i==selected))throw std::runtime_error("Это имя уже занято.");
    if(rename){if(selected<stock)throw std::runtime_error("Создайте личную копию.");renameRefs(edit.name,name);edit.name=name;bank[selected]=edit;}
    else{edit.name=name;selected=int(bank.size());bank.push_back(edit);}
    touch();store();
 }
 void remove(){if(selected<stock)return;int old=selected;auto name=bank[old].name;if(!select(0))return;bank.erase(bank.begin()+old);stars.erase(name);std::erase(recent,name);store();}
};
}
