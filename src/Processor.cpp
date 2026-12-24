#include "Processor.h"

juce::String formatValue(int i,float v) {
    using namespace nc;
    const auto& d=spec[i];
    double x=display(i,std::isfinite(v)?std::clamp(v,d.lo,d.hi):d.initial);
    auto num=[&](int digits,double factor=1.){
        const auto scale=std::pow(10.,digits);
        const auto n=std::round(x*factor*scale)/scale;
        if(n==0)return juce::String("0");
        if(!digits)return juce::String(int(n));
        return juce::String(n,digits).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    };
    switch(d.kind) {
        case Choice: return juce::StringArray::fromTokens(d.choices,"|","")[juce::roundToInt(x)];
        case Switch: return v>.5?"On":"Off";
        case Percent: return num(std::abs(x-std::round(x))<.001?0:1)+"%";
        case Seconds: return x<.99995?num(1,1000)+" ms":num(2)+" s";
        case Hertz: return x>=1000?num(i==Tune?5:3,.001)+" kHz":num(x<1?3:(x<100||i==Tune?2:1))+" Hz";
        case Decibels: return num(1)+" dB";
        case Semitones: return num(0)+" st";
        case Cents: return num(0)+" ct";
        case Degrees: return num(0)+juce::String::charToString(176);
        default: return num(d.kind==Integer?0:2);
    }
}
float parseValue(int i,juce::String s,float fallback) {
    s=s.trim().replaceCharacter(',','.').toLowerCase();
    if(!s.containsAnyOf("0123456789")) return fallback;
    double x=s.getDoubleValue();
    if(nc::spec[i].kind==nc::Hertz && s.contains("k")) x*=1000;
    if(i==nc::Decay && s.contains("ms")) x/=1000;
    return std::isfinite(x)?nc::raw(i,x):fallback;
}
static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout list;
    for(int i=0;i<nc::Count;++i) {
        auto d=nc::spec[i];
        juce::ParameterID id{d.id,1};
        if(d.kind==nc::Choice) list.add(std::make_unique<juce::AudioParameterChoice>(
            id,d.name,juce::StringArray::fromTokens(d.choices,"|",""),int(d.initial)));
        else if(d.kind==nc::Switch) list.add(std::make_unique<juce::AudioParameterBool>(id,d.name,d.initial>.5f));
        else {
            juce::NormalisableRange<float> range(d.lo,d.hi,nc::discrete(i)?1.f:0.f);
            if(i==nc::Freq) range={d.lo,d.hi,
                [](float a,float b,float v){return a*std::pow(b/a,v);},
                [](float a,float b,float v){return std::log(v/a)/std::log(b/a);}};
            auto attr=juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction([i](float v,int){return formatValue(i,v);})
                .withValueFromStringFunction([i,d](const juce::String& s){return parseValue(i,s,d.initial);});
            list.add(std::make_unique<juce::AudioParameterFloat>(id,d.name,range,d.initial,attr));
        }
    }
    return list;
}
CorpusProcessor::CorpusProcessor()
    :AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
                                    .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
     state(*this,nullptr,"nCorpus",layout()) {
    engine.setRandomSeed(uint32_t(juce::Random::getSystemRandom().nextInt()));
    setLatencySamples(nc::Lookahead::latency);
    for(int i=0;i<nc::Count;++i) {
        params[i]=state.getParameter(nc::spec[i].id);
        raw[i]=state.getRawParameterValue(nc::spec[i].id);
    }
}
bool CorpusProcessor::isBusesLayoutSupported(const BusesLayout& b) const {
    auto c=b.getMainInputChannelSet();
    return c==b.getMainOutputChannelSet() && (c==juce::AudioChannelSet::mono()||c==juce::AudioChannelSet::stereo());
}
nc::Params CorpusProcessor::snapshot() const {
    nc::Params p;
    for(int i=0;i<nc::Count;++i) p[i]=raw[i]->load(std::memory_order_relaxed);
    return p;
}
void CorpusProcessor::prepareToPlay(double sr,int) {engine.prepare(sr);}
double CorpusProcessor::getTailLengthSeconds() const {return nc::tailLength(snapshot());}
void CorpusProcessor::run(juce::AudioBuffer<float>& b,juce::MidiBuffer& midi,bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    auto p=snapshot();
    if(bypassed) p[nc::Bypass]=1;
    double tempo=120,ppq=0;
    bool transport=false;
    if(auto* ph=getPlayHead()) if(auto pos=ph->getPosition()) {
        tempo=pos->getBpm().orFallback(120.);
        if(auto q=pos->getPpqPosition()) {ppq=*q;transport=pos->getIsPlaying();}
    }
    engine.begin(p,tempo,ppq,transport);
    auto* l=b.getWritePointer(0);
    auto* r=b.getNumChannels()==2?b.getWritePointer(1):nullptr;
    int j=0;
    auto render=[&](int end) {
        while(j<end) {
            auto y=engine.tick(l[j],r?r[j]:l[j]);
            l[j]=r?y.l:.5f*(y.l+y.r);
            if(r) r[j]=y.r;
            ++j;
        }
    };
    for(const auto meta:midi) {
        if(meta.numBytes<3) continue;
        render(std::clamp(meta.samplePosition,0,b.getNumSamples()));
        engine.midi(meta.data[0],meta.data[1],meta.data[2]);
    }
    midi.clear();
    render(b.getNumSamples());
    pitch.store(engine.pitch,std::memory_order_relaxed);
    energy.store(engine.energy,std::memory_order_relaxed);
    reduction.store(engine.reduction,std::memory_order_relaxed);
}
void CorpusProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,false);}
void CorpusProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,true);}
void CorpusProcessor::getStateInformation(juce::MemoryBlock& b) {
    auto copy=state.copyState();
    copy.setProperty("uiWidth",width.load(),nullptr);
    if(auto xml=copy.createXml()) copyXmlToBinary(*xml,b);
}
void CorpusProcessor::setStateInformation(const void* data,int n) {
    if(auto xml=getXmlFromBinary(data,n);xml&&xml->hasTagName("nCorpus")) {
        width.store(std::clamp(xml->getIntAttribute("uiWidth",defaultWidth),minWidth,maxWidth));
        state.replaceState(juce::ValueTree::fromXml(*xml));
    }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new CorpusProcessor;}
