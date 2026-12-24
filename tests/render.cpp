#include "Engine.h"
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <iomanip>

// Interleaved float32 in/out. Parameter columns are the raw values in Parameters.h.
int main(int argc,char** argv){
    if(argc!=5&&argc!=6)return 2;
    std::ifstream input(argv[1],std::ios::binary|std::ios::ate), jobs(argv[2]);
    if(!input||!jobs)return 3;
    auto size=input.tellg();
    if(size<=0||size%8)return 4;
    std::vector<float> audio(size/4),result(size/4);
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(audio.data()),size))return 5;
    nc::Engine e;
    uint32_t seed=argc==6?uint32_t(std::stoul(argv[5])):0;
    nc::Params p;
    std::string name;
    while(jobs>>name){
        for(float& v:p)if(!(jobs>>v))return 6;
        if(argc==6)e.setRandomSeed(seed++);
        e.prepare(std::stod(argv[4]));
        e.begin(p,120,0,true);
        constexpr size_t shift=2*nc::Lookahead::latency;
        for(size_t j=0;j<audio.size()+shift;j+=2){
            auto y=j<audio.size()?e.tick(audio[j],audio[j+1]):e.tick(0,0);
            if(j<shift)continue;
            if(!std::isfinite(y.l)||!std::isfinite(y.r))return 7;
            result[j-shift]=y.l; result[j+1-shift]=y.r;
        }
        std::ofstream out(std::string(argv[3])+"/"+name+".f32",std::ios::binary);
        if(!out.write(reinterpret_cast<const char*>(result.data()),size))return 8;
    }
    return 0;
}
