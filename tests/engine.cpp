#include "Engine.h"
#include <vector>
#include <memory>
#include <random>
#include <iostream>
#include <chrono>
#include <limits>
#include <stdexcept>
#include <cstdlib>
#include <new>
#include <atomic>

static std::atomic<int> allocations{0};
void* operator new(size_t n) {
    ++allocations;
    if(void* p=std::malloc(n?n:1))return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete(void* p,size_t) noexcept {std::free(p);}
void require(bool ok,const char* why){if(!ok){std::cerr<<why<<std::endl;std::exit(1);}}

int main(){
    using namespace nc;
    using Clock=std::chrono::steady_clock;
    auto one=std::make_unique<Engine>(),two=std::make_unique<Engine>();
    std::mt19937 rand(116);
    long long frames=0;
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}){
        for(int m=0;m<7;++m)for(int q=0;q<4;++q){
            Params p=defaults();p[Model]=float(m);p[Quality]=float(q);p[Mix]=1;
            one->prepare(fs);two->prepare(fs);
            one->begin(p,120,0,false);
            double sum=0;
            for(int j=0;j<32000;++j){
                if(j%127==0)two->begin(p,120,0,false);
                float x=(j==0)?.5f:0;
                auto a=one->tick(x,x),b=two->tick(x,x);
                require(std::isfinite(a.l)&&std::isfinite(a.r)&&a.l==b.l&&a.r==b.r,"block invariance");
                sum+=double(a.l)*a.l+double(a.r)*a.r;
                ++frames;
            }
            require(sum>1e-14,"silent model");
        }
        one->prepare(fs);
        int start=allocations;
        for(int n=0;n<1600;++n){
            Params p{};
            for(int i=0;i<Count;++i){
                float x=n%13==0?0.f:n%13==1?1.f:float(rand()%10001)/10000;
                p[i]=spec[i].lo+(spec[i].hi-spec[i].lo)*x;
                if(discrete(i))p[i]=std::round(p[i]);
            }
            p[Bypass]=float(n%43==0);
            one->begin(p,40+n%200,n*.125,n%41!=0);
            one->midi(144,36+n%48,100);
            one->midi(224,n%128,(n*3)%128);
            for(int j=0;j<std::array{0,1,7,32,63,128,255,512,1024,2048}[n%10];++j){
                if(j==17)one->midi(128,36+n%48,0);
                if(j==90)one->midi(176,123,0);
                float x=std::sin(.1f*j);
                auto y=one->tick(j==57?std::numeric_limits<float>::quiet_NaN():x,
                                 j==73?std::numeric_limits<float>::infinity():-x*.7f);
                require(std::isfinite(y.l)&&std::isfinite(y.r)&&std::abs(y.l)<1e5&&std::abs(y.r)<1e5,"automation unstable");
                ++frames;
            }
        }
        require(start==allocations,"allocation in engine");
    }
    // Estimate actual ring frequency from positive zero crossings on the audio output.
    for(int midiOn:{0,1})for(int cents:{-50,0,50}){
        auto cfg=defaults();cfg[Model]=String;cfg[Quality]=0;cfg[Mix]=1;cfg[Midi]=float(midiOn);
        cfg[Fine]=float(cents);cfg[Bright]=-1;cfg[Hit]=0;cfg[PosL]=0;
        one->prepare(48000);one->begin(cfg,120,0,false);one->midi(144,69,100);
        double prev=0,first=0,last=0;
        int n=0;
        for(int j=0;j<32000;++j){
            double v=one->tick(j==0?.1f:0,0).l;
            if(j>2000&&v>0&&prev<=0){
                last=j-v/(v-prev);
                if(n++==0)first=last;
            }
            prev=v;
        }
        double freq=48000.*(n-1)/(last-first);
        std::cout<<"Fine "<<midiOn<<" "<<cents<<" Hz "<<freq<<std::endl;
        require(n>50&&std::abs(freq-(midiOn?noteHz(69+cents*.01):261.62))<.05,"Fine frequency");
    }
    for(int model=0;model<7;++model)for(int filt:{0,1}){
        auto cfg=defaults();cfg[Model]=float(model);cfg[Mix]=1;cfg[Filter]=float(filt);cfg[Quality]=0;
        double previous=0;
        for(float bleed:{.25f,.5f,.75f,1.f}){
            one->prepare(44100);two->prepare(44100);
            cfg[Bleed]=0;one->begin(cfg,120,0,false);
            cfg[Bleed]=bleed;two->begin(cfg,120,0,false);
            double diff=0;
            for(int j=0;j<8192;++j){
                float v=j==0?.02f:0;
                diff+=std::abs(one->tick(v,v).l-two->tick(v,v).l);
            }
            require(model>=Pipe?diff==0:diff>previous,"Bleed response");previous=diff;
        }
    }
    auto p=defaults();p[Midi]=1;p[Gate]=1;p[OffDecay]=1;
    one->prepare(48000);
    one->begin(p,120,0,false);
    one->midi(144,60,100);one->midi(144,69,100);
    auto run=[&]{for(int j=0;j<4800;++j)one->tick(0,0);};
    run();require(std::abs(one->pitch-440)<.1,"last priority");
    p[Priority]=1;one->begin(p,120,0,false);run();
    require(std::abs(one->pitch-261.6256)<.1,"low priority");
    one->midi(128,60,0);run();require(std::abs(one->pitch-440)<.1,"note release");
    one->midi(224,0,96);run();require(one->pitch>490,"pitch bend");
    p=defaults();p[Mix]=1;
    one->prepare(48000);one->begin(p,120,0,false);one->tick(1,1);
    p[Mix]=0;one->begin(p,120,0,false);run();
    double tail=0;
    for(int j=0;j<1024;++j)tail+=std::abs(one->tick(0,0).l);
    require(tail>1.e-6,"mix truncated tail");
    one->prepare(48000);p[Bypass]=1;one->begin(p,120,0,false);
    for(int i=0;i<Lookahead::latency;++i){
        auto v=one->tick(i?0:.5f,i?0:-.7f);
        require(v.l==0&&v.r==0,"early bypass");
    }
    auto bypass=one->tick(0,0);
    require(bypass.l==.5f&&bypass.r==-.7f,"bypass");
    for(float mix:{0.f,1.f}){
        p=defaults();p[Mix]=mix;
        one->prepare(44100);one->begin(p,120,0,false);
        for(int i=0;i<=Lookahead::latency;++i){
            auto v=one->tick(i?0:1,0);
            require((i==Lookahead::latency)==(v.l!=0),"dry/wet latency");
        }
    }
    for(float bypassValue:{0.f,1.f}){
        p=defaults();p[Mix]=.25f;p[Bypass]=bypassValue;
        one->prepare(44100);one->begin(p,120,0,false);
        auto y=one->tick(2.f,-.5f);
        for(int i=0;i<Lookahead::latency;++i)y=one->tick(0,0);
        if(bypassValue==1)require(y.l==2.f&&y.r==-.5f,"bypass clipped");
        else require(y.l>.99f&&y.l<=1.f&&std::abs(y.r)<.35f,"limiter after mix");
    }
    Lookahead limiter;
    limiter.prepare(48000);
    limiter.clock=limiter.head=limiter.tail=UINT32_MAX-31;
    for(int i=0;i<200000;++i){
        double gain;
        auto y=limiter.tick({i<128?4.-i*.01:0.,.5},gain);
        require(gain>0&&gain<=1&&std::abs(y.l*gain)<=1.00000001,"limiter peak");
        if(i==64)require(std::abs(gain-.25)<1.e-9&&y.r==.5,"linked limiter");
        if(i==199999)require(gain>.99999,"limiter recovery");
    }
    for(int shape:{5,6})for(int sync:{0,1}){
        p=defaults();p[Shape]=float(shape);p[Sync]=float(sync);p[Amount]=.7f;p[Lfo]=1;
        one->setRandomSeed(7);two->setRandomSeed(7);
        one->prepare(48000);two->prepare(48000);
        one->begin(p,120,0,true);
        for(int j=0;j<96000;++j){
            if(j%127==0)two->begin(p,120,j/24000.,true);
            auto a=one->tick(.1f,.1f),b=two->tick(.1f,.1f);
            require(a.l==b.l&&a.r==b.r,"random block invariance");
        }
        one->prepare(48000);one->begin(p,120,0,true);one->tick(0,0);
        float prev=one->pitch;
        two->setRandomSeed(124);two->prepare(48000);two->begin(p,120,0,true);
        two->tick(0,0);
        require(prev!=two->pitch,"random seed");
    }
    std::cout<<"Stress frames "<<frames<<", Engine bytes "<<sizeof(Engine)<<std::endl;
    double sum=0;
    for(int m=0;m<7;++m)for(int mod:{0,1}){
        one->prepare(48000);
        p=defaults();p[Model]=float(m);p[Quality]=3;p[Lfo]=float(mod);p[Amount]=.4f;
        auto begin=Clock::now();
        for(int n=0;n<3750;++n){
            one->begin(p,120,n/187.5,true);
            for(int j=0;j<256;++j){
                float x=((j*7)%197-98)*.001f;
                auto y=one->tick(x,-.3f*x);
                sum+=y.l+y.r;
            }
        }
        auto elapsed=std::chrono::duration<double>(Clock::now()-begin).count();
        std::cout<<m<<" LFO "<<mod<<" realtime % "<<elapsed*5<<std::endl;
    }
    one->prepare(44100);
    for(int i=0;i<600;++i){
        p=defaults();p[Model]=float(i/90);p[Decay]=.94f;
        one->begin(p,120,2*i,true);
        for(int j=0;j<44100;++j){
            auto y=one->tick(j%379==0?.1f:0,j%401==0?.2f:0);
            sum+=y.l+y.r;
        }
    }
    require(std::isfinite(sum),"soak");
    std::cout<<"600 s passed "<<sum<<std::endl;
}
