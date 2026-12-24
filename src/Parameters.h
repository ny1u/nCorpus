#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace nc {
enum Id {
    Model, Quality, Tune, Transpose, Fine, Spread, Decay, Material, Radius, Bright, Inharm,
    Opening, Ratio, Hit, PosL, PosR, Lfo, Shape, Sync, Rate, Division, StereoMode, Spin,
    Phase, Offset, Amount, Filter, Freq, Band, Midi, Priority, Bend, Gate, OffDecay,
    Gain, Width, Bleed, Mix, Bypass, Count
};
enum ModelId { Beam, Marimba, String, Membrane, Plate, Pipe, Tube };
enum Kind { Percent, Decimal, Integer, Hertz, Seconds, Decibels, Semitones, Cents, Degrees, Choice, Switch };
struct Spec {
    const char* id;
    const char* name;
    float lo,hi,initial;
    Kind kind;
    const char* choices = "";
};
inline constexpr Spec spec[Count] {
    {"ResonanceType","Resonator",0,6,0,Choice,"Beam|Marimba|String|Membrane|Plate|Pipe|Tube"},
    {"ResonatorQuality","Quality",0,3,2,Choice,"Eco|Low|Med|High"},
    {"Frequency","Tune",0,1,.5f,Hertz},
    {"Transpose","Transpose",-48,48,0,Semitones},
    {"FineTranspose","Fine",-50,50,0,Cents},
    {"Detune","Spread",-1,1,0,Percent},
    {"Decay","Decay",0,1,.5f,Seconds},
    {"FreqDamping","Material",-1,1,0,Percent},
    {"Radius","Radius",0,1,.5f,Percent},
    {"AmpFreq","Bright",-1,1,0,Percent},
    {"Inharmonics","Inharm",-1,1,0,Percent},
    {"TubeOpening","Opening",0,1,1,Percent},
    {"Ratio","Ratio",0,1,.5f,Percent},
    {"ExcitationX","Hit",0,1,.5f,Percent},
    {"ListeningXL","Pos. L",0,1,.1f,Percent},
    {"ListeningXR","Pos. R",0,1,.9f,Percent},
    {"LfoOnOff","LFO",0,1,0,Switch},
    {"LfoType","Shape",0,6,0,Choice,"Sine|Square|Triangle|Saw up|Saw down|Random|Smooth"},
    {"LfoSync","LFO Sync",0,1,0,Choice,"Hz|Sync"},
    {"LfoRate","Rate",0,1,.5f,Hertz},
    {"LfoSyncRate","Division",0,21,4,Choice,"1/64|1/48|1/32|1/24|1/16|1/12|1/8|1/6|1/4|1/3|1/2|3/4|1|3/2|2|3|4|6|8|12|16|32"},
    {"LfoStereoMode","LFO Stereo",0,1,0,Choice,"Phase|Spin"},
    {"LfoSpin","Spin",0,.5f,0,Percent},
    {"LfoPhase","Phase",0,360,180,Degrees},
    {"LfoOffset","Offset",0,360,0,Degrees},
    {"LfoAmount","Amount",0,1,0,Percent},
    {"FilterOn","Filter",0,1,0,Switch},
    {"FilterMidFreq","Freq",50,18000,1000,Hertz},
    {"FilterBandWidth","Bandwidth",.5f,9,4,Decimal},
    {"MidiPitch","MIDI Freq",0,1,0,Switch},
    {"MidiMode","Priority",0,1,0,Choice,"Last|Low"},
    {"PitchBendRange","PB Range",0,24,5,Semitones},
    {"MidiGate","Off Decay",0,1,0,Switch},
    {"DecayOnNoteOff","Damping",0,1,0,Percent},
    {"Drive","Gain",0,1,.5f,Decibels},
    {"StereoWidth","Width",0,1,1,Percent},
    {"Bleed","Bleed",0,1,0,Percent},
    {"DryWet","Dry/Wet",0,1,.5f,Percent},
    {"bypass","Bypass",0,1,0,Switch}
};
using Params = std::array<float, Count>;
inline Params defaults() {
    Params p{};
    for(int i=0;i<Count;++i) p[i]=spec[i].initial;
    return p;
}
inline double noteHz(double n) { return 440*std::exp2((n-69)/12); }
inline double tuneHz(double v) { return noteHz(60+96*(v-.5)); }
inline double decaySec(double v) { return 0.05*std::pow(700.,v); }
inline double gainDb(double v) { return 30*(v-.5); }
inline double rateHz(double v) { return .01*std::pow(1000.,v); }
inline double display(int i,double v) {
    if(i==Tune) return tuneHz(v);
    if(i==Decay) return decaySec(v);
    if(i==Gain) return gainDb(v);
    if(i==Rate) return rateHz(v);
    if(spec[i].kind==Percent) return v*100;
    return v;
}
inline float raw(int i,double v) {
    const auto& d=spec[i];
    if(!std::isfinite(v))return d.initial;
    if(v<=display(i,d.lo))return d.lo;
    if(v>=display(i,d.hi))return d.hi;
    if(i==Tune)v=.5+std::log2(v/noteHz(60))/8;
    else if(i==Rate)v=std::log(v/.01)/std::log(1000.);
    else if(i==Decay)v=std::log(v/.05)/std::log(700.);
    else if(i==Gain)v=v/30+.5;
    else if(d.kind==Percent)v/=100.;
    return std::clamp(float(v),d.lo,d.hi);
}
inline bool discrete(int i) {
    auto k=spec[i].kind;
    return k==Integer || k==Semitones || k==Cents || k==Choice || k==Switch;
}
} // namespace nc

