#pragma once
#include "render.hpp"
#include <chrono>
#include <iomanip>

// Runs the exact executable's bundled models and cabinets without audio hardware.
inline int verify(){
    using namespace tf;
    std::ofstream log("toneforge-check.txt");
    try{
        for(auto& p:factory()){
            if(serialize(parse(serialize(p)))!=serialize(p))throw std::runtime_error("Preset roundtrip.");
            for(int rate:{44100,48000}){
                Rig rig; rig.prepare(p,rate); rig.engine.control.mute=false;
                for(int size:{32,64,128,256,512}){
                    std::array<float,512> in{}; std::array<float,1024> out{};
                    std::vector<double> loads;
                    int at=0; float peak=0;
                    for(int k=0;k<100;++k){
                        for(int i=0;i<size;++i,++at) in[i]=.11f*std::sin(at*(6.283185f*220/rate))+.03f*std::sin(at*(6.283185f*330/rate));
                        auto t=std::chrono::steady_clock::now();
                        rig.render(in.data(),out.data(),size,1,0);
                        loads.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count()*rate/size);
                        for(int i=0;i<size;i++){
                            float v=out[i*2]; if(!std::isfinite(v) || std::abs(v)>.791f || v!=out[i*2+1]) throw std::runtime_error("Unsafe sample or channel mismatch");
                            peak=std::max(peak,std::abs(v));
                        }
                    }
                    if(peak<.0005f)throw std::runtime_error("Unexpected silence");
                    std::sort(loads.begin(),loads.end());
                    log<<p.name<<" "<<rate<<" Hz "<<size<<" frames, peak "<<peak<<", p50/p99 DSP budget "<<loads[50]*100<<"% / "<<loads[98]*100<<"%\n";
                }
            }
        }
        try{loadIR({},48000);return 2;}catch(const std::exception&){}
        // Render a real PCM WAV through the factory chain and decode the exported stereo file.
        fs::path temp=fs::temp_directory_path()/("ToneForge-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if(!fs::create_directory(temp))throw std::runtime_error("Cannot create isolated WAV test directory");
        struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{temp};
        auto src=temp/"di.wav",dst=temp/"headphones.wav";
        drwav_data_format fmt{drwav_container_riff,DR_WAVE_FORMAT_PCM,1,48000,16};
        void* pcm=nullptr; size_t length=0; drwav wav{};
        if(!drwav_init_memory_write(&wav,&pcm,&length,&fmt,nullptr))throw std::runtime_error("Test WAV writer");
        std::array<short,8192> di{};
        for(size_t i=0;i<di.size();++i) di[i]=short(5000*std::sin(i*.042)*std::exp(-double(i)/4000));
        auto written=drwav_write_pcm_frames(&wav,di.size(),di.data());drwav_uninit(&wav);
        std::ofstream fixture(src,std::ios::binary);fixture.write(static_cast<char*>(pcm),length);fixture.close();drwav_free(pcm,nullptr);
        if(written!=di.size() || !fixture)throw std::runtime_error("Failed to generate DI test fixture");
        renderWav(src,dst,factory().front());
        auto wave=readFile(dst,1024*1024);if(!drwav_init_memory(&wav,wave.data(),wave.size(),nullptr))throw std::runtime_error("WAV readback");
        std::array<float,16384> samples{};auto frames=drwav_read_pcm_frames_f32(&wav,8192,samples.data());
        bool format=wav.channels==2 && wav.sampleRate==48000 && wav.totalPCMFrameCount==8192;
        drwav_uninit(&wav);
        if(!format || frames!=8192 || *std::max_element(samples.begin(),samples.end())<.005f)throw std::runtime_error("WAV format or silence");
        for(size_t i=0;i<frames;++i)if(samples[i*2]!=samples[i*2+1] || !std::isfinite(samples[i*2]) || std::abs(samples[i*2])>.791f)
            throw std::runtime_error("WAV routing or ceiling");
        log<<"WAV render: 8192 mono PCM16 frames -> stereo float, 48 kHz, finite, identical channels.\nPASS\n";return 0;
    }catch(const std::exception& e){log<<"FAIL "<<e.what()<<"\n";return 1;}
}
