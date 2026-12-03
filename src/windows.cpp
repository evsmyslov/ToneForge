#define DR_WAV_IMPLEMENTATION
#include <windows.h>
#include "verify.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <portaudio.h>
#include <pa_win_wasapi.h>
#include <xmmintrin.h>
#include <set>
#include <sstream>

namespace tf {
std::span<const unsigned char> resource(int id) {
    auto entry=FindResourceA(nullptr,MAKEINTRESOURCEA(id),RT_RCDATA);
    if(!entry) throw std::runtime_error("Factory asset is missing.");
    return {static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,entry))),SizeofResource(nullptr,entry)};
}
}

using namespace tf;
namespace {
std::wstring wide(const std::string& s){
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);
    std::wstring w(n,0); MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n); return w;
}
std::string utf(const std::wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,0); WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr); return out;
}
std::wstring title(HWND ctl){int n=GetWindowTextLengthW(ctl); std::wstring s(n+1,0); GetWindowTextW(ctl,s.data(),n+1);s.resize(n);return s;}
std::wstring lower(std::wstring s){CharLowerBuffW(s.data(),DWORD(s.size()));return s;}
fs::path statePath(){
    wchar_t path[32768]; auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,32768);
    if(!n || n>=32768)throw std::runtime_error("Local AppData unavailable.");
    return fs::path(path)/L"ToneForge"/L"settings.json";
}
enum Id {Search=10,Library,Fave,Name,Save,Star,Input,Output,Channel,Rate,Buffer,Exclusive,Start,Stop,Mute,Bypass,Model,IR,Full,Reset,Refresh,Time,Tremolo,ConnectPage,TonePage,HeadphoneTest,Knob=100};
const wchar_t* knobNames[]={L"Вход",L"Выход",L"Перегруз",L"Яркость",L"Эхо",L"Порог гейта",L"Компрессия",L"Модуляция",L"Реверберация"};
struct App{
    HWND w{},ctl[150]{},values[9]{},subtitle{},status{},readout{},assetInfo{};
    HFONT font{},heading{}; HBRUSH bg=CreateSolidBrush(RGB(28,30,33)),panel=CreateSolidBrush(RGB(43,46,50));
    std::vector<Preset> presets=factory(); size_t selected{};
    Preset edit=presets[0];
    std::set<std::string> favorites;
    Json saved=Json::object(); bool loading=true,paReady=false;
    enum Page { common, connection, editor } building=common, active=connection;
    std::vector<HWND> pages[3];
    PaStream* testStream{};
    int testPos{},testRate{};
    HWND inputBar{},outputBar{};
    const size_t factoryCount=factory().size();
    std::string loadedWarning;
    Rig rig; PaStream* stream{}; int stride=1,channel=0;
    std::atomic<unsigned> xruns{};
    HWND make(const wchar_t* cls,const wchar_t* text,int x,int y,int width,int h,DWORD style,int id=0){
        HWND win=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,width,h,w,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(win,WM_SETFONT,(WPARAM)font,TRUE);if(id)ctl[id]=win;pages[building].push_back(win);return win;
    }
    HWND label(const wchar_t* s,int x,int y,int width,int h=20){return make(L"STATIC",s,x,y,width,h,SS_LEFT);}
    void button(int id,const wchar_t* s,int x,int y,int width,bool toggle=false){make(L"BUTTON",s,x,y,width,26,WS_TABSTOP|(toggle?BS_AUTOCHECKBOX:BS_OWNERDRAW),id);}
    void combo(int id,const wchar_t* s,int x,int y,int width){
        label(s,x,y,width);make(L"COMBOBOX",L"",x,y+20,width,260,CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,id);
    }
    void add(int id,const std::wstring& text,int value){
        auto i=SendMessageW(ctl[id],CB_ADDSTRING,0,(LPARAM)text.c_str());SendMessageW(ctl[id],CB_SETITEMDATA,i,value);
    }
    int val(int id){auto idx=SendMessageW(ctl[id],CB_GETCURSEL,0,0);return idx<0?-1:int(SendMessageW(ctl[id],CB_GETITEMDATA,idx,0));}
    void choose(int id,int item){SendMessageW(ctl[id],CB_SETCURSEL,item,0);}
    bool checked(int id){return SendMessageW(ctl[id],BM_GETCHECK,0,0)==BST_CHECKED;}
    void check(int id,bool on){SendMessageW(ctl[id],BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);}
    void say(std::wstring s){SetWindowTextW(status,s.c_str());}
    void load(){
        try{
            auto path=statePath();if(!fs::exists(path))return;
            auto bytes=readFile(path,2*1024*1024);auto j=Json::parse(bytes.begin(),bytes.end());
            if(j.at("version")!=1 && j.at("version")!=2)throw std::runtime_error("Unknown settings version");
            auto list=factory();for(auto& item:j.at("presets"))list.push_back(parse(item));
            auto stars=j.at("favorites").get<std::set<std::string>>(); auto index=j.at("selected").get<size_t>();
            if(j.at("version")==1 && index>=5)index+=factoryCount-5;
            // Reject malformed optional device fields before building UI controls.
            (void)j.value("rate",48000);(void)j.value("buffer",128);(void)j.value("channel",0);
            (void)j.value("exclusive",false);(void)j.value("input",std::string{});(void)j.value("output",std::string{});
            if(index>=list.size())throw std::runtime_error("Invalid selection");
            presets=std::move(list); favorites=std::move(stars); selected=index; saved=j;
        }catch(const std::exception&){loadedWarning="Saved settings could not be read. Factory presets loaded.";}
        edit=presets[selected];
    }
    void store(){
        Json list=Json::array();for(size_t i=factoryCount;i<presets.size();++i)list.push_back(serialize(presets[i]));
        Json j={{"version",2},{"selected",selected},{"presets",list},{"favorites",favorites},{"input",utf(title(ctl[Input]))},{"output",utf(title(ctl[Output]))},
                {"rate",val(Rate)},{"buffer",val(Buffer)},{"channel",val(Channel)},{"exclusive",checked(Exclusive)}};
        auto path=statePath();fs::create_directories(path.parent_path());auto temp=path;temp+=L".tmp";
        std::ofstream out(temp,std::ios::binary);out<<j.dump(2);out.close();if(!out || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not save settings.");
        saved=std::move(j);
    }
    void build(){
        font=CreateFontW(-16,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        heading=CreateFontW(-26,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        load();
        SendMessageW(label(L"ToneForge",22,16,205,36),WM_SETFONT,(WPARAM)heading,TRUE);
        button(ConnectPage,L"Подключение",248,20,155);button(TonePage,L"Редактор звука",414,20,160);
        label(L"ПРЕСЕТЫ",22,80,186);
        make(L"EDIT",L"",22,105,198,26,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,Search);
        SendMessageW(ctl[Search],EM_SETCUEBANNER,TRUE,(LPARAM)L"Песня или гитарист");
        button(Fave,L"Только избранные",22,139,198,true);
        make(L"LISTBOX",L"",22,178,198,239,LBS_NOTIFY|WS_TABSTOP|WS_VSCROLL|WS_BORDER,Library);
        button(Star,L"В избранном",22,425,198,true);
        subtitle=label(L"",248,72,625,40);SendMessageW(subtitle,WM_SETFONT,(WPARAM)heading,TRUE);
        assetInfo=label(L"",248,116,628);
        building=connection;
        combo(Input,L"Вход гитары",248,163,300);combo(Output,L"Выход наушников",564,163,310);
        combo(Channel,L"Канал гитары",248,235,125);combo(Rate,L"Частота",391,235,144);combo(Buffer,L"Буфер, сэмплы",554,235,132);
        add(Rate,L"48 000 Гц",48000);add(Rate,L"44 100 Гц",44100);choose(Rate,saved.value("rate",44100)==44100?1:0);
        int b=0;for(int n:{32,64,128,256,512}){add(Buffer,std::to_wstring(n),n);if(n==saved.value("buffer",256))choose(Buffer,b);++b;}
        button(Exclusive,L"Эксклюзивный WASAPI",248,307,230,true);check(Exclusive,saved.value("exclusive",false));
        button(HeadphoneTest,L"Проверить наушники",248,359,202);button(Refresh,L"Обновить устройства",465,359,202);
        label(L"Вход",248,433,65);inputBar=make(PROGRESS_CLASSW,L"",321,436,520,14,0);
        label(L"Выход",248,466,65);outputBar=make(PROGRESS_CLASSW,L"",321,469,520,14,0);
        for(auto bar:{inputBar,outputBar}){SendMessageW(bar,PBM_SETRANGE32,0,60);SendMessageW(bar,PBM_SETBARCOLOR,0,RGB(92,207,175));}
        building=editor;
        for(int i=0;i<9;++i){
            int x=248+(i%3)*212,y=153+(i/3)*57;
            label(knobNames[i],x,y,127);values[i]=label(L"",x+125,y,72);
            make(TRACKBAR_CLASSW,L"",x,y+19,194,25,TBS_NOTICKS|WS_TABSTOP,Knob+i);
            SendMessageW(ctl[Knob+i],TBM_SETRANGE,FALSE,MAKELONG(mins[i],maxs[i]));
        }
        button(Model,L"Модель NAM…",248,332,142);button(IR,L"Кабинет WAV…",401,332,150);
        button(Full,L"Кабинет в модели",570,332,174,true);button(Reset,L"Сброс",750,332,113);
        combo(Time,L"Задержка, мс",248,382,135);
        for(int t:{150,240,310,380,405,450,500})add(Time,std::to_wstring(t),t);
        button(Bypass,L"Обход эффектов",407,401,167,true);button(Tremolo,L"Тремоло",600,401,145,true);
        make(L"EDIT",L"",248,464,310,25,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,Name);
        SendMessageW(ctl[Name],EM_SETCUEBANNER,TRUE,(LPARAM)L"Имя личного пресета");
        SendMessageW(ctl[Name],EM_SETLIMITTEXT,64,0);button(Save,L"Сохранить пресет",572,463,190);
        building=common;
        button(Start,L"Включить звук",248,524,185);button(Stop,L"Остановить",447,524,138);
        button(Mute,L"Без звука",608,524,162,true);check(Mute,true);
        status=label(L"",22,575,851,42);readout=label(L"",22,621,851,24);
        page(connection);
        devices();update();loading=false;
        if(!loadedWarning.empty())say(wide(loadedWarning));
        SetTimer(w,1,125,nullptr);
    }
    void page(Page next){
        active=next;for(auto group:{connection,editor})for(auto item:pages[group])
            ShowWindow(item,group==next?SW_SHOW:SW_HIDE);
        InvalidateRect(ctl[ConnectPage],nullptr,TRUE);InvalidateRect(ctl[TonePage],nullptr,TRUE);
    }
    void drawButton(DRAWITEMSTRUCT& d){
        bool primary=d.CtlID==Start || (active==connection && d.CtlID==ConnectPage) || (active==editor && d.CtlID==TonePage);
        COLORREF fill=primary?RGB(109,217,184):RGB(57,67,76);
        if(d.itemState&ODS_SELECTED)fill=RGB(79,146,131);
        if(d.itemState&ODS_DISABLED)fill=RGB(46,51,55);
        SetDCBrushColor(d.hDC,fill);FillRect(d.hDC,&d.rcItem,(HBRUSH)GetStockObject(DC_BRUSH));
        SetBkMode(d.hDC,TRANSPARENT);SetTextColor(d.hDC,(d.itemState&ODS_DISABLED)?RGB(155,160,161):primary?RGB(15,37,31):RGB(245,246,243));
        SelectObject(d.hDC,font);auto name=title(d.hwndItem);DrawTextW(d.hDC,name.c_str(),-1,&d.rcItem,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        if(d.itemState&ODS_FOCUS){auto r=d.rcItem;InflateRect(&r,-3,-3);DrawFocusRect(d.hDC,&r);}
    }
    void match(int id,std::string name){
        if(!name.empty()){auto s=wide(name);auto idx=SendMessageW(ctl[id],CB_FINDSTRINGEXACT,-1,(LPARAM)s.c_str());if(idx>=0){choose(id,int(idx));return;}}
        choose(id,0);
    }
    void devices(){
        for(int id:{Input,Output})SendMessageW(ctl[id],CB_RESETCONTENT,0,0);
        if(paReady){Pa_Terminate();paReady=false;}
        auto err=Pa_Initialize(); paReady=err==paNoError;
        if(paReady)for(int api:{int(paCwASIO),int(paWASAPI),int(paMME)})for(int i=0;i<Pa_GetDeviceCount();i++){
            auto d=Pa_GetDeviceInfo(i);auto host=Pa_GetHostApiInfo(d->hostApi);if(host->type!=api)continue;
            std::wstring s=(api==paCwASIO?L"ASIO / ":api==paMME?L"MME / ":L"WASAPI / ")+wide(d->name);
            if(d->maxInputChannels && (api!=paWASAPI || PaWasapi_IsLoopback(i)!=1))add(Input,s,i);
            if(d->maxOutputChannels>=2)add(Output,s,i);
        }
        match(Input,saved.value("input",std::string{})); match(Output,saved.value("output",std::string{})); channels();
        say(val(Input)<0 || val(Output)<0?L"Подключите интерфейс и нажмите «Обновить устройства».":L"Выберите вход и выход. Убавьте громкость наушников, затем нажмите «Включить звук».");
    }
    void channels(){
        SendMessageW(ctl[Channel],CB_RESETCONTENT,0,0);
        if(val(Input)<0)return;
        auto d=Pa_GetDeviceInfo(val(Input));for(int i=0;i<d->maxInputChannels;++i)add(Channel,std::to_wstring(i+1),i);
        choose(Channel,std::clamp(saved.value("channel",0),0,d->maxInputChannels-1));
    }
    void list(){
        SendMessageW(ctl[Library],LB_RESETCONTENT,0,0);auto q=lower(title(ctl[Search]));
        for(size_t i=0;i<presets.size();++i){
            auto& p=presets[i];if(checked(Fave) && !favorites.count(p.name))continue;
            if(lower(wide(p.name+" "+p.artist)).find(q)==std::wstring::npos)continue;
            auto idx=SendMessageW(ctl[Library],LB_ADDSTRING,0,(LPARAM)wide(p.name).c_str());
            SendMessageW(ctl[Library],LB_SETITEMDATA,idx,i);if(i==selected)SendMessageW(ctl[Library],LB_SETCURSEL,idx,0);
        }
    }
    void displayParams(){
        for(int i=0;i<9;++i){
            SendMessageW(ctl[Knob+i],TBM_SETPOS,TRUE,edit.p[i]);
            auto s=std::to_wstring(edit.p[i])+(i<3||i==5?L" dB":L" %");SetWindowTextW(values[i],s.c_str());
        }
        rig.apply(edit);
    }
    void update(){
        list();displayParams();check(Tremolo,edit.tremolo);SetWindowTextW(subtitle,wide(edit.name).c_str());check(Star,favorites.count(edit.name));check(Full,edit.fullRig);
        for(int i=0;i<SendMessageW(ctl[Time],CB_GETCOUNT,0,0);++i)if(SendMessageW(ctl[Time],CB_GETITEMDATA,i,0)==edit.delayMs)choose(Time,i);
        const wchar_t* models[]={L"Comet",L"Forge",L"Basalt",L"Glass",L"Ember"};
        auto model=edit.modelPath.empty()?std::wstring(models[edit.model-101]):fs::u8path(edit.modelPath).filename().wstring();
        auto cab=edit.fullRig?L"Cabinet bypassed":(edit.irPath.empty()?std::wstring(edit.cab==106?L"Modern 4x12":L"Vintage 4x12"):fs::u8path(edit.irPath).filename().wstring());
        SetWindowTextW(assetInfo,(model+L"   /   "+cab+L"   /   "+wide(edit.artist)).c_str());
    }
    static int audio(const void* in,void* out,unsigned long n,const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags flags,void* ctx){
        auto& self=*static_cast<App*>(ctx);if(flags&(paInputOverflow|paOutputUnderflow))++self.xruns;
        auto mxcsr=_mm_getcsr();_mm_setcsr(mxcsr|0x8040);
        self.rig.render(static_cast<const float*>(in),static_cast<float*>(out),int(n),self.stride,self.channel);
        _mm_setcsr(mxcsr);return paContinue;
    }
    static int ping(const void*,void* out,unsigned long n,const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags,void* ctx){
        auto& app=*static_cast<App*>(ctx);auto dst=static_cast<float*>(out);
        const int length=app.testRate/2;
        for(unsigned long i=0;i<n;++i,++app.testPos){
            const int t=app.testPos;
            const float env=std::clamp(float(std::min(t,length-t))/(app.testRate*.02f),0.f,1.f);
            dst[2*i]=dst[2*i+1]=.025f*env*std::sin(float(t)*2764.60f/app.testRate);
        }
        return app.testPos>=length?paComplete:paContinue;
    }
    void closeTest(){
        if(testStream){Pa_AbortStream(testStream);Pa_CloseStream(testStream);testStream=nullptr;}
    }
    void headphoneTest(){
        if(stream){say(L"Остановите игру, чтобы отдельно проверить наушники.");return;}
        closeTest();int device=val(Output);auto d=Pa_GetDeviceInfo(device);
        if(!d)throw std::runtime_error("Сначала выберите выход наушников.");
        testPos=0;testRate=int(d->defaultSampleRate);
        PaStreamParameters out{device,2,paFloat32,d->defaultLowOutputLatency,nullptr};
        auto e=Pa_OpenStream(&testStream,nullptr,&out,testRate,paFramesPerBufferUnspecified,paClipOff,ping,this);
        if(e==paNoError)e=Pa_StartStream(testStream);
        if(e!=paNoError){closeTest();throw std::runtime_error(std::string("Выход наушников: ")+Pa_GetErrorText(e));}
        say(L"Тест наушников: тихий сигнал 440 Гц в обоих каналах.");
    }
    void stop(){
        closeTest();
        if(stream){rig.engine.control.mute=true;Sleep(45);Pa_AbortStream(stream);Pa_CloseStream(stream);stream=nullptr;}
        for(int id:{Input,Output,Channel,Buffer,Rate,Exclusive,Start,Refresh,HeadphoneTest})EnableWindow(ctl[id],TRUE);
        check(Mute,true);SetWindowTextW(readout,L"");
        for(auto bar:{inputBar,outputBar})SendMessageW(bar,PBM_SETPOS,0,0);
    }
    int mmePeer(int original,bool capture){
        // MME exposes truncated endpoint names. Only infer a match when unique.
        auto target=lower(wide(Pa_GetDeviceInfo(original)->name));int match=-1;
        for(int i=0;i<Pa_GetDeviceCount();++i){
            auto d=Pa_GetDeviceInfo(i);
            if(Pa_GetHostApiInfo(d->hostApi)->type!=paMME || (capture?d->maxInputChannels<=channel:d->maxOutputChannels<2))continue;
            auto n=lower(wide(d->name));if(n.size()<10 || !(target.starts_with(n)||n==target))continue;
            if(match>=0)return -1;
            match=i;
        }
        return match;
    }
    void selectValue(int id,int value){
        int count=int(SendMessageW(ctl[id],CB_GETCOUNT,0,0));
        for(int i=0;i<count;++i)if(SendMessageW(ctl[id],CB_GETITEMDATA,i,0)==value){choose(id,i);return;}
    }
    void start(bool stayMuted=false){
        stop();int a=val(Input),b=val(Output);
        auto di=Pa_GetDeviceInfo(a),doo=Pa_GetDeviceInfo(b);
        if(!di||!doo)throw std::runtime_error("Выберите вход гитары и выход наушников.");
        auto api=Pa_GetHostApiInfo(di->hostApi)->type;
        if(di->hostApi!=doo->hostApi || (api==paCwASIO && a!=b))throw std::runtime_error("Выберите один тип драйвера с обеих сторон. Для ASIO выберите одно устройство.");
        int requested=val(Rate),buffer=val(Buffer);channel=val(Channel);
        if(channel<0 || requested<=0 || buffer<=0)throw std::runtime_error("Выберите канал, частоту и буфер.");
        std::wstring detail;int actualRate=0; bool usingExclusive=false;
        auto attempt=[&](int inputId,int outputId,int rate,int channels,bool exclusive,bool convert){
            auto inDev=Pa_GetDeviceInfo(inputId),outDev=Pa_GetDeviceInfo(outputId);
            auto type=Pa_GetHostApiInfo(inDev->hostApi)->type;
            PaWasapiStreamInfo opts{};opts.size=sizeof(opts);opts.version=1;opts.hostApiType=paWASAPI;
            opts.flags=exclusive?paWinWasapiExclusive:paWinWasapiAutoConvert;
            void* info=type==paWASAPI && (exclusive||convert)?&opts:nullptr;
            double latency=double(buffer)/rate;
            bool shared=type!=paCwASIO && !exclusive;
            PaStreamParameters in{inputId,channels,paFloat32,shared?std::max(latency,inDev->defaultLowInputLatency):latency,info};
            PaStreamParameters out{outputId,2,paFloat32,shared?std::max(latency,outDev->defaultLowOutputLatency):latency,info};
            PaStream* candidate=nullptr;
            auto e=Pa_OpenStream(&candidate,&in,&out,rate,buffer,paClipOff,audio,this);
            if(e==paNoError){
                try{rig.prepare(edit,rate);}catch(...){Pa_CloseStream(candidate);throw;}
                stride=channels; rig.engine.control.mute=true;rig.engine.control.bypass=checked(Bypass);
                e=Pa_StartStream(candidate);
                if(e==paNoError){stream=candidate;actualRate=rate;usingExclusive=exclusive;return true;}
                Pa_CloseStream(candidate);
            }
            auto h=Pa_GetLastHostErrorInfo();
            detail=wide(Pa_GetErrorText(e))+L" ("+std::to_wstring(e)+L")";
            if(h && h->hostApiType==type && h->errorCode)detail+=L" / "+std::to_wstring(h->errorCode);
            return false;
        };
        auto tryPair=[&](int inId,int outId,bool wasapi){
            auto input=Pa_GetDeviceInfo(inId);
            int channels=std::max(channel+1,std::min(2,input->maxInputChannels));
            if(wasapi && checked(Exclusive) && attempt(inId,outId,requested,channels,true,false))return true;
            std::set<int> seen;
            for(int hz:{requested,int(input->defaultSampleRate),int(Pa_GetDeviceInfo(outId)->defaultSampleRate),44100,48000}){
                if((hz!=44100 && hz!=48000)||!seen.insert(hz).second)continue;
                if(attempt(inId,outId,hz,channels,false,false))return true;
            }
            return wasapi && attempt(inId,outId,requested,channels,false,true);
        };
        xruns=0;
        bool ok=tryPair(a,b,api==paWASAPI);
        if(!ok && api==paWASAPI){
            int mi=mmePeer(a,true),mo=mmePeer(b,false);
            if(mi>=0 && mo>=0 && tryPair(mi,mo,false)){
                int selectedChannel=channel;selectValue(Input,mi);channels();selectValue(Channel,selectedChannel);selectValue(Output,mo);ok=true;
            }
        }
        if(!ok){say(L"Не удалось открыть пару: "+detail+L". Проверьте наушники отдельно. Попробуйте MME для входа и выхода, закройте REAPER.");return;}
        selectValue(Rate,actualRate);check(Exclusive,usingExclusive);
        for(int id:{Input,Output,Channel,Buffer,Rate,Exclusive,Start,Refresh,HeadphoneTest})EnableWindow(ctl[id],FALSE);
        check(Mute,stayMuted);rig.engine.control.mute=stayMuted;
        say(L"Подключено · "+std::to_wstring(actualRate)+L" Гц. Сыграйте ноту и проверьте индикатор входа.");store();
    }
    void rebuild(){
        if(stream){bool wasMuted=checked(Mute);start(wasMuted);
            if(stream && !wasMuted)say(L"Пресет загружен. Звук включён.");}
        update();
    }
    void meter(){
        if(testStream && Pa_IsStreamActive(testStream)!=1)closeTest();
        if(!stream)return;
        if(Pa_IsStreamActive(stream)!=1){stop();say(L"Поток остановлен драйвером. Подключите интерфейс и обновите список устройств.");return;}
        auto inf=Pa_GetStreamInfo(stream);if(!inf)return;
        auto level=[](float x){return 20*std::log10(std::max(.00001f,x));};
        SendMessageW(inputBar,PBM_SETPOS,std::clamp(LONG(60+level(rig.engine.inPeak)),0L,60L),0);
        SendMessageW(outputBar,PBM_SETPOS,std::clamp(LONG(60+level(rig.engine.outPeak)),0L,60L),0);
        wchar_t s[280];swprintf(s,280,L"IN  %.1f dBFS     OUT  %.1f dBFS     CPU  %.1f %%     Driver I/O estimate  %.1f ms     Dropouts  %u",
            level(rig.engine.inPeak),level(rig.engine.outPeak),100*Pa_GetStreamCpuLoad(stream),1000*(inf->inputLatency+inf->outputLatency),xruns.load());
        SetWindowTextW(readout,s);
    }
    void cmd(int id,int code){
        if(loading)return;
        if(id==ConnectPage)page(connection);
        else if(id==TonePage)page(editor);
        else if(id==HeadphoneTest)headphoneTest();
        else if(id==Start)start();
        else if(id==Stop){stop();say(L"Звук остановлен.");}
        else if(id==Refresh){closeTest();devices();}
        else if(id==Input && code==CBN_SELCHANGE)channels();
        else if(id==Mute){rig.engine.control.mute=checked(Mute);if(stream)say(checked(Mute)?L"Output muted.":L"Audio running.");}
        else if(id==Tremolo){edit.tremolo=checked(Tremolo);rig.apply(edit);}
        else if(id==Bypass)rig.engine.control.bypass=checked(Bypass);
        else if((id==Search && code==EN_CHANGE)||id==Fave)list();
        else if(id==Library && code==LBN_SELCHANGE){
            auto row=SendMessageW(ctl[id],LB_GETCURSEL,0,0);if(row<0)return;
            selected=SendMessageW(ctl[id],LB_GETITEMDATA,row,0);edit=presets[selected];SetWindowTextW(ctl[Name],L"");rebuild();store();
        }else if(id==Star){if(checked(Star))favorites.insert(edit.name);else favorites.erase(edit.name);list();store();}
        else if(id==Time && code==CBN_SELCHANGE){edit.delayMs=val(Time);rebuild();}
        else if(id==Full){edit.fullRig=checked(Full);rebuild();}
        else if(id==Reset){edit=presets[selected];rebuild();}
        else if(id==Model || id==IR){
            wchar_t path[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=path;dialog.nMaxFile=32768;
            dialog.lpstrFilter=id==Model?L"NAM model\0*.nam\0\0":L"WAV cabinet impulse\0*.wav\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
            if(GetOpenFileNameW(&dialog)){
                auto candidate=edit;if(id==Model)candidate.modelPath=utf(path);else{candidate.irPath=utf(path);candidate.fullRig=false;}
                Rig validation;validation.prepare(candidate,val(Rate));edit=std::move(candidate);rebuild();
            }
        }else if(id==Save){
            auto name=utf(title(ctl[Name]));if(name.empty())throw std::runtime_error("Enter a name for your personal preset.");
            auto it=std::find_if(presets.begin(),presets.end(),[&](const auto& p){return lower(wide(p.name))==lower(wide(name));});
            if(it!=presets.end() && size_t(it-presets.begin())!=selected)throw std::runtime_error("Name already exists. Choose a new name.");
            if(it!=presets.end() && selected<factoryCount)throw std::runtime_error("Use a new name for a factory preset copy.");
            edit.name=name;if(it==presets.end()){selected=presets.size();presets.push_back(edit);}else *it=edit;
            store();update();say(L"Personal preset saved.");
        }
    }
};
App* app{};
LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    try{
        switch(msg){
        case WM_CREATE:app->w=w;app->build();return 0;
        case WM_DRAWITEM:app->drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;
        case WM_COMMAND:app->cmd(LOWORD(wp),HIWORD(wp));return 0;
        case WM_HSCROLL:
            if(lp){int i=GetDlgCtrlID((HWND)lp)-Knob;if(i>=0 && i<9){app->edit.p[i]=int(SendMessageW((HWND)lp,TBM_GETPOS,0,0));app->displayParams();}}return 0;
        case WM_TIMER:app->meter();return 0;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN: case WM_CTLCOLORLISTBOX:case WM_CTLCOLOREDIT:{
            auto dc=(HDC)wp;bool field=msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLOREDIT;
            SetTextColor(dc,RGB(233,233,226));SetBkColor(dc,field?RGB(43,46,50):RGB(28,30,33));return (LRESULT)(field?app->panel:app->bg);}
        case WM_CLOSE:app->stop();try{app->store();}catch(const std::exception& e){MessageBoxW(w,wide(e.what()).c_str(),L"Settings",MB_OK);}DestroyWindow(w);return 0;
        case WM_DESTROY:KillTimer(w,1);if(app->paReady)Pa_Terminate();PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){if(app->status)app->say(wide(e.what()));else MessageBoxW(w,wide(e.what()).c_str(),L"ToneForge",MB_OK);return 0;}
    return DefWindowProcW(w,msg,wp,lp);
}
}
int WINAPI WinMain(HINSTANCE h,HINSTANCE,LPSTR command,int show){
    if(std::string(command)=="--self-test")return verify();
    if(std::string(command).starts_with("--render")){
        int n=0;auto args=CommandLineToArgvW(GetCommandLineW(),&n);
        if(!args)return 2;
        struct FreeArgs{wchar_t** p;~FreeArgs(){LocalFree(p);}} cleanup{args};
        try{
            if(n!=5)throw std::runtime_error("Expected --render input.wav output.wav preset-name");
            auto choices=factory();auto name=utf(args[4]);
            auto selected=std::find_if(choices.begin(),choices.end(),[&](const auto& p){return p.name==name;});
            if(selected==choices.end())throw std::runtime_error("Unknown factory preset.");
            renderWav(args[2],args[3],*selected);return 0;
        }catch(const std::exception& e){std::ofstream("toneforge-render-error.txt")<<e.what();return 1;}
    }
    if(std::string(command)=="--ui-smoke")show=SW_SHOWNORMAL;
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\ToneForge-Desktop");
    if(GetLastError()==ERROR_ALREADY_EXISTS){if(auto existing=FindWindowW(L"ToneForgeMain",nullptr))SetForegroundWindow(existing);return 0;}
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES|ICC_PROGRESS_CLASS};InitCommonControlsEx(&init);
    App state; app=&state; WNDCLASSW cls{};cls.hInstance=h;cls.hCursor=LoadCursor(nullptr,IDC_ARROW);cls.lpszClassName=L"ToneForgeMain";cls.hbrBackground=app->bg;cls.lpfnWndProc=windowProc;
    if(!RegisterClassW(&cls))return 2;
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;RECT rect{0,0,896,654};AdjustWindowRect(&rect,style,FALSE);
    auto win=CreateWindowW(cls.lpszClassName,L"ToneForge | Personal guitar processor",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,h,nullptr);
    if(!win)return 3;ShowWindow(win,show);UpdateWindow(win);
    if(std::string(command)=="--ui-smoke"){
        bool ok=IsWindowVisible(win)&&SendMessageW(app->ctl[Library],LB_GETCOUNT,0,0)>=5 && app->checked(Mute);
        // Use a fresh temporary AppData root for the persistence check; leave user settings untouched.
        auto temp=fs::temp_directory_path()/("ToneForge-ui-"+std::to_string(GetCurrentProcessId()));
        if(!fs::create_directory(temp))return 5;
        SetEnvironmentVariableW(L"LOCALAPPDATA",temp.c_str());
        try{
            if(!IsWindowVisible(app->ctl[Input]) || IsWindowVisible(app->ctl[Model]))ok=false;
            app->cmd(TonePage,BN_CLICKED);
            if(IsWindowVisible(app->ctl[Input]) || !IsWindowVisible(app->ctl[Model]))ok=false;
            SetWindowTextW(app->ctl[Search],L"Buckley");
            ok=ok && SendMessageW(app->ctl[Library],LB_GETCOUNT,0,0)==2;
            SetWindowTextW(app->ctl[Search],L"synyster");
            ok=ok && SendMessageW(app->ctl[Library],LB_GETCOUNT,0,0)==2;
            SetWindowTextW(app->ctl[Search],L"");
            app->selected=0;app->edit=app->presets[0];
            app->edit.p[4]=27;
            SetWindowTextW(app->ctl[Name],L"Smoke test lead");
            app->cmd(Save,BN_CLICKED);app->check(Star,true);app->cmd(Star,BN_CLICKED);
            App restored;restored.load();
            ok=ok && restored.edit.name=="Smoke test lead" && restored.edit.p[4]==27 && restored.favorites.count("Smoke test lead");
            auto old=restored.saved;old["version"]=1;old["selected"]=5;
            {std::ofstream file(statePath());file<<old.dump();}
            App migrated;migrated.load();ok=ok && migrated.edit.name=="Smoke test lead";
            app->testRate=48000;app->testPos=0;
            std::array<float,512> tone{};int blocks=0;
            for(;blocks<100 && App::ping(nullptr,tone.data(),256,nullptr,0,app)==paContinue;++blocks){
                for(int i=0;i<256;++i)if(tone[2*i]!=tone[2*i+1] || std::abs(tone[2*i])>.026f)ok=false;
            }
            ok=ok && blocks==93;
        }catch(const std::exception&){ok=false;}
        std::error_code ignored;fs::remove_all(temp,ignored);
        DestroyWindow(win);return ok?0:4;
    }
    MSG m;while(GetMessageW(&m,nullptr,0,0)>0){if(!IsDialogMessageW(win,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    CloseHandle(instance);return int(m.wParam);
}
