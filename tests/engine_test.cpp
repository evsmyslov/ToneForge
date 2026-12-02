#include "engine.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
void check(bool value){if(!value)throw std::runtime_error("DSP verification failed");}
int main(){
    for(int rate:{44100,48000}) for(int block:{32,64,128,256,512}){
        tf::Engine engine;
        engine.prepare(rate,310,{1.f});
        std::vector<float> input(block*2),output(block*2,-1.f);
        auto pass=[](float*,int){};
        engine.process(input.data(),output.data(),block,2,1,pass);
        for(float x:output)check(x==0);
        engine.control.mute=false; engine.control.bypass=true;
        for(int i=0;i<block;i++)input[2*i]=1;
        engine.process(input.data(),output.data(),block,2,1,pass);
        for(float x:output)check(x==0);
        for(int i=0;i<block;i++)input[2*i+1]=.5f;
        for(int k=0;k<200;++k)engine.process(input.data(),output.data(),block,2,1,pass);
        check(std::abs(output.back()-.125f)<.001f);
        input[1]=std::numeric_limits<float>::quiet_NaN();
        engine.control.bypass=false; engine.control.output=1;
        for(int i=1;i<block;i++)input[2*i+1]=i%2?10000:std::numeric_limits<float>::infinity();
        for(int k=0;k<30;k++)engine.process(input.data(),output.data(),block-k%5,2,1,pass);
        for(int i=0;i<block;i++)check(std::isfinite(output[2*i]) && std::abs(output[2*i])<=.79f && output[2*i]==output[2*i+1]);
    }
    tf::Cabinet cab; cab.prepare({.25f,.5f,-.2f});
    check(cab.tick(1)==.25f && cab.tick(0)==.5f && cab.tick(0)==-.2f && cab.tick(0)==0);
    std::cout<<"DSP checks passed: both rates, all five buffers, routing, limiter, mute, bypass and impulse.\n";
}
