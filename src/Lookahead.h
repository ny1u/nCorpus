#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nc {
// Peak detector and audio delay share the same sample clock. Carry the
// bypass contributions with the mixed sample, including their automation.
struct Lookahead {
    static constexpr int latency=64;
    static constexpr int mask=latency-1;
    struct Sample { double l=0,r=0,bypassL=0,bypassR=0,active=0; };
    struct Peak { double value=0; uint32_t time=0; };
    struct Mean {
        static constexpr int length=latency/2+1;
        std::array<double,length> history{};
        int index=0;
        double sum=0;
        double tick(double v){
            sum+=v-history[index];
            history[index]=v;
            if(++index==length)index=0;
            return sum/length;
        }
    };
    std::array<Sample,latency> buffer{};
    std::array<Peak,latency> peaks{};
    uint32_t clock=0,head=0,tail=0;
    Mean first,second;
    double gain=1,fast=0,slow=0;
    void prepare(double sr){
        *this={};
        fast=1-std::exp(-1/(.005*sr));
        slow=1-std::exp(-1/(.25*sr));
    }
    Sample tick(Sample in,double& applied){
        const auto delayed=buffer[clock&mask];
        buffer[clock&mask]=in;
        const double peak=std::max(std::abs(in.l),std::abs(in.r));
        // Monotonic queue. Unsigned differences also work across clock wrap.
        if(head!=tail && clock-peaks[head&mask].time>=latency)++head;
        if(peak>1){
            while(head!=tail && peaks[(tail-1)&mask].value<=peak)--tail;
            peaks[tail++&mask]={peak,clock};
        }
        ++clock;
        const double ceiling=head==tail?1.:1./peaks[head&mask].value;
        const double mix=std::clamp((.92-gain)/.07,0.,1.);
        gain=std::min(ceiling,gain+(1-gain)*std::lerp(slow,fast,mix));
        if(gain>1.-1.e-12)gain=1;
        // Smooth attenuation, not signal, so an idle line starts at unity.
        applied=std::clamp(1.-second.tick(first.tick(1.-gain)),0.,1.);
        applied=std::min(applied,1./std::max({1.,std::abs(delayed.l),std::abs(delayed.r)}));
        return delayed;
    }
};
}
