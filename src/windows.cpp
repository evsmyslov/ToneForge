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
enum Id {Search=10,Library,Fave,Name,Save,Star,Input,Output,Channel,Rate,Buffer,Exclusive,Start,Stop,Mute,Bypass,Model,IR,Full,Reset,Refresh,Time,Tremolo,Knob=100};
const wchar_t* knobNames[]={L"Input trim",L"Output level",L"Drive",L"EQ brightness",L"Delay mix",L"Gate threshold",L"Compression",L"Mod depth",L"Room reverb"};
struct App{
    HWND w{},ctl[150]{},values[9]{},subtitle{},status{},readout{},assetInfo{};
    HFONT font{},heading{}; HBRUSH bg=CreateSolidBrush(RGB(28,30,33)),panel=CreateSolidBrush(RGB(43,46,50));
    std::vector<Preset> presets=factory(); size_t selected{};
    Preset edit=presets[0];
    std::set<std::string> favorites;
    Json saved=Json::object(); bool loading=true,paReady=false;
    std::string loadedWarning;
    Rig rig; PaStream* stream{}; int stride=1,channel=0;
    std::atomic<unsigned> xruns{};
    HWND make(const wchar_t* cls,const wchar_t* text,int x,int y,int width,int h,DWORD style,int id=0){
        HWND win=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,width,h,w,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(win,WM_SETFONT,(WPARAM)font,TRUE);if(id)ctl[id]=win;return win;
    }
    HWND label(const wchar_t* s,int x,int y,int width,int h=20){return make(L"STATIC",s,x,y,width,h,SS_LEFT);}
    void button(int id,const wchar_t* s,int x,int y,int width,bool toggle=false){make(L"BUTTON",s,x,y,width,26,WS_TABSTOP|(toggle?BS_AUTOCHECKBOX:BS_PUSHBUTTON),id);}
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
            if(j.at("version")!=1)throw std::runtime_error("Unknown settings version");
            auto list=factory();for(auto& item:j.at("presets"))list.push_back(parse(item));
            auto stars=j.at("favorites").get<std::set<std::string>>(); auto index=j.at("selected").get<size_t>();
            // Reject malformed optional device fields before building UI controls.
            (void)j.value("rate",48000);(void)j.value("buffer",128);(void)j.value("channel",0);
            (void)j.value("exclusive",false);(void)j.value("input",std::string{});(void)j.value("output",std::string{});
            if(index>=list.size())throw std::runtime_error("Invalid selection");
            presets=std::move(list); favorites=std::move(stars); selected=index; saved=j;
        }catch(const std::exception&){loadedWarning="Saved settings could not be read. Factory presets loaded.";}
        edit=presets[selected];
    }
    void store(){
        Json list=Json::array();for(size_t i=5;i<presets.size();++i)list.push_back(serialize(presets[i]));
        Json j={{"version",1},{"selected",selected},{"presets",list},{"favorites",favorites},{"input",utf(title(ctl[Input]))},{"output",utf(title(ctl[Output]))},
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
        SendMessageW(label(L"ToneForge",18,13,215,36),WM_SETFONT,(WPARAM)heading,TRUE);
        label(L"Preset library",18,63,200);make(L"EDIT",L"",18,86,206,25,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,Search);
        SendMessageW(ctl[Search],EM_SETCUEBANNER,TRUE,(LPARAM)L"Find song or artist");
        button(Fave,L"Favorites only",18,120,190,true);
        make(L"LISTBOX",L"",18,153,206,201,LBS_NOTIFY|WS_TABSTOP|WS_VSCROLL|WS_BORDER,Library);
        button(Star,L"Favorite",18,359,206,true);
        label(L"Personal preset name",18,405,206);make(L"EDIT",L"",18,428,206,24,WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP,Name);
        SendMessageW(ctl[Name],EM_SETLIMITTEXT,64,0);button(Save,L"Save personal preset",18,461,206);
        subtitle=label(L"",248,13,622,38);SendMessageW(subtitle,WM_SETFONT,(WPARAM)heading,TRUE);
        label(L"Gate  /  Compressor  /  Drive  /  NAM  /  Cabinet  /  EQ  /  Modulation  /  Space",248,54,640);
        for(int i=0;i<9;++i){
            int x=248+(i%3)*214,y=89+(i/3)*68;
            label(knobNames[i],x,y,140);values[i]=label(L"",x+139,y,65);
            make(TRACKBAR_CLASSW,L"",x,y+20,191,27,TBS_NOTICKS|WS_TABSTOP,Knob+i);
            SendMessageW(ctl[Knob+i],TBM_SETRANGE,FALSE,MAKELONG(mins[i],maxs[i]));
        }
        button(Model,L"Load NAM...",248,295,110);button(IR,L"Load WAV IR...",365,295,128);
        button(Full,L"Cab in model",504,295,132,true);button(Reset,L"Restore preset",647,295,137);
        assetInfo=label(L"",248,329,640);
        combo(Time,L"Delay time (ms)",248,359,124);
        for(int t:{150,240,310,380,405,450,500})add(Time,std::to_wstring(t),t);
        button(Bypass,L"Bypass FX",395,380,115,true);button(Mute,L"Mute",525,380,100,true);check(Mute,true);button(Tremolo,L"Tremolo mode",635,380,175,true);
        combo(Input,L"Guitar input",248,436,302);combo(Output,L"Headphone output",563,436,305);
        combo(Channel,L"Input channel",248,502,105);combo(Rate,L"Sample rate",366,502,112);combo(Buffer,L"Buffer (frames)",490,502,120);
        add(Rate,L"48000 Hz",48000);add(Rate,L"44100 Hz",44100);choose(Rate,saved.value("rate",48000)==44100?1:0);
        int b=0;for(int n:{32,64,128,256,512}){add(Buffer,std::to_wstring(n),n);if(n==saved.value("buffer",128))choose(Buffer,b);++b;}
        button(Exclusive,L"WASAPI exclusive",628,522,178,true);check(Exclusive,saved.value("exclusive",false));
        button(Start,L"Start audio",248,572,144);button(Stop,L"Stop",402,572,95);button(Refresh,L"Rescan devices",510,572,150);
        status=label(L"",18,622,858,41);readout=label(L"",18,670,860,28);
        devices();update();loading=false;
        if(!loadedWarning.empty())say(wide(loadedWarning));
        SetTimer(w,1,125,nullptr);
    }
    void match(int id,std::string name){
        if(!name.empty()){auto s=wide(name);auto idx=SendMessageW(ctl[id],CB_FINDSTRINGEXACT,-1,(LPARAM)s.c_str());if(idx>=0){choose(id,int(idx));return;}}
        choose(id,0);
    }
    void devices(){
        for(int id:{Input,Output})SendMessageW(ctl[id],CB_RESETCONTENT,0,0);
        if(paReady){Pa_Terminate();paReady=false;}
        auto err=Pa_Initialize(); paReady=err==paNoError;
        if(paReady)for(int api:{int(paCwASIO),int(paWASAPI)})for(int i=0;i<Pa_GetDeviceCount();i++){
            auto d=Pa_GetDeviceInfo(i);auto host=Pa_GetHostApiInfo(d->hostApi);if(host->type!=api)continue;
            std::wstring s=(api==paCwASIO?L"ASIO / ":L"WASAPI / ")+wide(d->name);
            if(d->maxInputChannels)add(Input,s,i);
            if(d->maxOutputChannels>=2)add(Output,s,i);
        }
        match(Input,saved.value("input",std::string{})); match(Output,saved.value("output",std::string{})); channels();
        say(val(Input)<0 || val(Output)<0?L"Connect an interface with an input and stereo output, then rescan.":L"Select your interface on both sides, then start audio. Output starts muted.");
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
    void stop(){
        if(stream){rig.engine.control.mute=true;Sleep(45);Pa_AbortStream(stream);Pa_CloseStream(stream);stream=nullptr;}
        for(int id:{Input,Output,Channel,Buffer,Rate,Exclusive,Start,Refresh})EnableWindow(ctl[id],TRUE);
        check(Mute,true);SetWindowTextW(readout,L"");
    }
    void start(){
        stop();
        int a=val(Input),b=val(Output); if(a<0||b<0)throw std::runtime_error("Select guitar input and stereo output.");
        auto di=Pa_GetDeviceInfo(a),doo=Pa_GetDeviceInfo(b);
        auto api=Pa_GetHostApiInfo(di->hostApi)->type;
        if(di->hostApi!=doo->hostApi || (api==paCwASIO && a!=b))throw std::runtime_error("Select the same interface and driver type on both sides.");
        int rate=val(Rate),buffer=val(Buffer); channel=val(Channel);
        if(channel<0 || rate<=0 || buffer<=0)throw std::runtime_error("Select a channel, sample rate and buffer.");
        stride=channel+1;
        PaWasapiStreamInfo exclusive{};exclusive.size=sizeof(exclusive);exclusive.version=1;exclusive.hostApiType=paWASAPI;exclusive.flags=paWinWasapiExclusive;
        void* info=api==paWASAPI && checked(Exclusive)?&exclusive:nullptr;
        double latency=double(buffer)/rate;
        PaStreamParameters input{a,stride,paFloat32,latency,info},output{b,2,paFloat32,latency,info};
        auto e=Pa_IsFormatSupported(&input,&output,rate);
        if(e!=paFormatIsSupported)throw std::runtime_error(std::string(Pa_GetErrorText(e))+". Try the interface rate or shared WASAPI.");
        rig.prepare(edit,rate);rig.engine.control.mute=true;rig.engine.control.bypass=checked(Bypass);
        PaStream* opened=nullptr;e=Pa_OpenStream(&opened,&input,&output,rate,buffer,paClipOff,audio,this);
        if(e!=paNoError)throw std::runtime_error(std::string(Pa_GetErrorText(e))+". Try 256 frames or shared WASAPI.");
        stream=opened;xruns=0;e=Pa_StartStream(stream);
        if(e!=paNoError){stop();throw std::runtime_error(Pa_GetErrorText(e));}
        for(int id:{Input,Output,Channel,Buffer,Rate,Exclusive,Start,Refresh})EnableWindow(ctl[id],FALSE);
        say(L"Audio running. Play a note to check input, then turn off Mute.");store();
    }
    void rebuild(){
        if(stream){bool wasMuted=checked(Mute);start();check(Mute,wasMuted);rig.engine.control.mute=wasMuted;
            if(!wasMuted)say(L"Audio running. Preset loaded.");}
        update();
    }
    void meter(){
        if(!stream)return;
        if(Pa_IsStreamActive(stream)!=1){stop();say(L"Audio device stopped. Reconnect and rescan.");return;}
        auto inf=Pa_GetStreamInfo(stream);if(!inf)return;
        auto level=[](float x){return 20*std::log10(std::max(.00001f,x));};
        wchar_t s[280];swprintf(s,280,L"IN  %.1f dBFS     OUT  %.1f dBFS     CPU  %.1f %%     Driver I/O estimate  %.1f ms     Dropouts  %u",
            level(rig.engine.inPeak),level(rig.engine.outPeak),100*Pa_GetStreamCpuLoad(stream),1000*(inf->inputLatency+inf->outputLatency),xruns.load());
        SetWindowTextW(readout,s);
    }
    void cmd(int id,int code){
        if(loading)return;
        if(id==Start)start();
        else if(id==Stop){stop();say(L"Audio stopped.");}
        else if(id==Refresh)devices();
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
            if(it!=presets.end() && selected<5)throw std::runtime_error("Use a new name for a factory preset copy.");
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
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_BAR_CLASSES};InitCommonControlsEx(&init);
    App state; app=&state; WNDCLASSW cls{};cls.hInstance=h;cls.hCursor=LoadCursor(nullptr,IDC_ARROW);cls.lpszClassName=L"ToneForgeMain";cls.hbrBackground=app->bg;cls.lpfnWndProc=windowProc;
    if(!RegisterClassW(&cls))return 2;
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;RECT rect{0,0,896,708};AdjustWindowRect(&rect,style,FALSE);
    auto win=CreateWindowW(cls.lpszClassName,L"ToneForge | Personal guitar processor",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,h,nullptr);
    if(!win)return 3;ShowWindow(win,show);UpdateWindow(win);
    if(std::string(command)=="--ui-smoke"){
        bool ok=IsWindowVisible(win)&&SendMessageW(app->ctl[Library],LB_GETCOUNT,0,0)>=5 && app->checked(Mute);
        // Use a fresh temporary AppData root for the persistence check; leave user settings untouched.
        auto temp=fs::temp_directory_path()/("ToneForge-ui-"+std::to_string(GetCurrentProcessId()));
        if(!fs::create_directory(temp))return 5;
        SetEnvironmentVariableW(L"LOCALAPPDATA",temp.c_str());
        try{
            SetWindowTextW(app->ctl[Search],L"synyster");
            ok=ok && SendMessageW(app->ctl[Library],LB_GETCOUNT,0,0)==2;
            SetWindowTextW(app->ctl[Search],L"");
            app->selected=0;app->edit=app->presets[0];
            app->edit.p[4]=27;
            SetWindowTextW(app->ctl[Name],L"Smoke test lead");
            app->cmd(Save,BN_CLICKED);app->check(Star,true);app->cmd(Star,BN_CLICKED);
            App restored;restored.load();
            ok=ok && restored.edit.name=="Smoke test lead" && restored.edit.p[4]==27 && restored.favorites.count("Smoke test lead");
        }catch(const std::exception&){ok=false;}
        std::error_code ignored;fs::remove_all(temp,ignored);
        DestroyWindow(win);return ok?0:4;
    }
    MSG m;while(GetMessageW(&m,nullptr,0,0)>0){if(!IsDialogMessageW(win,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    CloseHandle(instance);return int(m.wParam);
}
