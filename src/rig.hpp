#pragma once
#include "engine.hpp"

#include "NAM/get_dsp.h"
#include "dr_wav.h"
#include <filesystem>
#include <fstream>
#include <span>

namespace tf {
namespace fs=std::filesystem;
using Json=nlohmann::json;

std::span<const unsigned char> resource(int id);
inline std::vector<unsigned char> readFile(const fs::path& path, size_t limit) {
    const auto size=fs::file_size(path);
    if(!size || size>limit) throw std::runtime_error("File is empty or exceeds the size limit.");
    std::vector<unsigned char> result(size);
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(result.data()),result.size())) throw std::runtime_error("Cannot read file.");
    return result;
}
struct Preset {
    std::string name,artist,modelPath,irPath;
    int model=101,cab=106,delayMs=310;
    bool fullRig=false;
    // Input dB, output dB, boost dB, brightness %, delay %, gate dB, compressor %, chorus %, room %.
    std::array<int,9> p{0,-12,4,8,18,-64,20,0,9};
    bool tremolo=false;
    bool operator==(const Preset&) const = default;
    unsigned enabled=allStages;
    bool hall=false;
    int voice=-1; // Factory inspiration retained by personal copies.
};
inline constexpr unsigned cleanChain=allStages & ~(1u<<Drive) & ~(1u<<Gate);
inline std::vector<Preset> factory(){
    return {
        {"Afterlife Lead","Synyster Gates / Avenged Sevenfold","","",101,107,265,false,{0,-12,2,-9,12,-73,8,0,5}},
        {"Afterlife Rhythm","Synyster Gates / Avenged Sevenfold","","",102,106,240,false,{0,-13,5,4,0,-58,0,0,0}},
        {"Change","Stephen Carpenter / Deftones","","",103,106,380,false,{0,-12,5,-8,0,-68,0,0,4}},
        {"Can't Stop","John Frusciante / Red Hot Chili Peppers","","",104,107,150,false,{0,-10,1,18,0,-69,47,0,3}},
        {"Like a Stone","Tom Morello / Audioslave","","",105,107,405,false,{0,-12,0,-12,8,-69,12,52,10},true},
        {"Hallelujah","Jeff Buckley","","",104,108,310,false,{0,-8,0,16,0,-84,0,0,50},false,cleanChain,true},
        {"Dream Brother","Jeff Buckley","","",104,108,285,false,{0,-9,0,4,7,-82,5,22,19},false,cleanChain,true},
        {"Change - Intro","Deftones","","",105,107,330,false,{-4,-10,0,-21,6,-76,0,18,14},false,cleanChain}};
}
constexpr int mins[]={-24,-48,-12,-80,0,-90,0,0,0};
constexpr int maxs[]={18,0,18,80,65,-30,100,60,60};
inline Json serialize(const Preset& v){
    return {{"name",v.name},{"artist",v.artist},{"model",v.model},{"cab",v.cab},{"delayMs",v.delayMs},
            {"params",v.p},{"modelPath",v.modelPath},{"irPath",v.irPath},{"fullRig",v.fullRig},{"tremolo",v.tremolo},{"enabled",v.enabled},{"voice",v.voice},{"hall",v.hall}};
}
inline Preset parse(const Json& j){
    Preset v;
    v.name=j.at("name"); v.artist=j.at("artist"); v.model=j.at("model"); v.cab=j.at("cab");
    v.delayMs=j.at("delayMs"); v.p=j.at("params").get<decltype(v.p)>();
    v.modelPath=j.at("modelPath"); v.irPath=j.at("irPath"); v.fullRig=j.at("fullRig"); v.tremolo=j.value("tremolo",false);v.enabled=j.value("enabled",allStages)&allStages;v.hall=j.value("hall",false);v.voice=j.value("voice",-1);
    if(v.name.empty() || v.name.size()>240 || v.model<101 || v.model>105 || v.cab<106 || v.cab>108 || v.delayMs<1 || v.delayMs>999)
        throw std::runtime_error("Invalid preset.");
    for(int i=0;i<9;++i) if(v.p[i]<mins[i] || v.p[i]>maxs[i]) throw std::runtime_error("Invalid effect setting.");
    return v;
}
inline std::vector<float> loadIR(std::span<const unsigned char> bytes,int rate){
    drwav wav{};
    if(!drwav_init_memory(&wav,bytes.data(),bytes.size(),nullptr)) throw std::runtime_error("Unsupported cabinet WAV.");
    struct Close { drwav* f; ~Close(){drwav_uninit(f);} } close{&wav};
    if(!wav.channels || wav.channels>8 || wav.sampleRate<8000 || wav.sampleRate>192000 || !wav.totalPCMFrameCount)
        throw std::runtime_error("Invalid cabinet format.");
    // Direct convolution, zero block latency. Use first ~21 ms, with a 1 ms end taper.
    size_t frames=std::min<drwav_uint64>(wav.totalPCMFrameCount,wav.sampleRate*0.022+2);
    std::vector<float> samples(frames*wav.channels);
    if(drwav_read_pcm_frames_f32(&wav,frames,samples.data())!=frames) throw std::runtime_error("Truncated IR.");
    const size_t count=std::clamp<size_t>(frames*rate/wav.sampleRate,1,rate*0.0213);
    std::vector<float> taps(count);
    double energy=0;
    for(size_t i=0;i<count;++i){
        double pos=double(i)*wav.sampleRate/rate; size_t a=std::min(size_t(pos),frames-1), b=std::min(a+1,frames-1);
        float sample=std::lerp(samples[a*wav.channels],samples[b*wav.channels],float(pos-a));
        if(!std::isfinite(sample)) throw std::runtime_error("IR contains non-finite samples.");
        taps[i]=sample*std::min(1.f,float(count-i)/(std::min<size_t>(count,rate/1000)));
        energy+=double(taps[i])*taps[i];
    }
    if(energy<1e-14) throw std::runtime_error("Silent IR.");
    float scale=float(.8/std::sqrt(energy)); for(float& tap:taps)tap*=scale;
    return taps;
}
class Rig {
    std::unique_ptr<nam::DSP> model;
    std::array<float,block*2+8> in{},out{};
    std::array<float,8> history{};
    long long nextDevice{},nextModel{};
    float lastInput{};
    int hz{},modelHz{};
public:
    Engine engine;
    void prepare(const Preset& p,int rate){
        std::vector<unsigned char> custom;
        auto get=[&](int id,const std::string& path){
            if(path.empty()) return resource(id);
            custom=readFile(fs::u8path(path),32*1024*1024);
            return std::span<const unsigned char>(custom);
        };
        auto bytes=get(p.model,p.modelPath);
        auto loaded=nam::get_dsp(Json::parse(bytes.begin(),bytes.end()));
        if(loaded->NumInputChannels()!=1 || loaded->NumOutputChannels()!=1) throw std::runtime_error("Select a mono NAM.");
        hz=rate;
        double expected=loaded->GetExpectedSampleRate();
        if(loaded->SupportsArbitrarySampleRate()) expected=rate;
        if(expected!=44100 && expected!=48000) throw std::runtime_error("Use a NAM with an explicit 44100 or 48000 Hz rate.");
        modelHz=int(expected); loaded->Reset(modelHz,int(in.size()));
        std::vector<float> taps;
        if(!p.fullRig){
            if(p.cab==108 && p.irPath.empty()){
                // Original clean combo voicing: bass roll-off, two cone poles and a short reflection.
                taps.resize(rate/180);
                float low=0,cone=0,speaker=0;
                const float bass=1-std::exp(-6.283185f*95/rate), roll=1-std::exp(-6.283185f*4300/rate);
                for(size_t i=0;i<taps.size();++i){
                    float impulse=i==0?1.f:i==size_t(rate*.00036f)?-.14f:0.f;
                    low+=bass*(impulse-low);cone+=roll*(impulse-low-cone);speaker+=roll*(cone-speaker);
                    taps[i]=speaker*std::min(1.f,float(taps.size()-i)/24);
                }
            }else taps=loadIR(get(p.cab,p.irPath),rate);
        }
        model=std::move(loaded);
        engine.prepare(rate,p.delayMs,std::move(taps),p.hall);
        history.fill(0); nextDevice=nextModel=0; lastInput=0; apply(p);
    }
    void apply(const Preset& p){
        auto& c=engine.control; auto& v=p.p;c.tremolo=p.tremolo;c.delayMs=p.delayMs;c.enabled=p.enabled;
        c.input=db(v[0]); c.output=db(v[1]); c.drive=db(v[2]); c.tone=v[3]*.01f;
        c.echo=v[4]*.01f; c.gate=db(v[5]); c.compression=v[6]*.01f; c.chorus=v[7]*.01f; c.room=v[8]*.01f;
    }
    void amplify(float* x,int n){
        if(hz==modelHz){
            float* dst=out.data(); model->process(&x,&dst,n); std::copy_n(dst,n,x); return;
        }
        // Streaming linear interpolation for the close 44.1/48 kHz pair.
        // Integer clocks keep phase continuous across callbacks. Playback lags two device frames.
        long long start=nextDevice, first=nextModel;
        int count=0;
        for(int i=0;i<n;++i,++nextDevice){
            while(nextModel*hz<=nextDevice*modelHz){
                float t=1.f+float(nextModel*hz-nextDevice*modelHz)/modelHz;
                in[count++]=std::lerp(lastInput,x[i],t); ++nextModel;
            }
            lastInput=x[i];
        }
        float* src=in.data(); float* dst=out.data();
        if(count)model->process(&src,&dst,count);
        auto at=[&](long long idx){return idx<0?0.f:(idx<first?history[size_t(idx)%8]:out[size_t(idx-first)]);};
        for(int i=0;i<n;++i){
            long long pos=(start+i-2)*modelHz;
            x[i]=pos<0?0.f:std::lerp(at(pos/hz),at(pos/hz+1),float(pos%hz)/hz);
        }
        for(int i=0;i<count;++i)history[size_t(first+i)%8]=out[i];
    }
    void render(const float* input,float* output,int n,int stride,int channel){
        engine.process(input,output,n,stride,channel,[this](float* x,int size){amplify(x,size);});
    }
};
}
