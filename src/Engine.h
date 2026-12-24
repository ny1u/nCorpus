#pragma once
#include "Resonator.h"
#include "Lookahead.h"

namespace nc {
struct Frame {float l,r;};
struct LfoState {
    // Estimated initial free-running phase. Sync replaces it with host PPQ.
    double phase=1./32.;
    int64_t cycle=0;
    uint32_t seed=0;
    double noise(int64_t index) const {
        uint32_t v=uint32_t(index)*747796405u+2891336453u+seed;
        v=((v>>((v>>28)+4))^v)*277803737u;
        // Repeated plateaux in the captures suggest a finite pool of levels.
        // Stratify the distribution without storing a reference sequence.
        constexpr int levels=48;
        return (int((uint64_t((v>>22)^v)*levels)>>32)+.5)*(2./levels)-1.;
    }
    double get(int shape,double offset,int ch) const {
        double x=phase+offset;
        // PPQ and accumulated phase can differ by a few ulps at a step.
        // Round far below sample resolution before choosing the random cell.
        if(shape>=5)x=std::round(x*1.e10)*1.e-10;
        auto n=int64_t(std::floor(x));x-=n;
        switch(shape){
            case 0:return std::sin(tau*x);
            case 1:return x<.5?-1.:1.;
            case 2:return 1-4*std::abs(.5-x);
            case 3:return 2*x-1;
            case 4:return 1-2*x;
            // Both channels read the same random trajectory, staggered in time.
            case 5:return noise((cycle+n)*2+int64_t(std::floor(2*x-.5*ch)));
            default:
                x-=.5*ch;
                if(x<0){--n;x+=1;}
                return std::lerp(noise(cycle+n),noise(cycle+n+1),x);
        }
    }
    void advance(double amount){
        phase+=amount;
        auto n=int64_t(std::floor(phase));phase-=n;cycle+=n;
    }
};
class Engine {
    static constexpr int quantum=32;
    struct Channel {
        ModalBank body;
        Guide guide;
        BleedPath bleed;
        Biquad hp,lp;
        LfoState lfo;
        double hz=0;
        double process(double input,bool air,double filter){
            double x=air?guide.tick(input):body.tick(input)+bleed.tick(input);
            if(filter>0)x=std::lerp(x,lp.tick(hp.tick(x)),filter);
            return x;
        }
    } ch[2];
    Lookahead limiter;
    uint32_t randomSeed=0;
    Params target=defaults(),p=defaults();
    double sr=44100,bpm=120,pitchWheel=0,modePitch=0,gateLoss=1,peakDecay=0;
    double width=1,wet=1,dry=0,wetGain=1,activation=1,ramp=1;
    std::array<uint64_t,128> held{};
    uint64_t stamp=0;
    int note=0,until=0,model=0;
    bool down=false,fresh=true,force=true,changing=false;
    static double beats(int k){
        constexpr double periods[]{1./16,1./12,1./8,1./6,1./4,1./3,1./2,2./3,1,4./3,2,3,4,6,8,12,16,24,32,48,64,128};
        return periods[k];
    }
    void priority(){
        uint64_t prev=0;
        for(int i=0;i<128;++i)if(held[i]>prev){
            note=i;prev=held[i];if(target[Priority]>.5f)break;
        }
        down=prev!=0;
    }
    void update(){
        bool dirty=force;
        force=false;
        bool geometry=fresh,filterChanged=fresh;
        const double alpha=fresh?1.:1-std::exp(-quantum/(.003*sr));
        if(fresh){model=int(target[Model]);p=target;}
        if(model!=int(target[Model])&&activation<=.0001){
            model=int(target[Model]);
            for(auto& c:ch){c.body.clear();c.guide.clear();c.bleed={};}
            geometry=dirty=true;
        }
        if(changing){
            changing=false;
            for(int i=0;i<Count;++i)if(p[i]!=target[i]){
                bool immediate=discrete(i)&&spec[i].kind!=Switch;
                if(immediate||std::abs(target[i]-p[i])<1e-6*std::max(1.f,std::abs(target[i])))p[i]=target[i];
                else {p[i]=float(p[i]+(target[i]-p[i])*alpha);changing=true;}
                if(i==Quality||i==Hit||i==Ratio||i==Inharm||i==Bright||i==PosL||i==PosR)geometry=true;
                if(i==Freq||i==Band)filterChanged=true;
                dirty=true;
            }
        }
        p[Model]=float(model);
        bool air=model>=Pipe;
        const double base=tuneOctaves(p[Tune]);
        const double midiBase=noteHz(note+p[Transpose]+p[Fine]*.01+pitchWheel*p[Bend]);
        // Live starts the MIDI-controlled resonator at note 0 before its first note.
        // Fine is in cents, and applies exclusively to the MIDI tuning path.
        const double mixPitch=target[Midi]>.5f?1.:0.;
        modePitch+=alpha*(mixPitch-modePitch);
        if(std::abs(mixPitch-modePitch)<1.e-6)modePitch=mixPitch;
        double loss=1;
        if(target[Gate]>.5f&&!down&&stamp>0){
            loss=std::pow(300.,p[OffDecay]);
            if(p[OffDecay]>=.9999f){
                for(auto& c:ch){c.body.clear();c.guide.clear();c.bleed={};}
            }
        }
        if(gateLoss!=loss){gateLoss=loss;dirty=true;}
        const bool sync=target[Sync]>.5f,spin=!sync&&target[StereoMode]>.5f&&p[Shape]<5;
        const double freeRate=p[Rate]+std::min(p[Rate],1.f-p[Rate])/127.;
        double rate=sync?bpm/(60.*beats(int(p[Division]))):rateHz(freeRate);
        double depth=p[Lfo]*p[Amount];
        if(p[Shape]>=5)ch[1].lfo=ch[0].lfo; // also after leaving Spin
        for(int k=0;k<2;++k){
            auto& c=ch[k];
            // Random shapes showed a constant time offset at two free rates.
            // Apply once on startup, never on a rate change or a PPQ seek.
            if(fresh&&!sync&&p[Shape]>=5)c.lfo.phase=.095*rate;
            double offset=sync?p[Offset]/360.:0.;
            if(!spin&&k&&p[Shape]<5)offset+=p[Phase]/360.;
            double mod=depth>0?c.lfo.get(int(p[Shape]),offset,k)*depth:0.;
            if(target[Lfo]>.5f)c.lfo.advance(rate*(spin?1+(k?-1:1)*p[Spin]:1.)*quantum/sr);
            double detune=p[Spread]>0?(1+126*p[Spread])/127.:p[Spread];
            double offsetOct=mod+(k?-1:1)*detune/12.;
            double normalHz=261.62*octave(base+offsetOct);
            double f=std::clamp(std::lerp(normalHz,midiBase*octave(offsetOct),modePitch),4.,sr*.22);
            if(filterChanged){
                double spread=std::exp2(.5*p[Band]);
                c.hp.set(std::max(50.,1.023*p[Freq]/spread),sr,true);
                c.lp.set(std::min(18000.,1.023*p[Freq]*spread),sr,false);
            }
            if(dirty||f!=c.hz){
                c.hz=f;
                if(geometry&&!air)c.body.geo.calculate(p,k);
                double time=timeScale(p[Decay]);
                if(air)c.guide.tune(model,f,sr,time,p[Radius],p[Opening],loss);
                else {
                    c.body.tune(f,sr,time,p[Material],loss);
                    c.bleed.tune(c.body.geo,f,sr,time,loss,p);
                }
            }
            if(air)c.guide.flush();else {c.body.flush();c.bleed.x=clean(c.bleed.x);c.bleed.y=clean(c.bleed.y);}
        }
        pitch=float(std::sqrt(ch[0].hz*ch[1].hz));
        if(dirty||fresh){
            constexpr std::array amount{0.,.1,.25,.5,.75,.9,1.};
            constexpr std::array wetCurve{0.,.24879266,.5502733,.87859523,1.0160723,1.0229097,1.};
            constexpr std::array dryCurve{.9743092,.9968125,.9890887,.8489817,.5295023,.2389067,0.};
            // The same centre detent and two half-ranges as the free Tune control.
            width=.5+tuneOctaves(p[Width])*.125;
            wet=curve(p[Mix],amount,wetCurve);dry=curve(p[Mix],amount,dryCurve);
            constexpr std::array scale{0.,.25,.5,.75,1.},db{-15.11811,-7.559055,0.,7.440945,14.88189};
            wetGain=std::pow(10.,curve(p[Gain],scale,db)/20.);
        }
        fresh=false;until=quantum;
    }
public:
    float pitch=0,energy=0,reduction=0;
    void setRandomSeed(uint32_t seed){randomSeed=seed;} // before prepare()
    void reset(){
        for(auto& c:ch){c.body.clear();c.guide.clear();c.bleed={};c.lfo={};c.lfo.seed=randomSeed;c.hp={};c.lp={};c.hz=0;}
        modePitch=0;held.fill(0);down=false;stamp=0;pitchWheel=0;note=0;
        fresh=force=true;changing=false;until=0;limiter.prepare(sr);gateLoss=activation=1;pitch=energy=reduction=0;
    }
    void prepare(double sampleRate){
        sr=std::clamp(sampleRate,8000.,384000.);
        peakDecay=std::exp(-1/(.15*sr));ramp=1/(.003*sr);
        reset();
    }
    void begin(const Params& next,double tempo,double ppq,bool playing){
        if(target!=next||fresh){
            target=next;
            for(int i=0;i<Count;++i){
                auto& v=target[i];auto& d=spec[i];
                v=std::isfinite(v)?std::clamp(v,d.lo,d.hi):d.initial;
                if(discrete(i))v=std::round(v);
            }
            priority();changing=force=true;
        }
        bpm=std::isfinite(tempo)?std::clamp(tempo,1.,999.):120;
        if(playing&&target[Sync]>.5f&&std::isfinite(ppq)&&std::abs(ppq)<1.e12){
            double x=(ppq+until*bpm/(60*sr))/beats(int(target[Division]));
            for(auto& c:ch){c.lfo.phase=x-std::floor(x);c.lfo.cycle=int64_t(std::floor(x));}
        }
    }
    void midi(int status,int a,int b){
        a&=127;b&=127;
        switch(status&240){
            case 144: if(b>0){held[a]=++stamp;break;}[[fallthrough]];
            case 128: held[a]=0;break;
            case 224:pitchWheel=((a+128*b)-8192)/8192.;break;
            case 176:if(a==123||a==120){held.fill(0);if(a==120)for(auto& c:ch){c.body.clear();c.guide.clear();c.bleed={};}}else return;break;
            default:return;
        }
        priority();force=true;until=0;
    }
    Frame tick(float l,float r){
        if(until==0)update();
        --until;
        if(!std::isfinite(l))l=0;
        if(!std::isfinite(r))r=0;
        double bypass=p[Bypass];
        bool muted=target[Gate]>.5f&&stamp&&!down&&p[OffDecay]>=.9999;
        if(model!=int(target[Model]))activation=std::max(0.,activation-ramp);
        else activation=std::min(1.,activation+ramp);
        double send=muted?0:wet*(1-bypass)*activation;
        bool air=model>=Pipe;
        double a=ch[0].process(l*send,air,p[Filter]),b=ch[1].process(r*send,air,p[Filter]);
        double mid=.5*(a+b),side=.5*(a-b)*width;
        double x=wetGain*(mid+side)*activation;
        double y=wetGain*(mid-side)*activation;
        double gain;
        // Matched hot partial mixes show common attenuation of dry + wet.
        // Delay the unprocessed host bypass separately and never clamp it.
        auto out=limiter.tick({x+l*dry,y+r*dry,l*bypass,r*bypass,1-bypass},gain);
        reduction=float((1-gain)*out.active);
        energy=float(std::max(energy*peakDecay,std::max(std::abs(out.l),std::abs(out.r))*gain*out.active));
        double left=out.bypassL+out.l*gain*out.active;
        double right=out.bypassR+out.r*gain*out.active;
        return {float(clean(left)),float(clean(right))};
    }
};
} // namespace nc
