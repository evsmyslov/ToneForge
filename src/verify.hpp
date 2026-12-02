#pragma once
#include "rig.hpp"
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
        log<<"PASS\n"; return 0;
    }catch(const std::exception& e){log<<"FAIL "<<e.what()<<"\n";return 1;}
}
