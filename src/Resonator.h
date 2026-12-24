#pragma once
#include "Parameters.h"
#include <cstdint>

namespace nc {
constexpr double pi=3.14159265358979323846;
constexpr double tau=2*pi;
constexpr double ln1000=6.907755278982137;
inline double unit(double x){return std::clamp(x,0.,1.);}
inline double clean(double x){return std::isfinite(x)&&std::abs(x)>1e-28?x:0.;}
template<size_t N> double curve(double x,const std::array<double,N>& xs,const std::array<double,N>& ys){
    size_t i=1;
    while(i+1<N&&x>xs[i])++i;
    return std::lerp(ys[i-1],ys[i],unit((x-xs[i-1])/(xs[i]-xs[i-1])));
}
inline double octave(double x){
    // Cubic fitted to delay-derived pitch. Preserve both octave boundaries.
    int n=int(std::floor(x));
    double u=x-n;
    return std::ldexp(1+u*(.69314718+u*(.24022651+.06662631*u)),n);
}
inline double tuneOctaves(double x){
    return 8*(x-.5+std::min(x,1.-x)*unit(std::abs(x-.5)*1000)/127.);
}
inline double bipolar(double v){
    if(v==0||std::abs(v)>=1)return v;
    double index=v>0 ? 64.+63*v : 63.5*(1+v);
    return (2*std::floor(index+1e-5)-127)/127.;
}
inline double timeScale(double x){
    double index=std::floor((x<.5?128*x:126*x+1)+1.e-5);
    return std::pow(700.,index/127.);
}
// Between the highest fully present and lowest missing modes in the
// sweeps. Taper over the unobserved interval to avoid a hard gain step.
inline double upperBand(double f){
    return unit((5./12.-f)*4000.);
}
inline double materialFactor(double ratio,double exponent){
    return exponent==0?1.:octave(((exponent>0?5.:0.)-std::log2(ratio))*exponent);
}
inline double damping(double f){
    return std::sin(tau*f)/(tau*f*(1-2*f));
}
// Fit from short, isolated modes. Quantise the two recurrence coefficients
// independently before converting to a stable rotation. Small phase errors
// at low frequencies otherwise accumulate over the longest decay settings.
struct Rotation {
    double c,s,power;
};
inline Rotation rotation(double f,double loss){
    const auto inv=1.f/float(1.+loss);
    const double c=float(std::cos(tau*f))*inv;
    const double r2=float(1.-loss)*inv;
    const double s2=r2-c*c;
    if(s2>1.e-10&&r2<1.)return {c,std::sqrt(s2),r2};
    // At very low pitch, high Fs or extreme damping, float rounding can
    // collapse the rotation or make the decay infinite.
    const double r=std::exp(-loss);
    const double w=std::sqrt(std::max(1.e-10,tau*f*tau*f-loss*loss));
    return {r*std::cos(w),r*std::sin(w),r*r};
}
inline double tailLength(const Params& p){
    double t=.04275*timeScale(p[Decay]);
    if(int(p[Model])>=Pipe)return std::min(120.,2.5*t+1);
    return std::min(240.,t*std::pow(8.,std::max(0.f,p[Material]))*1.35+.1);
}
inline double bar(int n,bool marimba){
    // Free-free flexural roots and the fitted low branches of the undercut bar.
    constexpr double freeRatios[]={1.,2.75644,5.404394,8.933106,13.344517,18.638211,24.814183,31.872444,
                                   39.812982,48.635811,58.340915,68.92831};
    constexpr double tunedRatios[]={1.,3.960352,10.669269,19.170698,27.004832,37.275703,49.627412,63.743652};
    if(!marimba&&n<=12)return freeRatios[n-1];
    if(marimba&&n<=8)return tunedRatios[n-1];
    return marimba ? .8822651*(n+.5)*(n+.5) : .44114115*(n+.5)*(n+.5);
}
inline double shapeAt(int n,double position,int grid){
    double x=grid*position;
    int j=int(x);
    return std::lerp(std::sin(pi*n*j/grid),std::sin(pi*n*(j+1)/grid),x-j);
}
inline double position(double x,bool excite){
    // Both pickups and the exciter use the positive half of the device grid.
    const double index=x<=0?0:1+2*std::floor(31.5*x);
    return .5-(excite?.45:.49)*index/127;
}
struct Geometry {
    struct Partial {double ratio,weight;};
    std::array<Partial,70> modes{};
    int count=0;
    void calculate(const Params& p,int ch) {
        constexpr int limits[]{4,16,30,70},grids[]{4,6,7,10};
        int q=int(p[Quality]),model=int(p[Model]);
        int size=limits[q];count=0;
        bool sheet=model==Membrane||model==Plate;
        double hit=position(p[Hit],true),pos=position(p[ch?PosR:PosL],false);
        int grid=sheet?grids[q]:size+1;
        double shape=bipolar(p[Inharm]),bright=bipolar(p[Bright]);
        auto add=[&](int m,double r,double g){
            double ratio=r*octave(std::log2(r)*shape*shape*shape);
            double amp=shapeAt(m,hit,grid)*shapeAt(m,pos,grid)*g;
            modes[count++]={ratio,amp*std::pow(ratio*.25,bright)};
        };
        if(!sheet){
            for(int m=1;m<=size;++m)add(m,model==String?m:bar(m,model==Marimba),1.);
            return;
        }
        // Merge the increasing eigenfrequency sequences of the grid rows.
        // Keep degenerate pairs separate: their pickup projections differ.
        const double u=p[Ratio];
        const double a=std::pow(20.,std::floor((u<.5?128*u:126*u+1)+1.e-5)/127.);
        const double w=1/(1+a*a);
        const int nx=int(std::ceil(std::sqrt(size*a))),ny=int(std::ceil(std::sqrt(size/a)));
        std::array<int,10> next{};
        std::array<double,10> y{};
        for(int n=1;n<=ny;++n){
            next[n]=1;
            y[n]=shapeAt(n,.44561832,grid)*shapeAt(n,.44183978,grid);
        }
        while(count<size){
            double best=1.e10;
            int row=0;
            for(int n=1;n<=ny;++n){
                int m=next[n];
                double k2=w*m*m+(1-w)*n*n;
                if(m<=nx&&k2<best){best=k2;row=n;}
            }
            if(!row)break;
            add(next[row]++,model==Plate?best:std::sqrt(best),y[row]);
        }
    }
};
struct ModalBank {
    // Complex rotation has spectral radius r, even when retuned mid-tail.
    struct Mode {
        double x=0,y=0,c=0,s=0,send=0,quadrature=0;
    };
    Geometry geo;
    std::array<Mode,70> bank{};
    int active=0;
    void clear(){bank.fill({});active=0;}
    void tune(double hz,double sr,double time,double material,double gate){
        int n=0;
        double exponent=bipolar(material);
        for(int j=0;j<geo.count;++j){
            auto [ratio,weight]=geo.modes[j];
            double f=ratio*hz/sr;
            auto& m=bank[j];
            if(f>=.45||f<=0){m={};continue;}
            n=j+1;
            double d=damping(f);
            double materialLoss=materialFactor(ratio,exponent);
            double alpha=std::min(.9,160.*d*materialLoss*gate/(sr*time));
            const auto rot=rotation(f,alpha);
            m.c=rot.c;m.s=rot.s;
            m.quadrature=std::clamp(-alpha*m.c/m.s,-2.,2.);
            m.send=weight*.0169811*(44100./sr)*d*upperBand(f);
        }
        for(int j=n;j<active;++j)bank[j]={};
        active=n;
    }
    double tick(double input){
        double y=0;
        for(int j=0;j<active;++j){
            auto& m=bank[j];
            double add=input*m.send;
            double u=m.c*m.x-m.s*m.y;
            m.y=m.s*m.x+m.c*m.y;
            m.x=u+add;
            y+=u+.5*add+m.quadrature*m.y;
        }
        return y;
    }
    void flush(){
        for(int i=0;i<active;++i){auto& m=bank[i];m.x=clean(m.x);m.y=clean(m.y);}
    }
};
// Residual above the highest designed partial. A double zero at DC gives
// H(z) = g (1-z^-1)^2 / (1-2c z^-1 + r^2 z^-2). Use a damped rotation
// so sweeping the cutoff cannot destabilise a direct-form feedback pair.
struct BleedPath {
    double c=0,s=0,g=0,bx=0,by=0,x=0,y=0;
    void tune(const Geometry& geo,double hz,double sr,double time,double gate,const Params& p){
        if(!geo.count){*this={};return;}
        const double ratio=geo.modes[geo.count-1].ratio;
        const double f=ratio*hz/sr;
        if(f>=.45||f<=0){*this={};return;}
        const double mat=bipolar(p[Material]);
        const double loss=materialFactor(ratio,mat);
        const double alpha=std::min(.9,32*160.*damping(f)*loss*gate/(sr*time));
        const double w=tau*f;
        if(w<=alpha){*this={};return;}
        const auto rot=rotation(f,alpha);
        c=rot.c;s=rot.s;
        const double index=std::round(p[Bleed]*127.);
        // Even at zero, a small high-pass residue is measurable. The
        // differential level between zero and full scale remains unchanged.
        const double level=std::pow(100.,index/127.)/99.;
        g=level*std::pow(ratio*.25,bipolar(p[Bright]))*.0672457*(1+2*c+rot.power)/(4*w)
            *upperBand(f);
        bx=2*g*(c-1);by=(g*(rot.power-1)-c*bx)/s;
        x=clean(x);y=clean(y);
    }
    double tick(double input){
        const double out=x+g*input;
        const double next=c*x-s*y+bx*input;
        y=s*x+c*y+by*input;x=next;
        return out;
    }
};
struct Guide {
    // One propagation segment in each direction. Fourth-order Lagrange delay.
    static constexpr int length=16384, mask=length-1;
    std::array<float,length> forward{},backward{};
    std::array<double,5> h{};
    int cursor=0,valid=0,delay=1;
    double pole=0,b0=0,b1=0,feedback=0,drive=0,dc=0;
    double prev=0,last=0,high=0;
    void clear(){valid=0;cursor=0;prev=last=high=0;}
    void tune(int model,double hz,double sr,double time,double radius,double open,double gate){
        const bool pipe=model==Pipe;
        double d=std::clamp(sr/((pipe?2:4)*hz)+.75,3.,double(length-5));
        delay=int(std::round(d))-2;
        double frac=d-delay;
        for(int i=0;i<5;++i){
            h[i]=1;
            for(int j=0;j<5;++j)if(i!=j)h[i]*=(frac-j)/double(i-j);
        }
        constexpr std::array xs{0.,.1,.25,.38,.4,.5,.6,.64,.75,.9,1.};
        constexpr std::array ys{0.,13.,32.,48.,51.,64.,77.,82.,96.,115.,127.};
        // The first return puts reflection and normalised cutoff on a unit circle.
        // Interpolate angle so intermediate openings keep this constraint.
        constexpr std::array op{0.,.15,.35,.6,.63,.78,.85,1.};
        constexpr std::array angle{0.,.194370,.428353,.688488,.717411,.843927,.897833,1.};
        double theta=curve(open,op,angle)*pi*.5;
        double fc=(open==1.||open==0.?136.875:136.8735)*std::pow(80.,curve(radius,xs,ys)/127.)*std::max(.01,std::sin(theta));
        double k=pi*fc/sr;
        pole=(1-k)/(1+k);
        double a=open==1.?0.:std::cos(theta);
        b0=(a-k)/(1+k); b1=(-a-k)/(1+k);
        dc=std::exp(-tau*30/sr);
        drive=(pipe?1.:-1.)*260.667/hz;
        feedback=(pipe?-1.:1.)*.999*std::exp(-80.*gate/(time*hz));
    }
    double read(const std::array<float,length>& line) const {
        if(valid<delay)return 0;
        double v=0;
        for(int j=0;j<5;++j)if(valid>=delay+j)v+=line[(cursor-delay-j)&mask]*h[j];
        return v;
    }
    double tick(double input){
        double u=read(forward);
        forward[cursor]=float(input+feedback*read(backward));
        double y=b0*u+b1*prev+pole*last;
        backward[cursor]=float(y);
        cursor=(cursor+1)&mask;
        valid=std::min(length,valid+1);
        high=dc*high+y-last;prev=u;last=y;
        return drive*high;
    }
    void flush(){last=clean(last);prev=clean(prev);high=clean(high);}
};

struct Biquad {
    double z1=0,z2=0,b0=1,b1=0,b2=0,a1=0,a2=0;
    void set(double f,double sr,bool hp){
        double k=std::tan(pi*std::min(f/sr,.475));
        double inv=1/(1+k/.707+k*k);
        b0=(hp?1:k*k)*inv;b1=(hp?-2:2)*b0;b2=b0;
        a1=2*(k*k-1)*inv;a2=(1-k/.707+k*k)*inv;
    }
    double tick(double x){
        double v=b0*x+z1;
        z1=b1*x-a1*v+z2;z2=b2*x-a2*v;return v;
    }
};
} // namespace nc
