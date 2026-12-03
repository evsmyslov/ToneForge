#pragma once
#include "rig.hpp"
#include "pitch.hpp"
#include <windows.h>
#include <portaudio.h>
#include <pa_win_wasapi.h>
#include <pa_cwasio.h>
#include <xmmintrin.h>
#include <set>
namespace tf {
std::wstring wide(const std::string& s){
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);
    std::wstring w(n,0); MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n); return w;
}
std::string utf(const std::wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,0); WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr); return out;
}
inline std::wstring lower(std::wstring s){CharLowerBuffW(s.data(),DWORD(s.size()));return s;}
struct Audio {
    Rig rig;PitchProbe pitch;
    PaStream *stream{},*testStream{};
    int stride=1,channel=0,testPos{},testRate{},inputId=-1,outputId=-1,inputChannel=0,outputPair=0;
    int sampleRate=44100,bufferSize=256;PaHostApiTypeId driver=paCwASIO;
    bool bypass=false,muted=true,exclusiveMode=false,initialized=false,error=false;
    int selectors[2]{0,1};
    std::atomic<unsigned> xruns{},callbackFrames{};
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::string message;
    void say(const std::wstring& s){message=utf(s);}
    PaCwAsioStreamInfo asioRouting(){
        selectors[0]=outputPair;selectors[1]=outputPair+1;
        return {sizeof(PaCwAsioStreamInfo),paCwASIO,1,paCwAsioUseChannelSelectors,selectors};
    }
    std::string deviceName(int i)const{
        auto d=Pa_GetDeviceInfo(i);return d?std::string(d->name):std::string{};
    }
    std::vector<int> available(bool capture)const{
        std::vector<int> ids;if(!initialized)return ids;
        for(int i=0;i<Pa_GetDeviceCount();++i){
            auto d=Pa_GetDeviceInfo(i);if(!d || Pa_GetHostApiInfo(d->hostApi)->type!=driver)continue;
            if(capture?d->maxInputChannels>0 && (driver!=paWASAPI || PaWasapi_IsLoopback(i)!=1):d->maxOutputChannels>=2)ids.push_back(i);
        }
        return ids;
    }
    std::string discoveryReport;
    static std::string registrations(REGSAM view){
        HKEY key{};auto status=RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\ASIO",0,KEY_ENUMERATE_SUB_KEYS|view,&key);
        if(status==ERROR_FILE_NOT_FOUND)return "нет записей";
        if(status!=ERROR_SUCCESS)return "ошибка чтения "+std::to_string(status);
        std::string names;
        for(DWORD i=0;;++i){
            wchar_t name[256]{};DWORD len=256;
            auto e=RegEnumKeyExW(key,i,name,&len,nullptr,nullptr,nullptr,nullptr);
            if(e==ERROR_NO_MORE_ITEMS)break;
            if(e!=ERROR_SUCCESS){names+=" [ошибка "+std::to_string(e)+"]";break;}
            if(!names.empty())names+=", ";
            names+=utf(std::wstring(name,len));
        }
        RegCloseKey(key);return names.empty()?"нет записей":names;
    }
    void describeScan(PaError initResult){
        discoveryReport="ToneForge Windows x64 | PortAudio: "+std::string(Pa_GetErrorText(initResult));
        discoveryReport+="\nASIO x64: "+registrations(KEY_WOW64_64KEY);
        discoveryReport+="\nASIO x86: "+registrations(KEY_WOW64_32KEY);
        if(!initialized)return;
        for(auto api:{paCwASIO,paWASAPI,paMME}){
            auto index=Pa_HostApiTypeIdToHostApiIndex(api);
            auto info=index>=0?Pa_GetHostApiInfo(index):nullptr;
            discoveryReport+="\n"+std::string(api==paCwASIO?"ASIO":api==paWASAPI?"WASAPI":"MME")+": ";
            if(!info){discoveryReport+="модуль недоступен";continue;}
            discoveryReport+=std::to_string(info->deviceCount)+" устр.";
            for(int n=0;n<info->deviceCount;++n){
                auto d=Pa_GetDeviceInfo(Pa_HostApiDeviceIndexToDeviceIndex(index,n));
                if(d)discoveryReport+="\n  "+std::string(d->name)+" (in "+std::to_string(d->maxInputChannels)+", out "+std::to_string(d->maxOutputChannels)+")";
            }
        }
    }
    void chooseDevices(std::string in={},std::string out={}){
        auto pick=[&](bool capture,const std::string& name){
            auto choices=available(capture);
            for(int i:choices)if(name==deviceName(i))return i;
            for(int i:choices)if(deviceName(i).find("ASIO4ALL")!=std::string::npos)return i;
            return choices.empty()?-1:choices.front();};
        inputId=pick(true,in);outputId=driver==paCwASIO?inputId:pick(false,out);
        clampChannels();
    }
    void clampChannels(){
        auto i=Pa_GetDeviceInfo(inputId),o=Pa_GetDeviceInfo(outputId);
        inputChannel=std::clamp(inputChannel,0,i?std::max(0,i->maxInputChannels-1):0);
        outputPair=driver==paCwASIO?std::clamp(outputPair,0,o?std::max(0,o->maxOutputChannels-2):0):0;
    }
    void scan(){
        auto in=deviceName(inputId),out=deviceName(outputId);stop();if(initialized)Pa_Terminate();
        auto result=Pa_Initialize();initialized=result==paNoError;chooseDevices(in,out);describeScan(result);
        error=!initialized;message=initialized?"Выберите устройства и проверьте наушники.":"Не удалось запустить PortAudio.";
    }
    void poll(){
        if(testStream && Pa_IsStreamActive(testStream)!=1)closeTest();
        if(stream && Pa_IsStreamActive(stream)!=1){stop();error=true;message="Драйвер остановил поток. Обновите список устройств.";}
    }
    ~Audio(){stop();if(initialized)Pa_Terminate();}
    static int audio(const void* in,void* out,unsigned long n,const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags flags,void* ctx){
        auto& self=*static_cast<Audio*>(ctx);self.callbackFrames.store(unsigned(n),std::memory_order_relaxed);if(flags&(paInputOverflow|paOutputUnderflow))++self.xruns;
        auto mxcsr=_mm_getcsr();_mm_setcsr(mxcsr|0x8040);
        self.pitch.capture(static_cast<const float*>(in),int(n),self.stride,self.channel);
        self.rig.render(static_cast<const float*>(in),static_cast<float*>(out),int(n),self.stride,self.channel);
        _mm_setcsr(mxcsr);return paContinue;
    }
    static int ping(const void*,void* out,unsigned long n,const PaStreamCallbackTimeInfo*,PaStreamCallbackFlags,void* ctx){
        auto& app=*static_cast<Audio*>(ctx);auto dst=static_cast<float*>(out);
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
    void headphoneTest()try{
        if(stream){say(L"Остановите игру, чтобы отдельно проверить наушники.");return;}
        closeTest();int device=outputId;auto d=Pa_GetDeviceInfo(device);
        if(!d)throw std::runtime_error("Сначала выберите выход наушников.");
        testPos=0;testRate=int(d->defaultSampleRate);
        PaStreamParameters out{device,2,paFloat32,d->defaultLowOutputLatency,nullptr};
        auto routing=asioRouting();if(driver==paCwASIO)out.hostApiSpecificStreamInfo=&routing;
        auto e=Pa_OpenStream(&testStream,nullptr,&out,testRate,paFramesPerBufferUnspecified,paClipOff,ping,this);
        if(e==paNoError)e=Pa_StartStream(testStream);
        if(e!=paNoError){closeTest();throw std::runtime_error(std::string("Выход наушников: ")+Pa_GetErrorText(e));}
        say(L"Тест наушников: тихий сигнал 440 Гц в обоих каналах.");
    }
    catch(const std::exception& e){error=true;message=e.what();}
    void stop(){
        closeTest();
        if(stream){rig.engine.control.mute=true;Sleep(45);Pa_AbortStream(stream);Pa_CloseStream(stream);stream=nullptr;}
        muted=true;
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
    bool start(const Preset& edit,bool stayMuted=false)try{
        stop();int a=inputId,b=outputId;
        auto di=Pa_GetDeviceInfo(a),doo=Pa_GetDeviceInfo(b);
        if(!di||!doo)throw std::runtime_error("Выберите вход гитары и выход наушников.");
        auto api=Pa_GetHostApiInfo(di->hostApi)->type;
        if(di->hostApi!=doo->hostApi || (api==paCwASIO && a!=b))throw std::runtime_error("Выберите один тип драйвера с обеих сторон. Для ASIO выберите одно устройство.");
        int requested=sampleRate,buffer=bufferSize;channel=inputChannel;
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
            auto routing=asioRouting();if(type==paCwASIO)out.hostApiSpecificStreamInfo=&routing;
            PaStream* candidate=nullptr;
            bool singleInput=type==paCwASIO;
            PaCwAsioStreamInfo guitarRouting=routing;
            guitarRouting.channelSelectors=&inputChannel;
            if(singleInput){in.channelCount=1;in.hostApiSpecificStreamInfo=&guitarRouting;}
            // Keep the requested device period in suggestedLatency. Accept the driver's
            // actual period directly, even when it is not a multiple of the requested one.
            auto frames=singleInput?paFramesPerBufferUnspecified:static_cast<unsigned long>(buffer);
            auto e=Pa_OpenStream(&candidate,&in,&out,rate,frames,paClipOff,audio,this);
            if(e!=paNoError && singleInput){
                singleInput=false;in.channelCount=channels;in.hostApiSpecificStreamInfo=nullptr;
                e=Pa_OpenStream(&candidate,&in,&out,rate,buffer,paClipOff,audio,this);
            }
            if(e==paNoError){
                try{rig.prepare(edit,rate);}catch(...){Pa_CloseStream(candidate);throw;}
                stride=in.channelCount;channel=singleInput?0:inputChannel; rig.engine.control.mute=true;rig.engine.control.bypass=bypass;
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
            int channels=std::max(inputChannel+1,std::min(2,input->maxInputChannels));
            if(wasapi && exclusiveMode && attempt(inId,outId,requested,channels,true,false))return true;
            std::set<int> seen;
            for(int hz:{requested,int(input->defaultSampleRate),int(Pa_GetDeviceInfo(outId)->defaultSampleRate),44100,48000}){
                if((hz!=44100 && hz!=48000)||!seen.insert(hz).second)continue;
                if(attempt(inId,outId,hz,channels,false,false))return true;
            }
            return wasapi && attempt(inId,outId,requested,channels,false,true);
        };
        xruns=0;callbackFrames=0;
        bool ok=tryPair(a,b,api==paWASAPI);
        if(!ok && api==paWASAPI){
            int mi=mmePeer(a,true),mo=mmePeer(b,false);
            if(mi>=0 && mo>=0 && tryPair(mi,mo,false)){
                inputId=mi;outputId=mo;driver=paMME;ok=true;
            }
        }
        if(!ok){error=true;say(L"Ошибка драйвера: "+detail+L". Закройте REAPER, проверьте пару каналов и повторите подключение.");return false;}
        sampleRate=actualRate;exclusiveMode=usingExclusive;muted=stayMuted;rig.engine.control.mute=muted;error=false;
        say(L"Подключено");return true;
    }catch(const std::exception& e){stop();error=true;message=e.what();return false;}
};
}
