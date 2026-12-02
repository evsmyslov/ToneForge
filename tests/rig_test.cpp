#define DR_WAV_IMPLEMENTATION
#include "verify.hpp"
namespace tf {
std::span<const unsigned char> resource(int id){
    static std::array<std::vector<unsigned char>,7> assets;
    auto& asset=assets.at(size_t(id-101));
    if(asset.empty()) asset=readFile(fs::path(TF_ASSETS)/("asset"+std::to_string(id)+(id<=105?".nam":".wav")),32*1024*1024);
    return asset;
}
}
int main(){return verify();}
