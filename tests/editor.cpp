#include "Processor.h"
#include <iostream>

#define CHECK(test) if(!(test)){std::cerr<<"Failed at "<<__LINE__<<std::endl;return 1;}
int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI gui;
    auto p=std::make_unique<CorpusProcessor>();
    p->prepareToPlay(48000,512);
    juce::AudioBuffer<float> audio(2,512);
    audio.clear();audio.setSample(0,0,.2f);audio.setSample(1,0,.2f);
    juce::MidiBuffer midi;
    p->processBlock(audio,midi);
    auto open=[](auto& processor){return std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());};
    auto ed=open(p);
    ed->setVisible(true);
    CHECK(ed->getWidth()==618&&ed->getHeight()==291);
    auto save=[](auto& editor,const char* name){
        auto im=editor->createComponentSnapshot(editor->getLocalBounds());
        juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(name));
        stream.setPosition(0);stream.truncate();
        return juce::PNGImageFormat().writeImageToStream(im,stream);
    };
    CHECK(save(ed,"editor.png"));
    const bool launch=argc==2&&std::string(argv[1])=="--link";
    for(int w:{552,618,736,920,1656}){
        ed->setSize(w,juce::roundToInt(w*346./736));
        auto probe=[&](float x,float y,bool click=false){
            juce::Point<float> pt{x*w/736.f,y*w/736.f};
            juce::MouseEvent ev(juce::Desktop::getInstance().getMainMouseSource(),pt,
                juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,ed.get(),ed.get(),juce::Time::getCurrentTime(),
                pt,juce::Time::getCurrentTime(),1,false);
            ed->mouseMove(ev);
            if(click){ed->mouseDown(ev);ed->mouseUp(ev);}
            return ed->getMouseCursor()==juce::MouseCursor::PointingHandCursor;
        };
        CHECK(!probe(655,14)&&!probe(730,14)&&!probe(704,2)&&!probe(704,26));
        CHECK(probe(704,14,launch&&w==618));
        CHECK(!probe(300,14));
    }
    ed->setSize(736,346);
    using namespace nc;
    CHECK(formatValue(PosL,1.16415e-10f)=="0%");
    CHECK(formatValue(Material,-1.e-7f)=="0%");
    CHECK(raw(PosL,0)==0&&raw(Spread,0)==0&&raw(Width,100)==1);
    for(int i=0;i<Count;++i)for(int j=0;j<=100;++j){
        auto v=p->params[i]->convertFrom0to1(j*.01f);
        auto text=formatValue(i,v);
        CHECK(text.isNotEmpty()&&!text.contains("e-")&&!text.contains("e+"));
        if(!discrete(i))CHECK(std::abs(raw(i,display(i,v))-v)<1.e-4);
    }
    auto drag=[&](float x,float y,float dx,float dy){
        auto event=[&](float a,float b){
            return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),{a,b},
                juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,ed.get(),ed.get(),juce::Time::getCurrentTime(),
                {x,y},juce::Time::getCurrentTime(),1,true);
        };
        ed->mouseDown(event(x,y));ed->mouseDrag(event(x+dx,y+dy));ed->mouseUp(event(x+dx,y+dy));
    };
    auto enter=[&](float x,float y,const juce::String& text){
        juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(),{x,y},
            juce::ModifierKeys::rightButtonModifier,1,0,0,0,0,ed.get(),ed.get(),juce::Time::getCurrentTime(),
            {x,y},juce::Time::getCurrentTime(),1,false);
        ed->mouseDown(e);
        for(auto* child:ed->getChildren())if(auto* input=dynamic_cast<juce::TextEditor*>(child)){
            if(!input->isVisible())return false;
            input->setText(text,false);
            input->onReturnKey();
            return !input->isVisible();
        }
        return false;
    };
    CHECK(enter(202,280,"61,5%")&&std::abs(p->snapshot()[Ratio]-.615f)<1.e-6);
    CHECK(enter(202,280,"50%"));
    CHECK(enter(366,152,"-18 ct")&&p->snapshot()[Fine]==-18);
    CHECK(enter(366,152,"0 ct"));
    CHECK(enter(282,110,"0%")&&p->snapshot()[PosL]==0);
    CHECK(enter(282,110,"10%"));
    CHECK(enter(698,135,"120")&&p->snapshot()[Offset]==120);
    CHECK(enter(549,270,"3.75")&&p->snapshot()[Band]==3.75f);
    CHECK(enter(426,282,"75%")&&p->snapshot()[OffDecay]==.75f);
    CHECK(enter(357,282,"7")&&p->snapshot()[Bend]==7);
    CHECK(enter(439,134,"-20%")&&std::abs(p->snapshot()[Spread]+.2f)<1.e-6);
    CHECK(enter(439,134,"0%"));
    drag(202,270,0,-40);CHECK(p->snapshot()[Ratio]==.75f);
    drag(366,152,0,-40);CHECK(p->snapshot()[Fine]==25);
    drag(511,139,0,-40);CHECK(p->snapshot()[Amount]==.25f);
    drag(493,270,0,-20);CHECK(p->snapshot()[Freq]>1000);
    drag(604,270,0,-80);CHECK(p->snapshot()[Bleed]==.5f);
    drag(439,105,0,-40);CHECK(p->snapshot()[Spread]==.5f);
    drag(282,110,40,0);CHECK(std::abs(p->snapshot()[PosL]-.35f)<1.e-5);
    drag(121,179,40,0);CHECK(p->snapshot()[Decay]>.74f);
    drag(265,179,40,0);CHECK(p->snapshot()[Material]==.5f);
    drag(70,80,40,25);CHECK(std::abs(p->snapshot()[Decay]-91.f/215)<1.e-5);
    CHECK(std::abs(p->snapshot()[Material]-(51.f/44-1))<1.e-5);
    p->params[Model]->setValueNotifyingHost(.5f);
    CHECK(p->snapshot()[Ratio]==.75f);
    for(int m=0;m<7;++m){
        p->params[Model]->setValueNotifyingHost(float(m)/6);
        auto demo=open(p);
        CHECK(save(demo,("model"+std::to_string(m)+".png").c_str()));
        for(int w:{552,618,736,920,1656}){
            for(float dpi:{1.f,1.5f,2.f}){
                const float s=w/736.f*dpi;
                auto capture=[&](float v){
                    p->params[Decay]->setValueNotifyingHost(v);
                    p->params[m>=Pipe?Radius:Material]->setValueNotifyingHost(v);
                    auto view=open(p);
                    view->setSize(w,juce::roundToInt(w*346./736));
                    return view->createComponentSnapshot(view->getLocalBounds(),true,dpi);
                };
                auto a=capture(0.f),b=capture(1.f);
                juce::Rectangle<int> shape;
                int changed=0;
                for(int y=int(60*s);y<164*s;++y)for(int x=int(11*s);x<242*s;++x){
                    auto c=a.getPixelAt(x,y);
                    if(x<63*s||x>190*s){changed+=c!=b.getPixelAt(x,y);continue;}
                    CHECK(c==b.getPixelAt(x,y));
                    if(c.getGreen()>60)shape=shape.getUnion({x,y,1,1});
                }
                CHECK(changed>10&&!shape.isEmpty());
                CHECK(std::abs(shape.getCentreX()/s-126.5f)<2.1f);
                CHECK(std::abs(shape.getCentreY()/s-112.f)<2.1f);
            }
        }
    }
    for(int w:{552,736,1656,920}){
        ed->setSize(w,juce::roundToInt(w*346./736));
        CHECK(p->width.load()==w);
        ed->setVisible(false);ed->setSize(736,346);ed->setVisible(true);
        CHECK(ed->getWidth()==w);
    }
    ed.reset();
    p->params[nc::Model]->setValueNotifyingHost(5.f/6);
    p->params[nc::Mix]->setValueNotifyingHost(.83f);
    p->params[nc::Midi]->setValueNotifyingHost(1);
    p->params[nc::Lfo]->setValueNotifyingHost(1);
    p->params[nc::Sync]->setValueNotifyingHost(1);
    juce::MemoryBlock state;p->getStateInformation(state);
    auto copy=std::make_unique<CorpusProcessor>();
    copy->setStateInformation(state.getData(),int(state.getSize()));
    CHECK(copy->width.load()==920);
    CHECK(p->snapshot()==copy->snapshot());
    CHECK(copy->snapshot()[Ratio]==.75f&&copy->snapshot()[Fine]==25&&copy->snapshot()[Bleed]==.5f);
    ed=open(copy);
    CHECK(ed->getWidth()==920);
    CHECK(save(ed,"pipe.png"));
    ed.reset();
    for(int i=0;i<30;++i){auto e=open(copy);CHECK(e->getWidth()==920);}
    CHECK(std::abs(parseValue(nc::Freq,"1.7 kHz",0)-1700)<.01f);
    CHECK(std::abs(parseValue(nc::Tune,"261.626 Hz",0)-.5)<.00001);
    std::cout<<"Editor, state and size passed"<<std::endl;
}
