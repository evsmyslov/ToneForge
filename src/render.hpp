#pragma once
#include "rig.hpp"

namespace tf {
// Read one DI channel and write the same headphone pair as the live audio callback.
inline void renderWav(const fs::path& input,const fs::path& destination,const Preset& preset){
    if(fs::exists(destination))throw std::runtime_error("Choose a new output WAV path.");
    auto data=readFile(input,128*1024*1024);
    drwav reader{};
    if(!drwav_init_memory(&reader,data.data(),data.size(),nullptr))throw std::runtime_error("Cannot decode input WAV.");
    struct CloseReader{drwav* r;~CloseReader(){drwav_uninit(r);}} close{&reader};
    if((reader.sampleRate!=44100 && reader.sampleRate!=48000)||reader.channels<1||reader.channels>8)
        throw std::runtime_error("Use a 44.1 or 48 kHz WAV with 1 to 8 channels.");
    Rig rig;rig.prepare(preset,reader.sampleRate);rig.engine.control.mute=false;
    drwav_data_format fmt{drwav_container_riff,DR_WAVE_FORMAT_IEEE_FLOAT,2,reader.sampleRate,32};
    void* memory=nullptr;size_t bytes=0;drwav writer{};
    if(!drwav_init_memory_write(&writer,&memory,&bytes,&fmt,nullptr))throw std::runtime_error("Cannot create output WAV.");
    std::array<float,256*8> in{};std::array<float,512> out{};
    // Offline file sizes are bounded separately from audio callback memory.
    bool ok=reader.totalPCMFrameCount<=16*1024*1024;
    for(drwav_uint64 remaining=reader.totalPCMFrameCount;ok && remaining;){
        auto n=std::min<drwav_uint64>(256,remaining);
        ok=drwav_read_pcm_frames_f32(&reader,n,in.data())==n;
        if(!ok)break;
        rig.render(in.data(),out.data(),int(n),reader.channels,0);
        ok=drwav_write_pcm_frames(&writer,n,out.data())==n;
        remaining-=n;
    }
    auto rc=drwav_uninit(&writer);
    std::unique_ptr<void,void(*)(void*)> samples(memory,[](void* p){drwav_free(p,nullptr);});
    if(!ok || rc!=DRWAV_SUCCESS)throw std::runtime_error("Invalid, truncated or oversized audio file.");
    // Exclusive creation also protects a destination created after the initial check.
#ifdef _WIN32
    FILE* file=_wfopen(destination.c_str(),L"wbx");
#else
    FILE* file=std::fopen(destination.c_str(),"wbx");
#endif
    if(!file)throw std::runtime_error("Cannot create new output WAV.");
    bool complete=std::fwrite(memory,1,bytes,file)==bytes;
    complete=(std::fclose(file)==0) && complete;
    if(!complete){std::error_code e;fs::remove(destination,e);throw std::runtime_error("Output WAV write failed.");}
}
}
