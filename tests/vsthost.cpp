// Offline integration test for the Windows VST3 bundle. Uses only public SDK interfaces.
#define NOMINMAX
#include "Parameters.h"
#include "Lookahead.h"
#include <windows.h>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstevents.h"
#include <iostream>
#include <vector>
#include <fstream>
#include <cmath>
#include <cstring>
#include <algorithm>
using namespace Steinberg;
using namespace Steinberg::Vst;
#define CHECK(x) do { if(!(x)){std::cerr<<"failed: "<<#x<<" at "<<__LINE__<<"\n";return 1;} }while(false)
#define LOCAL_OBJECT \
    tresult PLUGIN_API queryInterface(const TUID,void** out) override { *out=nullptr;return kNoInterface;} \
    uint32 PLUGIN_API addRef() override {return 1;} \
    uint32 PLUGIN_API release() override {return 1;}
struct Value : IParamValueQueue {
    LOCAL_OBJECT
    ParamID id=0;
    ParamValue v=0;
    ParamID PLUGIN_API getParameterId() override{return id;}
    int32 PLUGIN_API getPointCount() override{return 1;}
    tresult PLUGIN_API getPoint(int32 index,int32& offset,ParamValue& value) override{
        offset=0;value=v;return index==0?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API addPoint(int32,ParamValue,int32&) override{return kNotImplemented;}
};
struct Notes : IEventList {
    LOCAL_OBJECT
    Event event{};
    int32 PLUGIN_API getEventCount() override{return 1;}
    tresult PLUGIN_API getEvent(int32 i,Event& e) override{e=event;return i==0?kResultOk:kResultFalse;}
    tresult PLUGIN_API addEvent(Event&) override{return kNotImplemented;}
};
struct Changes : IParameterChanges {
    LOCAL_OBJECT
    Value q[nc::Count];
    int32 PLUGIN_API getParameterCount() override{return nc::Count;}
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override{return i>=0&&i<nc::Count?q+i:nullptr;}
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID&,int32&) override{return nullptr;}
};
int wmain(int argc,wchar_t**argv){
    CHECK(argc==4);
    constexpr int renderRate=44100;
    auto dll=LoadLibraryW(argv[1]);CHECK(dll);
    auto init=(bool(PLUGIN_API*)())GetProcAddress(dll,"InitDll");
    auto stop=(bool(PLUGIN_API*)())GetProcAddress(dll,"ExitDll");
    auto get=(IPluginFactory*(PLUGIN_API*)())GetProcAddress(dll,"GetPluginFactory");
    CHECK(init&&stop&&get&&init());
    auto factory=get();CHECK(factory);
    PClassInfo ci{};
    CHECK(factory->getClassInfo(0,&ci)==kResultOk);
    CHECK(std::strcmp(ci.name,"nCorpus")==0);
    IComponent* component=nullptr;
    CHECK(factory->createInstance(ci.cid,IComponent_iid,(void**)&component)==kResultOk);
    CHECK(component->initialize(nullptr)==kResultOk);
    IAudioProcessor* proc=nullptr;
    CHECK(component->queryInterface(IAudioProcessor_iid,(void**)&proc)==kResultOk);
    TUID cid{};
    CHECK(component->getControllerClassId(cid)==kResultOk);
    IEditController* ctrl=nullptr;
    CHECK(factory->createInstance(cid,IEditController_iid,(void**)&ctrl)==kResultOk);
    CHECK(ctrl->initialize(nullptr)==kResultOk);
    IConnectionPoint *a=nullptr,*b=nullptr;
    CHECK(component->queryInterface(IConnectionPoint_iid,(void**)&a)==kResultOk);
    CHECK(ctrl->queryInterface(IConnectionPoint_iid,(void**)&b)==kResultOk);
    a->connect(b);b->connect(a);
    Changes changes;
    for(int i=0;i<nc::Count;++i){
        ParameterInfo info{};
        CHECK(ctrl->getParameterInfo(i,info)==kResultOk);
        if(i==nc::Bypass) CHECK(info.flags&ParameterInfo::kIsBypass);
        changes.q[i].id=info.id;
        changes.q[i].v=i==nc::Mix?1.:info.defaultNormalizedValue;
    }
    CHECK(component->getBusCount(kEvent,kInput)>=1);
    std::ifstream in(argv[2],std::ios::binary);
    std::ofstream out(argv[3],std::ios::binary);
    CHECK(in&&out);
    for(int sr:{48000,88200,96000,176400,192000,44100}){
        double saved[nc::Count];
        for(int i=0;i<nc::Count;++i)saved[i]=changes.q[i].v;
        SpeakerArrangement arr=SpeakerArr::kStereo;
        CHECK(proc->setBusArrangements(&arr,1,&arr,1)==kResultOk);
        ProcessSetup setup{kOffline,kSample32,1024,double(sr)};
        CHECK(proc->setupProcessing(setup)==kResultOk);
        component->activateBus(kAudio,kInput,0,true);component->activateBus(kAudio,kOutput,0,true);
        CHECK(component->setActive(true)==kResultOk);
        CHECK(proc->setProcessing(true)==kResultOk);
        std::cout<<sr<<" Hz latency "<<proc->getLatencySamples()<<std::endl;
        constexpr int latency=nc::Lookahead::latency;
        CHECK(proc->getLatencySamples()==latency);
        int skip=latency;
        bool flushed=false;
        float previous[2*latency]{};
        float packet[2048]{},l[1024]{},r[1024]{};
        float* channels[2]={l,r};
        AudioBusBuffers bus;bus.numChannels=2;bus.channelBuffers32=channels;
        ProcessData data;data.numInputs=data.numOutputs=1;data.inputs=data.outputs=&bus;
        data.processMode=kOffline;data.inputParameterChanges=&changes;
        for(int block=0;;block++){
            int n=(block%3==0)?1024:(block%3==1?127:64);
            if(sr==renderRate){
                in.read((char*)packet,8*n);n=int(in.gcount()/8);
                if(!n){
                    if(flushed)break;
                    flushed=true;n=latency;
                    std::fill_n(packet,2*n,0.f);
                }
            }else {
                if(block==250)break;
                for(int i=0;i<n;++i){
                    packet[2*i]=.25f*std::sin(float(i)*.27f);
                    packet[2*i+1]=.19f*std::cos(float(i)*.133f);
                }
            }
            for(int i=0;i<n;++i){l[i]=packet[i*2];r[i]=packet[i*2+1];}
            bus.silenceFlags=0;data.numSamples=n;
            changes.q[nc::Bypass].v=(sr!=renderRate && block>=75 && block<120)?1.:0.;
            if(sr!=renderRate && block>=150)
                for(int i=0;i<nc::Count;++i)changes.q[i].v=((block+i*17)%100)/99.;
            CHECK(proc->process(data)==kResultOk);
            if(sr!=renderRate && block==119){
                CHECK(n==latency);
                for(int i=0;i<n;++i){CHECK(l[i]==previous[2*i] && r[i]==previous[2*i+1]);}
            }
            if(sr!=renderRate && block==144){CHECK(std::abs(l[50]-packet[100])>.00001f);}
            if(sr!=renderRate&&block==118)std::copy_n(packet+2*(n-latency),2*latency,previous);
            float peak=0;
            for(int i=0;i<n;++i){
                CHECK(std::isfinite(l[i]+r[i]));
                peak=std::max(peak,std::abs(l[i])+std::abs(r[i]));
                packet[2*i]=l[i];packet[2*i+1]=r[i];
            }
            if(sr!=renderRate) CHECK(peak<5.f);
            if(sr==renderRate){
                int trim=std::min(n,skip);skip-=trim;
                out.write((char*)(packet+2*trim),8*(n-trim));
            }
        }
        if(sr==48000){
            for(int i=0;i<nc::Count;++i)changes.q[i].v=saved[i];
            changes.q[nc::Model].v=2./6;
            for(int i:{nc::Quality,nc::Bright,nc::Hit,nc::PosL})changes.q[i].v=0;
            changes.q[nc::Midi].v=1;
            CHECK(component->activateBus(kEvent,kInput,0,true)==kResultOk);
            Notes notes;
            notes.event.type=Event::kNoteOnEvent;
            notes.event.sampleOffset=23;
            notes.event.noteOn.pitch=69;
            notes.event.noteOn.velocity=.9f;
            notes.event.noteOn.noteId=1;
            data.numSamples=512;
            for(int cents:{-50,0,50}){
                changes.q[nc::Fine].v=.5+cents*.01;
                double last=0,first=0,prev=0;
                int count=0;
                for(int j=0;j<90;++j){
                    std::fill_n(l,512,0.f);std::fill_n(r,512,0.f);
                    if(j==20)l[0]=.1f;
                    bus.silenceFlags=0;
                    data.inputEvents=j==0&&cents==-50?&notes:nullptr;
                    CHECK(proc->process(data)==kResultOk);
                    if(j<26){prev=l[511];continue;}
                    for(int t=0;t<512;++t){
                        if(l[t]>0&&prev<=0){
                            last=j*512+t-l[t]/(l[t]-prev);
                            if(count++==0)first=last;
                        }
                        prev=l[t];
                    }
                }
                double hz=sr*(count-1)/(last-first);
                std::cout<<"MIDI A4 Fine "<<cents<<" Hz "<<hz<<std::endl;
                CHECK(count>50&&std::abs(hz-440*std::exp2(cents/1200.))<.12);
            }
        }
        proc->setProcessing(false);component->setActive(false);
        for(int i=0;i<nc::Count;++i)changes.q[i].v=saved[i];
    }
    a->disconnect(b);b->disconnect(a);a->release();b->release();
    ctrl->terminate();ctrl->release();proc->release();component->terminate();component->release();
    factory->release();stop();FreeLibrary(dll);
}


