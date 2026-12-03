#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>

namespace tf {
// One producer and one consumer. A published frame belongs exclusively to the UI.
struct PitchProbe {
    std::array<float,4096> samples{};
    std::atomic<bool> wanted{false}, ready{false};
    int used{};
    void capture(const float* data,int frames,int stride,int channel){
        if(!data || !wanted.load(std::memory_order_relaxed) || ready.load(std::memory_order_acquire))return;
        int n=std::min(frames,int(samples.size())-used);
        for(int i=0;i<n;i++)samples[used+i]=data[i*stride+channel];
        used+=n;
        if(used==int(samples.size())){used=0;ready.store(true,std::memory_order_release);}
    }
    float read(int rate){
        if(!ready.load(std::memory_order_acquire))return -1;
        // YIN on decimated samples. Reject weak/unpitched guitar input.
        std::array<float,1024> x{};
        double energy=0;
        for(int i=0;i<1024;++i){x[i]=(samples[4*i]+samples[4*i+1]+samples[4*i+2]+samples[4*i+3])*.25f;energy+=x[i]*x[i];}
        ready.store(false,std::memory_order_release);
        if(energy<.0001)return 0;
        std::array<double,270> diff{};double sum=0;
        int last=std::min(268,rate/4/48);
        for(int t=1;t<=last;++t){
            double d=0;for(int i=0;i<720;++i){double a=x[i]-x[i+t];d+=a*a;}
            sum+=d;diff[t]=sum>0?d*t/sum:1;
            if(t>rate/4/1400+1 && diff[t-1]<.13 && diff[t]>diff[t-1]){
                double den=diff[t-2]+diff[t]-2*diff[t-1];
                double shift=den>1e-9?.5*(diff[t-2]-diff[t])/den:0;
                return float(rate*.25/(t-1+shift));
            }
        }
        return 0;
    }
};
}
