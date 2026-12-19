#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace alpin {
struct RaceSound {
    static constexpr int rate=48000;
    uint32_t seed=13171;
    float pressure=1,tuck=0,load=1,crouch=0;
    float low=0,side=0,sideLow=0,airLow=0,flake=0,grain=0,flex=0,flexVelocity=0;
    float speed=0,edge=0,slide=0,ice=0,ground=0,pan=0,crowd=0,ambience=0;
    float thud=0,spray=0,pass=0,click=0,cheer=0,tone=0,hz=0,phase=0;
    float rumble=0,wind=0,gust=0,snow=0,grit=0,ring=0,body=0,people=0;
    float s=0,e=0,b=0,g=0,p=0,c=0,a=0;
    float bell=0,clap=0,bellPhase=0;
    int bellWait=0,clapWait=0;
    float noise(){seed=1664525u*seed+1013904223u;return float(seed>>8)/8388608.f-1.f;}
    void beep(float frequency){phase=0;hz=frequency;tone=.17f;}
    // Two interleaved stereo loops, each 6.4 seconds at 48 kHz.
    static constexpr int loopFrames=307200;
    double glidePos=0,carvePos=0;
    static void layer(const int16_t* data,double& pos,float step,float gain,float& left,float& right){
        const int base=int(pos);
        const int next=base+1==loopFrames?0:base+1;
        const float frac=float(pos-base);
        auto sample=[&](int ch){
            const float v=data[2*base+ch];
            return (v+frac*(data[2*next+ch]-v))*(gain/32768.f);
        };
        left+=sample(0);right+=sample(1);
        pos+=step;
        if(pos>=loopFrames)pos-=loopFrames;
    }
    void render(int16_t* out,int frames,const int16_t* recording=nullptr){
        for(int i=0;i<frames;++i){
            s+=.001f*(speed-s);e+=.001f*(edge-e);b+=.001f*(slide-b);
            g+=.003f*(ground-g);p+=.001f*(pan-p);c+=.0002f*(crowd-c);a+=.001f*(ambience-a);
            const float n=noise(),m=noise(),r=noise();
            load+=.0015f*(pressure-load);crouch+=.0004f*(tuck-crouch);
            // Band-limit the low turbulence and decorrelate the two ears.
            low+=.005f*(n-low);
            rumble+=.028f*(n-rumble);
            wind+=(.06f+.075f*s)*(n-wind);
            airLow+=.17f*(wind-airLow);
            side+=.085f*(r-side);sideLow+=.012f*(r-sideLow);
            gust+=.00023f*(m-gust);
            const float flow=(.033f*a+.49f*s*s*(1-.18f*crouch))*(1+gust*16);
            const float air=flow*((rumble-low)*2.1f+airLow*.69f);
            // Snow grains drive a damped ski resonance. Hard snow raises its pitch.
            snow+=(.18f+.27f*s)*(m-snow);
            grit+=(.19f+.18f*ice)*(snow-grit);
            ring+=.065f*(grit-ring);
            body+=.024f*(r-body);people+=.19f*(r-people);
            grain+=.004f*(m-grain);
            flake+=.047f*(std::abs(grain)*26.f-flake);
            const float stiffness=.00038f+.00062f*ice+.00049f*s;
            flexVelocity+=(r*.007f-flex)*stiffness-(.011f+.009f*b)*flexVelocity;
            flex+=flexVelocity;
            const float contact=g*s*load;
            const float scrape=(grit-ring)*(.36f+.52f*e+.85f*b)
                +(snow-grit)*(.047f+.075f*ice+.14f*b);
            const float ski=contact*(scrape*(.68f+.53f*flake)+flex*(18+74*e+68*b));
            const float hit=(body*2.7f+flex*55)*thud+spray*(grit+.18f*snow)
                +pass*(airLow*1.6f+grit*.24f)+click*people;
            // Irregular hand claps and inharmonic cowbell partials near the finish.
            float fans=0;
            if(c+cheer>.001f){
                if(--clapWait<=0){clap=.05f+.095f*std::abs(noise());clapWait=300+int(seed%1450);}
                if(--bellWait<=0){bell=.044f;bellPhase=0;bellWait=6700+int(seed%9200);}
                fans=(c+cheer)*((people-body)*.29f+body*.45f+clap*(r-people)
                    +bell*(std::sin(bellPhase)+.58f*std::sin(1.476f*bellPhase)));
                bellPhase+=.104f;bell*=.99966f;clap*=.994f;
            }
            const float signal=tone>.0001f?tone*std::sin(phase):0;
            phase+=6.2831853f*hz/rate;if(phase>6.2831853f)phase-=6.2831853f;
            const float center=air+hit+fans+signal;
            const float wide=(side-sideLow)*(.61f*flow+.075f*contact+.06f*(c+cheer));
            auto pcm=[](float v){return int16_t(30000.f*v/(1.f+std::abs(v)));};
            float left=ski,right=ski;
            if(recording){
                left=right=ski*.26f;
                const float weight=g*std::sqrt(s)*load;
                layer(recording,glidePos,.64f+.53f*s,weight*(.58f-.18f*e),left,right);
                layer(recording+2*loopFrames,carvePos,.69f+.39f*s+.08f*ice+.05f*b,
                    weight*(.12f+.94f*e+.98f*b+.12f*ice)+spray*.95f,left,right);
            }
            *out++=pcm(center+left*(1-.27f*p)+wide);
            *out++=pcm(center+right*(1+.27f*p)-wide);
            thud*=.99979f;spray*=.99987f;pass*=.99945f;click*=.997f;
            cheer*=.999984f;tone*=.99958f;
        }
    }
};
}
