#include "Processor.h"
#include <BinaryData.h>

namespace {
using namespace juce;
using Box=Rectangle<float>;
constexpr float W=736,H=346;
const Colour accent(0xffc43b87), ink(0xff1c171b), labels(0xffe6dae2), panel(0xff372f36),
             pink(0xffefb8d7), light(0xfff47ab8);
const Box plot(9,58,235,108);
struct Theme final : LookAndFeel_V4 {
    Typeface::Ptr face=Typeface::createSystemTypefaceFor(BinaryData::Interface_ttf,BinaryData::Interface_ttfSize);
    Theme(){
        setColour(PopupMenu::backgroundColourId,ink);
        setColour(PopupMenu::textColourId,labels);
        setColour(PopupMenu::highlightedBackgroundColourId,accent);
        setColour(PopupMenu::highlightedTextColourId,Colours::white);
    }
    Font font(float h) const {return Font(FontOptions(face).withHeight(h));}
    Font getPopupMenuFont() override {return font(16);}
};
class Editor final : public AudioProcessorEditor, private Timer {
    CorpusProcessor& fx;
    Theme theme;
    TextEditor field;
    GlyphArrangement credit;
    Box creditBounds;
    bool creditHover=false,creditDown=false;
    void hoverCredit(bool over){
        if(over==creditHover)return;
        creditHover=over;
        setMouseCursor(over?MouseCursor::PointingHandCursor:MouseCursor::NormalCursor);
        repaint(creditBounds.transformedBy(AffineTransform::scale(scale())).getSmallestIntegerContainer().expanded(2));
    }
    nc::Params p;
    std::array<Box,nc::Count> box{};
    std::array<bool,nc::Count> active{};
    int applied=0,edit=-1,drag=-1,hover=-1;
    float lastAxis=0,unrounded=0,meter=0,hz=0,limit=0;
    bool restoring=false, moved=false;
    static constexpr int xy=nc::Count;
    float scale() const {return getWidth()/W;}
    void restore(){
        ScopedValueSetter<bool> guard(restoring,true);
        applied=fx.width.load();
        setSize(applied,roundToInt(applied*H/W));
    }
    int vertical() const {return int(p[nc::Model])>=nc::Pipe?nc::Radius:nc::Material;}
    void layout(){
        using namespace nc;
        box.fill({});
        active.fill(true);
        const int model=int(p[Model]);
        bool air=model>=Pipe, midi=p[Midi]>.5f, sync=p[Sync]>.5f, spin=!sync&&p[StereoMode]>.5f;
        box[Model]={14,33,178,22};box[Quality]={197,33,115,22};active[Quality]=!air;
        box[Decay]={10,166,153,24};box[vertical()]={164,166,153,24};
        auto knob=[&](int i,float x,float y,float w=74){box[i]={x-w/2,y,w,77};};
        for(int i:{Width,PosL,PosR})box[i]={245,58+36.f*(i==Width?0:i==PosL?1:2),73,36};
        knob(Bright,46,233);knob(Inharm,124,233);knob(Ratio,202,233);knob(Hit,280,233);
        for(int i:{Hit,Bright,Inharm,PosL,PosR})active[i]=!air;
        active[Ratio]=model==Membrane||model==Plate;
        if(model==Pipe)box[Opening]=box[Quality];
        if(model==Pipe)box[Quality]={};
        knob(midi?Transpose:Tune,366,30,85);
        knob(Fine,366,112,85);active[Fine]=midi;
        box[Spread]={410,30,58,159};
        box[Lfo]={483,33,49,22};box[Shape]={537,33,108,22};box[Sync]={651,33,76,22};
        knob(Amount,511,100,62);knob(Rate,573,100,62);
        if(sync){box[Rate]={};box[Division]={545,128,56,24};}
        box[StereoMode]={606,98,60,20};
        knob(spin?Spin:Phase,636,100,62);knob(Offset,698,100,60);
        for(int i=Shape;i<=Amount;++i)active[i]=p[Lfo]>.5f;
        active[Offset]=active[Offset]&&sync;
        for(int i:{Phase,Spin,StereoMode})active[i]=active[i]&&p[Shape]<5;
        active[StereoMode]=active[StereoMode]&&!sync;
        box[Midi]={326,201,77,22};box[Priority]={401,201,57,22};active[Priority]=midi;
        box[Gate]={326,225,129,20};
        knob(Bend,357,246,65);knob(OffDecay,426,246,68);
        active[Bend]=midi;active[OffDecay]=p[Gate]>.5f;
        box[Filter]={470,201,94,22};
        knob(Freq,493,235,58);knob(Band,549,235,54);
        active[Freq]=active[Band]=p[Filter]>.5f;
        knob(Bleed,604,235,51);knob(Gain,655,235,51);knob(Mix,706,235,51);
        active[Bleed]=!air;
    }
    void label(Graphics& g,Box b,const juce::String& s,float h,Colour c,Justification align=Justification::centred){
        g.setColour(c);g.setFont(theme.font(h));g.drawText(s,b,align,false);
    }
    bool compact(int i) const {
        return i==nc::Decay||i==vertical()||i==nc::Opening||i==nc::Width||i==nc::PosL||i==nc::PosR;
    }
    void drawControl(Graphics& g,int i){
        using namespace nc;
        auto b=box[i];if(b.isEmpty())return;
        auto c=active[i]?labels:Colour(0xff898087);
        auto hi=active[i]?(hover==i?Colours::white:light):c;
        float x=b.getCentreX(),y=b.getY()+39;
        auto value=formatValue(i,p[i]);
        if(spec[i].kind==Switch){
            auto led=b.withWidth(10).withHeight(10).withCentre({b.getX()+7,b.getCentreY()});
            g.setColour(p[i]>.5f?accent:ink);g.fillRoundedRectangle(led,2);
            label(g,b.withTrimmedLeft(17),spec[i].name,i==Midi?14:15,hover==i?light:c,Justification::centredLeft);
        } else if(spec[i].kind==Choice){
            g.setColour(i==Model||i==Quality?panel:ink);g.fillRoundedRectangle(b,3);
            label(g,b.reduced(7,0).withTrimmedRight(8),value,14.8f,i==Model?hi:c,Justification::centredLeft);
            float a=b.getRight()-10,h=b.getCentreY();
            g.setColour(hi);g.drawLine(a-3,h-1,a,h+2,1.3f);g.drawLine(a,h+2,a+3,h-1,1.3f);
            if(i==Division)label(g,{x-31,100,62,17},"Rate",14,c);
        } else if(i==Spread){
            label(g,b.withHeight(17),"Spread",14.5f,c);
            auto track=Box(x-5,53,10,109);
            g.setColour(ink);g.fillRoundedRectangle(track,4);
            auto t=track.getBottom()-track.getHeight()*fx.params[i]->getValue();
            g.setColour(accent);g.fillRoundedRectangle(x-4,std::min(t,track.getCentreY()),8,std::abs(t-track.getCentreY()),2);
            g.setColour(hi);g.fillRoundedRectangle(x-9,t-1.5f,18,3,1.5f);
            label(g,b.withHeight(20).withY(167),value,14,hi);
        } else if(i==Width||i==PosL||i==PosR){
            label(g,b.withHeight(18),spec[i].name,13.8f,c);
            label(g,b.withTrimmedTop(16),value,14,hi);
        } else if(compact(i)){
            auto left=b.withWidth(b.getWidth()*.54f);
            label(g,left,spec[i].name,14,c);
            label(g,b.withTrimmedLeft(left.getWidth()),value,14,hi);
        } else {
            const float a=2.38f,r=18,theta=a*(2*fx.params[i]->getValue()-1);
            auto arc=[&](float end,Colour col){
                Path path;path.addCentredArc(x,y,r,r,0,-a,end,true);
                g.setColour(col);g.strokePath(path,PathStrokeType(2.6f,PathStrokeType::curved,PathStrokeType::rounded));
            };
            arc(a,ink);arc(theta,active[i]?(hover==i?light:accent):Colour(0xff746b72));
            g.setColour(ink);g.drawLine(x+std::sin(theta)*4,y-std::cos(theta)*4,
                        x+std::sin(theta)*(r+3),y-std::cos(theta)*(r+3),2.6f);
            if(i!=Phase&&i!=Spin) label(g,b.withHeight(17),i==Band?"Bdwidth":spec[i].name,14.5f,c);
            label(g,{b.getX(),y+17,b.getWidth(),20},value,i==Freq?12.5f:13.8f,hover==i?hi:c);
        }
    }
    void drawPlot(Graphics& g){
        using namespace nc;
        g.setColour(ink);g.fillRoundedRectangle(9,30,309,160,4);
        g.setColour(panel);g.fillRect(244,59,1,105);g.fillRect(10,166,307,1);
        float px=plot.getX()+10+fx.params[Decay]->getValue()*(plot.getWidth()-20);
        float py=plot.getBottom()-10-fx.params[vertical()]->getValue()*(plot.getHeight()-20);
        {
            Graphics::ScopedSaveState guard(g);
            g.reduceClipRegion(plot.toNearestInt());
            // Optical bounds of the line drawings, independent of the XY cursor.
            const int model=int(p[Model]);
            Point<float> centre=plot.getCentre();
            if(model==Beam)centre+=Point<float>(.5f,-2.f);
            if(model==Marimba)centre+=Point<float>(.5f,-2.5f);
            if(model==nc::String)centre+=Point<float>(-1.5f,-2.7f);
            if(model==Membrane)centre.y-=3;
            if(model==Plate)centre.y-=(.55f*(13+27*(1-p[Ratio]))-13)*.5f;
            g.addTransform(AffineTransform::translation(centre.x,centre.y));
            g.setColour(labels.withAlpha(.56f));
            auto line=[&](float a,float b,float c,float d){g.drawLine(a,b,c,d,1.45f);};
            auto body=[&](float x,float y,float w,float h,float depth){
                line(x,y,x+w,y-h);line(x+8,y+5,x+w+8,y-h+5);
                line(x,y,x+8,y+5);line(x+w,y-h,x+w+8,y-h+5);
                line(x,y,x,y+depth);line(x,y+depth,x+8,y+depth+5);
                line(x+8,y+5,x+8,y+depth+5);line(x+w+8,y-h+5,x+w+8,y-h+depth+5);
            };
            if(model==Beam){
                body(-40,11,71,35,12);line(-32,28,39,-7);
            }else if(model==Marimba){
                body(-40,11,71,35,13);
                Path path;path.startNewSubPath(-32,29);path.lineTo(-18,22);
                path.cubicTo(-12,6,17,-8,25,1);path.lineTo(39,-6);
                g.strokePath(path,PathStrokeType(1.5f));
            }else if(model==nc::String){
                for(float x:{-37.f,29.f})body(x,-.48f*x-9,3,1.45f,18);
                for(int k=0;k<3;++k)line(-36+4.f*k,9+2.f*k,30+4.f*k,-23+2.f*k);
            }else if(model==Membrane){
                float h=13+10*(1-p[Ratio]);
                g.drawEllipse(-39,-h,78,2*h,1.6f);g.drawEllipse(-35,-h+3,70,2*h-6,1.2f);
                Path edge;edge.startNewSubPath(-39,0);edge.lineTo(-39,6);
                edge.cubicTo(-39,6+h*1.33f,39,6+h*1.33f,39,6);edge.lineTo(39,0);
                g.strokePath(edge,PathStrokeType(1.5f));
            }else if(model==Plate){
                float k=13+27*(1-p[Ratio]),a=43-k*.5f;
                line(-43,6,-43+k,6+k*.55f);line(-43,6,a-k*.5f,-23);
                line(-43+k,6+k*.55f,43,-23+k*.55f);line(a-k*.5f,-23,43,-23+k*.55f);
                line(-43,6,-43,10);line(-43,10,-43+k,10+k*.55f);
                line(-43+k,10+k*.55f,43,-19+k*.55f);line(43,-19+k*.55f,43,-23+k*.55f);
            }else{
                g.addTransform(AffineTransform::rotation(-.45f));
                constexpr float r=11.5f;
                for(float y:{-r,r})line(-35,y,35,y);
                g.drawEllipse(-41,-r,12,2*r,1.5f);g.drawEllipse(-38,-r+3,6,2*r-6,1.2f);
                g.drawEllipse(29,-r,12,2*r,1.5f);
                if(model==Pipe){
                    float open=p[Opening];
                    g.drawEllipse(35-4*open,-(r-2)*open,8*open,2*(r-2)*open,1.3f);
                }else{line(31,-r*.7f,39,r*.7f);line(31,r*.7f,39,-r*.7f);}
            }
        }
        g.setColour(ink);g.fillEllipse(px-8,py-8,16,16);
        g.setColour(hover==xy?light:accent);g.drawEllipse(px-8,py-8,16,16,2.5f);
        if(hz>0){
            int note=roundToInt(69+12*std::log2(hz/440));
            label(g,{324,6,144,18},MidiMessage::getMidiNoteName(jlimit(0,127,note),true,true,3)+"   "+juce::String(hz,1)+" Hz",13,pink);
        }
    }
    int hit(Point<float> pt) const {
        if(plot.contains(pt))return xy;
        for(int i=0;i<nc::Count;++i)if(box[i].contains(pt))return i;
        return -1;
    }
    void set(int i,float v,bool snap=false){
        auto& param=*fx.params[i];
        v=jlimit(0.f,1.f,v);
        if(snap&&!nc::discrete(i)){
            auto val=nc::display(i,param.convertFrom0to1(v));
            double step=nc::spec[i].kind==nc::Percent?1:(i==nc::Gain?.1:(i==nc::Band?.05:(val<1?.001:(val<10?.01:(val<100?.1:1)))));
            v=param.convertTo0to1(nc::raw(i,std::round(val/step)*step));
        }
        param.setValueNotifyingHost(v);
        p=fx.snapshot();layout();repaint();
    }
    void once(int i,float value){
        fx.params[i]->beginChangeGesture();set(i,value);fx.params[i]->endChangeGesture();
    }
    void finish(){
        if(drag==xy){fx.params[nc::Decay]->endChangeGesture();fx.params[dragY]->endChangeGesture();}
        else if(drag>=0)fx.params[drag]->endChangeGesture();
        drag=-1;
    }
    int dragY=nc::Material;
    void closeField(bool apply){
        if(edit<0)return;
        int i=std::exchange(edit,-1);
        auto s=field.getText();field.setVisible(false);
        if(apply&&s!=formatValue(i,p[i]))once(i,fx.params[i]->convertTo0to1(parseValue(i,s,p[i])));
    }
    void openField(int i){
        edit=i;
        auto b=box[i];
        if(compact(i)){
            if(b.getHeight()>30)b=b.withTrimmedTop(15);
            else b=b.withTrimmedLeft(b.getWidth()*.5f);
        }else b=b.withTrimmedTop(b.getHeight()-22);
        field.setBounds(b.transformedBy(AffineTransform::scale(scale())).toNearestInt());
        field.setFont(theme.font(14*scale()));
        field.setText(formatValue(i,p[i]),false);field.setVisible(true);field.grabKeyboardFocus();field.selectAll();
    }
    void timerCallback() override {
        if(isVisible()&&applied!=fx.width.load()) restore();
        auto next=fx.snapshot();
        if(p!=next){p=next;layout();if(edit>=0&&box[edit].isEmpty())closeField(false);repaint();}
        auto nextHz=fx.pitch.load();
        if(nextHz!=hz){hz=nextHz;repaint(Box(324,5,144,20).transformedBy(AffineTransform::scale(scale())).getSmallestIntegerContainer());}
        auto l=fx.reduction.load(),m=fx.energy.load();
        if(l!=limit||m!=meter){limit=l;meter=m;repaint(Box(566,200,162,36).transformedBy(AffineTransform::scale(scale())).getSmallestIntegerContainer());}
    }
public:
    explicit Editor(CorpusProcessor& f):AudioProcessorEditor(f),fx(f),p(f.snapshot()){
        setOpaque(true);setLookAndFeel(&theme);
        field.setJustification(Justification::centred);
        field.setColour(TextEditor::backgroundColourId,ink);field.setColour(TextEditor::textColourId,labels);
        field.setColour(TextEditor::highlightColourId,accent);field.setColour(TextEditor::focusedOutlineColourId,accent);
        field.onReturnKey=[this]{closeField(true);};field.onEscapeKey=[this]{closeField(false);};
        field.onFocusLost=[this]{closeField(true);};addChildComponent(field);
        credit.addLineOfText(theme.font(15),"by ny1u",0,0);
        credit.justifyGlyphs(0,credit.getNumGlyphs(),620,0,106,28,Justification::centredRight);
        Path outline;
        credit.createPath(outline);
        creditBounds=outline.getBounds();
        layout();setResizable(true,true);setResizeLimits(fx.minWidth,roundToInt(fx.minWidth*H/W),fx.maxWidth,roundToInt(fx.maxWidth*H/W));
        if(auto* c=getConstrainer())c->setFixedAspectRatio(W/H);
        restore();startTimerHz(25);
    }
    ~Editor() override {stopTimer();finish();field.onFocusLost=nullptr;setLookAndFeel(nullptr);}
    void resized() override {
        closeField(false);
        int w=getWidth();
        if(restoring||!applied||w==applied||!isVisible()||w<fx.minWidth||w>fx.maxWidth||std::abs(getHeight()-w*H/W)>1.5f)return;
        if(auto* peer=getPeer();peer&&peer->isMinimised())return;
        int old=applied;
        if(fx.width.compare_exchange_strong(old,w)){
            applied=w;
            fx.updateHostDisplay(AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
        }
    }
    void visibilityChanged() override {if(isVisible()&&applied&&!restoring&&getWidth()!=fx.width.load())restore();}
    void paint(Graphics& g) override {
        g.fillAll(panel);g.addTransform(AffineTransform::scale(scale()));
        g.setColour(Colours::white);g.setFont(theme.font(18).boldened());g.drawText("nCorpus",10,0,180,28,Justification::centredLeft);
        g.setColour(creditHover?pink.brighter(.45f):pink);credit.draw(g);
        drawPlot(g);
        g.setColour(ink.withAlpha(.65f));g.fillRect(10,196,716,1);
        g.fillRect(474,32,1,153);
        for(int x:{320,462,577})g.fillRect(x,204,1,122);
        label(g,{585,204,58,18},"Output",15,labels,Justification::centredLeft);
        g.setColour(ink);g.fillRoundedRectangle(636,211,74,4,2);
        g.setColour(accent);g.fillRoundedRectangle(636,211,74*jlimit(0.f,1.f,meter),4,2);
        g.setColour(limit>.001f?light:ink);g.fillEllipse(715,210,6,6);
        for(int i=0;i<nc::Count;++i)drawControl(g,i);
    }
    void mouseDown(const MouseEvent& e) override {
        closeField(true);finish();
        auto pt=e.position/scale();
        creditDown=e.mods.isLeftButtonDown()&&!e.mods.isPopupMenu()&&creditBounds.contains(pt);
        if(creditDown)return;
        int i=hit(pt);if(i<0)return;
        if(i==xy){
            drag=xy;dragY=vertical();
            fx.params[nc::Decay]->beginChangeGesture();fx.params[dragY]->beginChangeGesture();mouseDrag(e);return;
        }
        auto& d=nc::spec[i];
        if(d.kind==nc::Switch){once(i,1-p[i]);return;}
        if(d.kind==nc::Choice){
            if(i==nc::StereoMode&&p[nc::Sync]>.5f)return;
            PopupMenu menu;menu.setLookAndFeel(&theme);
            auto values=StringArray::fromTokens(d.choices,"|","");
            for(int k=0;k<values.size();++k)menu.addItem(k+1,values[k],true,k==int(p[i]));
            menu.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(box[i].transformedBy(AffineTransform::scale(scale())).toNearestInt())).withInitiallySelectedItem(int(p[i])+1),
                [self=Component::SafePointer<Editor>(this),i](int k){if(self&&k>0)self->once(i,self->fx.params[i]->convertTo0to1(float(k-1)));});
            return;
        }
        if(e.mods.isPopupMenu()){openField(i);return;}
        drag=i;moved=false;lastAxis=compact(i)?e.position.x:-e.position.y;unrounded=fx.params[i]->getValue();fx.params[i]->beginChangeGesture();
    }
    void mouseDoubleClick(const MouseEvent& e) override {
        auto i=hit(e.position/scale());closeField(false);finish();
        auto reset=[&](int j){once(j,fx.params[j]->getDefaultValue());};
        if(i==xy){reset(nc::Decay);reset(vertical());}else if(i>=0&&!nc::discrete(i))reset(i);else if(i>=0&&nc::spec[i].kind!=nc::Choice&&nc::spec[i].kind!=nc::Switch)reset(i);
    }
    void mouseUp(const MouseEvent& e) override {
        if(std::exchange(creditDown,false)){
            if(e.mouseWasClicked()&&creditBounds.contains(e.position/scale()))
                URL("https://t.me/ny1u2007").launchInDefaultBrowser();
            return;
        }
        int i=drag;
        finish();
        if(i>=0&&i<nc::Count&&!moved&&e.getNumberOfClicks()==1&&
           (compact(i)||e.position.y/scale()>=box[i].getBottom()-21))openField(i);
    }
    void mouseEnter(const MouseEvent& e) override {mouseMove(e);}
    void mouseMove(const MouseEvent& e) override {
        auto pt=e.position/scale();
        hoverCredit(creditBounds.contains(pt));
        int i=hit(pt);if(hover!=i){hover=i;repaint();}}
    void mouseExit(const MouseEvent&) override {hoverCredit(false);hover=-1;repaint();}
    void mouseDrag(const MouseEvent& e) override {
        if(drag==xy){
            auto pt=e.position/scale();
            set(nc::Decay,(pt.x-plot.getX()-10)/(plot.getWidth()-20));
            set(dragY,(plot.getBottom()-10-pt.y)/(plot.getHeight()-20));return;
        }
        if(drag<0)return;
        bool fine=e.mods.isShiftDown();
        const float axis=compact(drag)?e.position.x:-e.position.y;
        if(!moved&&std::abs(axis-lastAxis)<2*scale())return;
        moved=true;
        unrounded=jlimit(0.f,1.f,unrounded+(axis-lastAxis)/(scale()*(fine?1800.f:160.f)));
        lastAxis=axis;set(drag,unrounded,!fine);
    }
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& w) override {
        int i=hit(e.position/scale());if(i<0||i==xy||!w.deltaY)return;
        auto& d=nc::spec[i];
        float step=nc::discrete(i)?1/(d.hi-d.lo):e.mods.isShiftDown()?.001f:.01f;
        once(i,jlimit(0.f,1.f,fx.params[i]->getValue()+std::copysign(step,w.deltaY)));
    }
};
}
juce::AudioProcessorEditor* CorpusProcessor::createEditor(){return new Editor(*this);}
