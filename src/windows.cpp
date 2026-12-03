#define DR_WAV_IMPLEMENTATION
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "verify.hpp"
#include "studio.hpp"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace tf{
std::span<const unsigned char> resource(int id){
    auto r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
    if(!r)throw std::runtime_error("Missing bundled tone asset");
    return {static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,r))),SizeofResource(nullptr,r)};
}
}
using namespace tf;
using Microsoft::WRL::ComPtr;
namespace {
struct Graphics{
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Texture2D> back,canvas;ComPtr<ID3D11RenderTargetView> target;
    unsigned w{},h{};
    void init(HWND window){
        DXGI_SWAP_CHAIN_DESC desc{};desc.BufferCount=1;desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.OutputWindow=window;desc.SampleDesc.Count=1;desc.Windowed=TRUE;
        HRESULT hr=E_FAIL;
        for(auto type:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP}){
            hr=D3D11CreateDeviceAndSwapChain(nullptr,type,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&desc,&swap,&device,nullptr,&context);
            if(SUCCEEDED(hr))break;
        }
        if(FAILED(hr))throw std::runtime_error("Direct3D 11 failed (including software renderer)");
    }
    void resize(unsigned width,unsigned height){
        if(w==width && h==height)return;
        context->OMSetRenderTargets(0,nullptr,nullptr);target.Reset();canvas.Reset();back.Reset();
        if(FAILED(swap->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0))||FAILED(swap->GetBuffer(0,IID_PPV_ARGS(&back))))throw std::runtime_error("Window surface unavailable");
        D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);desc.BindFlags=D3D11_BIND_RENDER_TARGET;desc.MiscFlags=0;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&canvas))||FAILED(device->CreateRenderTargetView(canvas.Get(),nullptr,&target)))throw std::runtime_error("Render surface unavailable");
        w=width;h=height;
    }
    void paint(bool full,float bottom){
        auto data=ui::GetDrawData();auto t=target.Get();context->OMSetRenderTargets(1,&t,nullptr);
        if(full){const float c[]={.0627f,.0667f,.0784f,1};context->ClearRenderTargetView(t,c);}
        else for(auto list:data->CmdLists)for(auto& cmd:list->CmdBuffer)cmd.ClipRect.y=std::min(cmd.ClipRect.w,std::max(cmd.ClipRect.y,bottom));
        ImGui_ImplDX11_RenderDrawData(data);context->OMSetRenderTargets(0,nullptr,nullptr);
        context->CopyResource(back.Get(),canvas.Get());swap->Present(1,0);
    }
    void snapshot(const char* file){
        D3D11_TEXTURE2D_DESC desc{};canvas->GetDesc(&desc);desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.Usage=D3D11_USAGE_STAGING;
        ComPtr<ID3D11Texture2D> tex;if(FAILED(device->CreateTexture2D(&desc,nullptr,&tex)))throw std::runtime_error("Screenshot allocation");
        context->CopyResource(tex.Get(),canvas.Get());D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(context->Map(tex.Get(),0,D3D11_MAP_READ,0,&map)))throw std::runtime_error("Screenshot read");
        BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};fh.bfType=0x4D42;fh.bfOffBits=sizeof(fh)+sizeof(ih);fh.bfSize=fh.bfOffBits+w*h*4;
        ih.biSize=sizeof(ih);ih.biWidth=w;ih.biHeight=-LONG(h);ih.biPlanes=1;ih.biBitCount=32;
        std::ofstream f(file,std::ios::binary);f.write((char*)&fh,sizeof(fh));f.write((char*)&ih,sizeof(ih));std::vector<unsigned char> row(w*4);
        for(unsigned y=0;y<h;y++){memcpy(row.data(),(char*)map.pData+y*map.RowPitch,row.size());for(unsigned x=0;x<w;x++)std::swap(row[4*x],row[4*x+2]);f.write((char*)row.data(),row.size());}
        context->Unmap(tex.Get(),0);
    }
};
Studio* studio{};bool repaint=true;
LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_DPICHANGED){auto r=(RECT*)lp;SetWindowPos(win,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);repaint=true;return 0;}
    if(msg==WM_GETMINMAXINFO){auto m=(MINMAXINFO*)lp;m->ptMinTrackSize={600,studio&&studio->quick?295L:400L};return 0;}
    if(msg==WM_CLOSE && studio && !IsIconic(win)&&!IsZoomed(win))GetWindowRect(win,&studio->bounds);
    if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){PAINTSTRUCT ps{};BeginPaint(win,&ps);EndPaint(win,&ps);repaint=true;return 0;}
    if(msg==WM_SIZE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||(msg>=WM_KEYFIRST&&msg<=WM_KEYLAST)||(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST)||msg==WM_MOUSELEAVE)repaint=true;
    if(ImGui_ImplWin32_WndProcHandler(win,msg,wp,lp))return 1;
    return DefWindowProcW(win,msg,wp,lp);
}
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void smokeState(Studio& s){
    s.selected=5;s.edit=s.bank[5];s.edit.p[0]=-8;s.saveAs("Smoke / Glass",false);s.flipFavorite();s.sidebar=305;s.library=false;s.store();
    Studio reload;reload.load();check(reload.edit.name=="Smoke / Glass" && reload.edit.p[0]==-8&&reload.stars.count(reload.edit.name)&&!reload.library && reload.sidebar==305,"Persistence");
    reload.saveAs("Renamed",true);reload.remove();check(int(reload.bank.size())==reload.stock,"Preset CRUD");
    s.remove();s.select(0);s.library=true;s.sidebar=250;s.view=0;s.quick=false;s.stage=AmpStage;
    PitchProbe probe;probe.wanted=true;std::array<float,4096> sine{};
    for(int i=0;i<4096;i++)sine[i]=.2f*std::sin(i*6.2831853f*110/48000);
    probe.capture(sine.data(),4096,1,0);check(std::abs(probe.read(48000)-110)<1,"Tuner A2");
    s.audio.outputPair=2;auto r=s.audio.asioRouting();check(r.channelSelectors[0]==2&&r.channelSelectors[1]==3,"ASIO pair 3/4");s.audio.outputPair=0;
}
int run(HINSTANCE instance,bool smoke){
    ImGui_ImplWin32_EnableDpiAwareness();Studio state;studio=&state;
    if(smoke){auto dir=fs::temp_directory_path()/("ToneForge-studio-"+std::to_string(GetCurrentProcessId()));fs::create_directories(dir);SetEnvironmentVariableW(L"LOCALAPPDATA",dir.c_str());}
    try{state.load();}catch(const std::exception& e){state.infoMessage=e.what();}
    if(smoke)smokeState(state);
    WNDCLASSW cls{};cls.hInstance=instance;cls.hCursor=LoadCursor(nullptr,IDC_ARROW);cls.lpszClassName=L"ToneForgeStudio";cls.lpfnWndProc=proc;RegisterClassW(&cls);
    auto r=state.bounds;RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    if(r.right-r.left<550||r.bottom-r.top<260||!MonitorFromRect(&r,MONITOR_DEFAULTTONULL)){
        r.left=work.left+12;r.top=work.top+12;r.right=std::min(work.right-8,r.left+(state.quick?820:1160));r.bottom=std::min(work.bottom-8,r.top+(state.quick?344:742));}
    auto win=CreateWindowW(cls.lpszClassName,L"ToneForge Studio",WS_OVERLAPPEDWINDOW,r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
    if(!win)throw std::runtime_error("Cannot create ToneForge window");state.window=win;
    Graphics gfx;gfx.init(win);IMGUI_CHECKVERSION();ui::CreateContext();auto& io=ui::GetIO();io.IniFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    wchar_t sys[MAX_PATH]{};GetWindowsDirectoryW(sys,MAX_PATH);auto fonts=fs::path(sys)/L"Fonts";
    ImFontGlyphRangesBuilder glyphs;glyphs.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    glyphs.AddText("−—–…→×·");ImVector<ImWchar> ranges;glyphs.BuildRanges(&ranges);
    auto font=[&](const char* name,float size){auto f=fonts/name;return fs::exists(f)?io.Fonts->AddFontFromFileTTF(f.string().c_str(),size,nullptr,ranges.Data):nullptr;};
    io.FontDefault=font("segoeui.ttf",16);state.display=font("seguisb.ttf",28);state.mono=font("consola.ttf",14);
    ImGui_ImplWin32_Init(win);ImGui_ImplDX11_Init(gfx.device.Get(),gfx.context.Get());ShowWindow(win,SW_SHOW);
    auto draw=[&](bool full,float dpi){
        RECT a{};GetClientRect(win,&a);if(!a.right||!a.bottom)return;
        gfx.resize(a.right,a.bottom);
        float scale=std::clamp(std::min({dpi,a.right/660.f,a.bottom/(state.quick?285.f:455.f)}),.72f,2.f);
        if(state.scale!=scale||!state.changed){state.theme(scale);full=true;state.changed=true;}
        ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ui::NewFrame();state.frame();ui::Render();gfx.paint(full,state.statusY);
    };
    state.changed=false;
    if(smoke){
        for(auto [width,height]:{std::pair{1280,720},{1366,768},{1920,1080},{2560,1440},{3840,2160}})for(float dpi:{1.f,2.f}){
            SetWindowPos(win,nullptr,0,0,width,height,SWP_NOZORDER);draw(true,dpi);draw(true,dpi);
            check(state.statusY<io.DisplaySize.y,"Status bar clipped");
            if(width==1280&&dpi==1)gfx.snapshot("studio-preview.bmp");
        }
        state.stage=Drive;draw(true,2);state.view=1;draw(true,2);state.view=2;draw(true,2);state.view=0;state.quickMode();draw(true,1);state.quickMode();
    }else{
        MSG msg{};bool done=false;ULONGLONG last=0;int settle=3;
        while(!done){
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){done=true;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}
            if(done)break;auto now=GetTickCount64();if(repaint){settle=3;repaint=false;}
            bool live=state.audio.stream||state.audio.testStream;
            if(!IsIconic(win)&&(settle>0||(live&&now-last>=83))){
                bool full=settle>0||state.view==1||state.view==2||ui::IsAnyItemActive();
                draw(full,ImGui_ImplWin32_GetDpiScaleForHwnd(win));if(settle>0)--settle;last=now;
            }
            MsgWaitForMultipleObjectsEx(0,nullptr,settle?12:live?83:INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        state.window=nullptr;state.store();
    }
    ImGui_ImplDX11_Shutdown();ImGui_ImplWin32_Shutdown();ui::DestroyContext();DestroyWindow(win);return 0;
}
}
int WINAPI WinMain(HINSTANCE h,HINSTANCE,LPSTR args,int){
    bool smoke=std::string(args)=="--ui-smoke";
    try{
        if(std::string(args)=="--self-test")return verify();
        if(std::string(args).starts_with("--render")){
            int n=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&n);if(!argv)return 2;
            struct Free{wchar_t** p;~Free(){LocalFree(p);}}cleanup{argv};
            if(n!=5)throw std::runtime_error("Expected --render input.wav output.wav preset");
            for(auto& p:factory())if(p.name==utf(argv[4])){renderWav(argv[2],argv[3],p);return 0;}
            throw std::runtime_error("Unknown factory preset");
        }
        auto lock=CreateMutexW(nullptr,FALSE,L"Local\\ToneForge-Desktop");
        if(GetLastError()==ERROR_ALREADY_EXISTS){if(auto win=FindWindowW(L"ToneForgeStudio",nullptr))SetForegroundWindow(win);return 0;}
        int result=run(h,smoke);CloseHandle(lock);return result;
    }catch(const std::exception& e){std::ofstream("toneforge-error.txt")<<e.what();if(!smoke && !*args)MessageBoxW(nullptr,wide(e.what()).c_str(),L"ToneForge",MB_OK);return 1;}
}
