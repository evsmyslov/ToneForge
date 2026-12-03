#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace tf {
constexpr int block = 128;
inline float clean(float x) { return std::isfinite(x) ? std::clamp(x,-8.f,8.f) : 0.f; }
inline float db(float x) { return std::pow(10.f,x/20.f); }

enum Stage { Input, Gate, Comp, Drive, AmpStage, CabStage, EQ, Mod, Delay, Reverb, Output, StageCount };
constexpr unsigned allStages=(1u<<StageCount)-1;
struct Controls {
    std::atomic<unsigned> enabled{allStages};
    std::atomic<int> delayMs{310};
    std::atomic<float> input{1}, output{0.25f}, drive{1}, tone{0}, echo{0.15f};
    std::atomic<float> gate{0.001f}, compression{0.2f}, chorus{0}, room{0.08f};
    std::atomic<bool> mute{true}, bypass{false}, tremolo{false};
};
static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);

class Cabinet {
    std::vector<float> taps, history;
    size_t cursor{};
public:
    void prepare(std::vector<float> impulse) {
        taps.assign(impulse.rbegin(),impulse.rend());
        history.assign(2*taps.size(),0); cursor=0;
    }
    float tick(float x) {
        if(taps.empty()) return x;
        history[cursor]=history[cursor+taps.size()]=x;
        if(++cursor==taps.size()) cursor=0;
        const float* h=history.data()+cursor;
        // Four independent accumulators keep short FIRs inexpensive at small block sizes.
        float a=0,b=0,c=0,d=0;
        size_t i=0;
        for(;i+3<taps.size();i+=4) {
            a+=taps[i]*h[i]; b+=taps[i+1]*h[i+1]; c+=taps[i+2]*h[i+2]; d+=taps[i+3]*h[i+3];
        }
        for(;i<taps.size();++i) a+=taps[i]*h[i];
        return a+b+c+d;
    }
};

struct MemoryLine {
    std::vector<float> data;
    int pos{};
    void prepare(int n) { data.assign(n,0); pos=0; }
    float read(int delay) const {
        int p=pos-delay;
        if(p<0) p+=int(data.size());
        return data[p];
    }
    void push(float x) { data[pos]=x; if(++pos==int(data.size())) pos=0; }
};

class Engine {
    MemoryLine delay, modulation, roomA, roomB;
    std::array<MemoryLine,4> hallLines;
    std::array<float,4> damp{},feedback{};
    bool hall{};
    float hallTick(float input){
        std::array<float,4> read{};
        float sum=0;
        for(int i=0;i<4;i++){
            read[i]=hallLines[i].data[hallLines[i].pos];
            damp[i]+=.45f*(read[i]-damp[i]);sum+=damp[i];
        }
        // Orthogonal feedback matrix spreads reflections; dry path has no lookahead.
        for(int i=0;i<4;i++)hallLines[i].push(input*.5f+(sum*.5f-damp[i])*feedback[i]);
        return (read[0]+read[1]-read[2]+read[3])*.65f;
    }
    float rate{}, smooth{}, release{}, bassCoef{}, eqCoef{}, envelope{}, low{}, eqLow{};
    float inGain{}, outGain{}, driveGain{1}, eq{}, mix{}, gateGain{}, wet{}, phase{}, tremPhase{}, modMix{}, modeMix{};
    int echoFrames{},nextEcho{};
    float tapBlend{1}, driveWet{1},ampWet{1},cabWet{1}, compMix{},roomMix{};
public:
    Controls control;
    Cabinet cab;
    std::atomic<float> inPeak{}, outPeak{};
    void prepare(int hz, int delayMs, std::vector<float> ir,bool longHall=false) {
        hall=longHall; damp.fill(0);
        if(hall){
            constexpr float seconds[]={.0313f,.0437f,.0577f,.0691f};
            for(int i=0;i<4;i++){hallLines[i].prepare(int(hz*seconds[i]));feedback[i]=std::pow(.001f,seconds[i]/2.65f);}
        }
        rate=float(hz); smooth=1-std::exp(-1.f/(rate*0.006f));
        release=std::exp(-1.f/(rate*0.075f));
        bassCoef=1-std::exp(-6.283185f*90/rate); eqCoef=1-std::exp(-6.283185f*1350/rate);
        delay.prepare(hz); modulation.prepare(hz/20);
        roomA.prepare(int(rate*.0371f)); roomB.prepare(int(rate*.0493f));
        echoFrames=std::clamp(hz*delayMs/1000,1,hz-1);
        control.delayMs=delayMs;nextEcho=echoFrames;tapBlend=driveWet=ampWet=cabWet=1;compMix=roomMix=0;
        cab.prepare(std::move(ir)); envelope=low=eqLow=inGain=outGain=eq=mix=wet=phase=tremPhase=modMix=modeMix=0;
        driveGain=1; gateGain=0;
    }
    template<class Amp> void process(const float* src, float* dst, int frames, int stride, int channel, Amp&& amp) {
        std::array<float,block> dry{}, signal{};
        float ip=0,op=0;
        unsigned mask=control.enabled.load();
        auto on=[mask](Stage stage){return (mask&(1u<<stage))!=0;};
        const float in=on(Input)?control.input.load():1.f, out=control.mute.load()?0.f:(on(Output)?control.output.load():1.f);
        const int wanted=int(rate*control.delayMs.load()/1000);
        if(tapBlend>=1 && wanted!=echoFrames){nextEcho=std::clamp(wanted,1,int(rate)-1);tapBlend=0;}
        const float gain=control.drive.load(), color=on(EQ)?control.tone.load():0.f, echo=on(Delay)?control.echo.load():0.f;
        const float threshold=control.gate.load(), comp=on(Comp)?control.compression.load():0.f;
        const float mode=control.tremolo.load()?1.f:0.f;
        const float mod=on(Mod)?control.chorus.load():0.f, reverb=on(Reverb)?control.room.load():0.f, blend=control.bypass.load()?0.f:1.f;
        for(int at=0;at<frames;at+=block) {
            const int n=std::min(block,frames-at);
            for(int i=0;i<n;++i) {
                inGain+=(in-inGain)*smooth; driveGain+=(gain-driveGain)*smooth;
                float x=clean(src?src[(at+i)*stride+channel]:0)*inGain;
                ip=std::max(ip,std::abs(x)); dry[i]=x;
                envelope=std::max(std::abs(x),envelope*release);
                gateGain+=((on(Gate)?std::clamp((envelope-threshold*.5f)/(threshold+.000001f),0.f,1.f):1.f)-gateGain)*smooth;
                low+=(x-low)*bassCoef;
                compMix+=(comp-compMix)*smooth;
                const float pre=gateGain/(1.f+compMix*std::max(0.f,envelope-.12f)*3.f);
                float boosted=(x-.45f*low)*pre*driveGain;
                driveWet+=(float(on(Drive))-driveWet)*smooth;
                signal[i]=std::lerp(x*pre,boosted/(1.f+.25f*std::abs(boosted)),driveWet);
            }
            std::array<float,block> beforeAmp;
            const bool blendAmp=!on(AmpStage)||ampWet<.9999f;
            if(blendAmp)std::copy_n(signal.data(),n,beforeAmp.data());
            if(on(AmpStage)||ampWet>.0001f)amp(signal.data(),n);
            for(int i=0;i<n;++i) {
                float x=clean(signal[i]);
                if(blendAmp){ampWet+=(float(on(AmpStage))-ampWet)*smooth;x=std::lerp(beforeAmp[i],x,ampWet);}
                cabWet+=(float(on(CabStage))-cabWet)*smooth;
                if(cabWet>.0001f)x=std::lerp(x,cab.tick(x),cabWet);
                eqLow+=(x-eqLow)*eqCoef; eq+=(color-eq)*smooth;
                x+=eq*(x-eqLow);
                modMix+=(mod-modMix)*smooth; modeMix+=(mode-modeMix)*smooth;
                float original=x;
                if(modMix>.00001f) {
                    const float offset=rate*(.011f+.002f*std::sin(phase));
                    int whole=int(offset);
                    float a=modulation.read(whole), b=modulation.read(whole+1);
                    float chorusDelta=a+(offset-whole)*(b-a)-x;
                    float tremDelta=-x*(.5f+.5f*std::sin(tremPhase));
                    x+=modMix*std::lerp(chorusDelta,tremDelta,modeMix);
                }
                tremPhase+=22.61947f/rate; if(tremPhase>6.283185f)tremPhase-=6.283185f;
                modulation.push(original); phase+=2.199115f/rate; if(phase>6.283185f)phase-=6.283185f;
                float rep=delay.read(echoFrames);
                if(tapBlend<1){rep=std::lerp(rep,delay.read(nextEcho),tapBlend);tapBlend+=1.f/(.015f*rate);if(tapBlend>=1)echoFrames=nextEcho;}
                delay.push(x+.25f*rep); mix+=(echo-mix)*smooth; x+=mix*rep;
                float reflections;
                if(hall)reflections=hallTick(x);
                else{
                    float a=roomA.data[roomA.pos], b=roomB.data[roomB.pos];
                    roomA.push(x+.52f*b);roomB.push(x-.43f*a);reflections=(a+b)*.5f;
                }
                roomMix+=(reverb-roomMix)*smooth;x+=roomMix*reflections;
                outGain+=(out-outGain)*smooth; wet+=(blend-wet)*smooth;
                float y=clean((dry[i]+wet*(x-dry[i]))*outGain);
                // Zero look-ahead soft limiter. Ceiling stays below -2 dBFS.
                const float v=std::abs(y);
                if(v>.55f) y=std::copysign(.55f+.24f*(v-.55f)/(.24f+v-.55f),y);
                dst[2*(at+i)]=dst[2*(at+i)+1]=y;
                op=std::max(op,std::abs(y));
            }
        }
        inPeak.store(ip); outPeak.store(op);
    }
};
}
