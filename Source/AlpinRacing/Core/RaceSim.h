#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <bit>
#include "PisteData.h"
#include "SkiPhysics.h"

// Sonnenjoch. Distances are metres, Z is up and +X is down the valley.
// Only the renderer translates metres to Unreal centimetres.
namespace alpin {
constexpr int Hz = sc::Rate, MaxSteps = 660 * Hz, MaxTape = MaxSteps*17+14;
constexpr double Dt = 1.0/Hz, Edge = 17.0, Penalty = 2.0;
// One course per standalone game. The Cup server only ever uses Sonnenjoch.
inline const Layout* Practice = nullptr;
inline double Finish = 1440.0;
inline int GateCount = 20;
inline void selectLayout(const Layout* layout){
    Practice=layout;
    Finish=layout?layout->xmax:1440.;
    GateCount=layout?layout->gates:20;
}
constexpr const char* Course = "sonnenjoch-sc4";
constexpr double Pi = 3.141592653589793;
inline double clamp(double x,double lo,double hi){return std::clamp(x,lo,hi);}
inline double sq(double x){return x*x;}
template<bool Slope=false> inline double profileAt(double x,double Knot::*field){
    const auto& p=*Practice;
    const double sample=x*(p.count-1)/p.xmax;
    const int i=std::clamp(int(sample),0,p.count-2);
    auto at=[&](int n){return p.line[n].*field;};
    const double b=at(i),c=at(i+1),t=sample-i;
    if(t<0||t>1)return Slope?(c-b)*(p.count-1)/p.xmax:b+t*(c-b);
    const double a=i?at(i-1):2*b-c,d=i+2<p.count?at(i+2):2*c-b;
    if constexpr(Slope)return .5*(c-a+2*t*(2*a-5*b+4*c-d)+3*t*t*(3*(b-c)+d-a))*(p.count-1)/p.xmax;
    return b+.5*t*((c-a)+t*((2*a-5*b+4*c-d)+t*(3*(b-c)+d-a)));
}
inline double center(double x) {
    if(Practice)return profileAt(x,&Knot::y);
    return 13*std::sin(x*.018) - 6*std::sin(x*.039) + 10*std::sin(x*.009);
}
inline double ridge(double x,double m,double w){return std::exp(-sq((x-m)/w));}
inline double height(double x,double y){
    const double d=y-center(x), bank=.041*std::sin(x*.019);
    const double berm=std::max(0.,std::abs(d)-13.0);
    if(Practice)return profileAt(x,&Knot::z)+d*bank+.025*berm*berm/(1+.075*berm);
    return -.263*x + 4.8*std::sin(.011*x) + 1.45*std::sin(.031*x)
        + 2.05*ridge(x,346,10) + 2.6*ridge(x,808,12) + 2.25*ridge(x,1222,10)
        + .39*std::sin(.235*x)*ridge(x,575,94) + .36*std::sin(.265*x)*ridge(x,1040,80)
        + d*bank + .025*berm*berm/(1+.075*berm);
}
struct Gate { double x,y,half; };
inline Gate gate(int i) {
    if(Practice){
        const auto& g=Practice->flags[i];
        return {g.x,center(g.x)+g.offset,g.half};
    }
    const double x=62.+i*70.;
    return {x,center(x)+((i%2)?3.4:-3.4),6.25};
}
enum Key : unsigned { Left=1, Right=2, Tuck=4, Brake=8, Press=16 };
inline bool valid(unsigned k){return k<32 && (k&3u)!=3u && (k&12u)!=12u;}
inline sc::Control keyboard(unsigned k){
    return {float(int(bool(k&Tuck))-int(bool(k&Brake))),float(int(bool(k&Right))-int(bool(k&Left))),0,bool(k&Press)};
}

// The project's courses use a continuous height field instead of a Unity mesh.
// Derive the normal at each probe from that same surface, in SC axis order.
inline sc::Ground snow(sc::Vec point){
    const double x=point.z,y=point.x,d=y-center(x),bank=.041*std::sin(x*.019);
    const double berm=std::max(0.,std::abs(d)-13.0);
    const double dy=bank+std::copysign(.025*berm*(2.+.075*berm)/sq(1.+.075*berm),d);
    double along,across;
    if(Practice){
        across=profileAt<true>(x,&Knot::y);
        along=profileAt<true>(x,&Knot::z);
    }else{
        across=.234*std::cos(.018*x)-.234*std::cos(.039*x)+.9*std::cos(.009*x);
        auto derivative=[&](double m,double w){return -2*(x-m)/sq(w)*ridge(x,m,w);};
        auto waves=[&](double k,double m,double w){
            return k*std::cos(k*x)*ridge(x,m,w)+std::sin(k*x)*derivative(m,w);
        };
        along=-.263+.0528*std::cos(.011*x)+.04495*std::cos(.031*x)
            +2.05*derivative(346,10)+2.6*derivative(808,12)+2.25*derivative(1222,10)
            +.39*waves(.235,575,94)+.36*waves(.265,1040,80);
    }
    const double dx=along-across*dy+d*.041*.019*std::cos(.019*x);
    sc::Vec normal{float(-dy),1,float(-dx)};
    normal.normalize();
    return {float(height(x,y)),normal};
}
struct Setup {
    int ski=0,weather=0; // 0 sun, 1 ice, 2 snow, 3 extreme ice
    sc::Ski custom{};
    sc::Ski values()const{return ski==5?custom:sc::Presets[ski];}
    bool valid()const{return ski>=0&&ski<=5&&weather>=0&&weather<=3&&(ski!=5||custom.valid());}
    bool daily()const{return ski==0&&weather==0;}
};
struct State : Setup {
    sc::Skier body{};
    sc::Tuning tuning{};
    double x=0,y=0,z=height(0,0),speed=5.,vz=0,yaw=0,steer=0,tuck=0,brake=0;
    double air=0,impact=0,time=0,penalty=0,top=0,flyTime=0,progress=0;
    int tick=0,next=0,misses=0,jumps=0,contacts=0,lastGateTick=-1000;
    double lastGateOffset=0;
    float missedThrottle=0;
    bool lastMiss=false,grounded=true,done=false,dnf=false;
    State(Setup setup={}):Setup(setup){
        if(!setup.valid()){dnf=true;return;}
        const bool extreme=weather==3;
        const sc::TuningTable table(values(),extreme);
        // No SC16 ground alpha map is registered on the OSM courses.
        tuning=table.sample(extreme?sc::Weather::Ice:sc::Weather(weather));
        body.start(float(z));
        body.normal=snow(body.position).normal;
    }
    double measuredSpeed()const{return body.forwardSpeed();}
    double total()const{return time+penalty;}
    double clearance()const{return z-height(x,y);}
};
inline void step(State& s,sc::Control input){
    if(s.done||s.dnf)return;
    if(s.tick>=MaxSteps){s.dnf=true;return;}
    const double oldX=s.x,oldY=s.y,oldZ=s.z;
    // d.dE increments the tick after collecting input, before updating d.db.
    const float clock=float(s.tick+1)*sc::Step;
    if(clock<=3.f){
        input.digital=input.analog=0;
        input.throttle=clock<=1.f?0.f:1.f;
    }
    if(s.missedThrottle>0.f)s.missedThrottle-=sc::Step;
    if(s.missedThrottle>0.f)input.throttle=-.5f;
    const bool wasFlying=s.body.flying;
    const float priorY=s.body.velocity().y;
    if(!s.body.tick(input,s.tuning,snow)){s.dnf=true;return;}
    const auto& b=s.body;
    const auto v=b.velocity(),f=b.rotation.axes.front;
    s.x=b.position.z;s.y=b.position.x;s.vz=v.y;
    s.speed=std::hypot(v.x,v.z);
    s.yaw=std::atan2(double(f.x),double(f.z));
    s.grounded=!b.flying;
    s.tuck=clamp(1.-2.*b.posture,0,1);s.brake=clamp(2.*b.posture-1.,0,1);
    s.steer=clamp(-b.lean,-1,1);
    // Animation-only display offsets. Never feed pose or timing back into the body.
    const double floorZ=height(s.x,s.y);
    s.z=s.grounded?floorZ:std::max(floorZ,double(b.position.y)-.1);
    s.impact=std::max(0.,s.impact-Dt*2.);
    if(b.flying){
        if(!wasFlying)++s.jumps;
        s.air+=Dt;s.flyTime+=Dt;
    }else{
        if(wasFlying)s.impact=clamp((v.y-priorY)/10.,0.,1.);
        s.air=0;
    }
    ++s.tick;s.time=s.tick*Dt;s.top=std::max(s.top,s.measuredSpeed());
    s.progress=std::max(s.progress,s.x);
    if(!std::isfinite(s.x+s.y+s.z+s.speed+s.yaw)||std::abs(s.y-center(s.x))>Edge||
       v.dot({f.x,0,f.z})< -10.f){
        ++s.contacts;s.dnf=true;return;
    }
    if(s.next<GateCount){
        const Gate g=gate(s.next);
        if(s.x>=g.x && oldX<g.x){
            const double gateY=oldY+(s.y-oldY)*(g.x-oldX)/(s.x-oldX);
            s.lastGateOffset=gateY-g.y;
            s.lastGateTick=s.tick;
            s.lastMiss=std::abs(s.lastGateOffset)>g.half;
            if(s.lastMiss){++s.misses;s.penalty+=Penalty;s.missedThrottle=1.5f;}
            ++s.next;
        }
    }
    if(s.x>=Finish){
        s.done=true;
        const double fraction=(Finish-oldX)/(s.x-oldX);
        s.time-=(1.-fraction)*Dt;
        s.x=Finish;s.y=oldY+(s.y-oldY)*fraction;
        s.progress=Finish;
        s.z=s.grounded?height(s.x,s.y):std::max(height(s.x,s.y),oldZ+(s.z-oldZ)*fraction);
    }else if(s.tick==MaxSteps)s.dnf=true;
}
inline void step(State& s,unsigned key){
    if(!valid(key)){s.dnf=true;return;}
    step(s,keyboard(key));
}
// Versioned replays isolate old 120 Hz results. Digital controls take one
// byte per tick. Preserve both IEEE 754 axes exactly for analog gamepads.
inline std::string header(Setup setup){
    std::string tape="SC4";
    tape+=char('0'+setup.ski);tape+=char('0'+setup.weather);
    if(setup.ski==5)for(int n:{setup.custom.turn,setup.custom.edge,setup.custom.glide})
        tape+=std::to_string(1000+n).substr(1);
    return tape;
}
inline void record(std::string& tape,sc::Control c){
    if(c.analog==0.f&&(c.throttle==0.f||c.throttle==1.f||c.throttle==-1.f)){
        tape+=char('A'+(c.digital<0?1:c.digital>0?2:0)+(c.throttle>0?4:c.throttle<0?8:0)+(c.press?16:0));
        return;
    }
    tape+=c.press?'y':'x';
    for(float axis:{c.analog,c.throttle}){
        const auto bits=std::bit_cast<uint32_t>(axis);
        for(int b=28;b>=0;b-=4)tape+="0123456789abcdef"[(bits>>b)&15];
    }
}
inline bool replay(const std::string& tape,State& s,std::vector<State>* frames=nullptr){
    if(frames)frames->clear();
    s=State{};
    if(tape.size()<6||tape.size()>MaxTape||tape.compare(0,3,"SC4"))return false;
    Setup setup{tape[3]-'0',tape[4]-'0'};
    size_t i=5;
    if(setup.ski==5){
        if(tape.size()<15)return false;
        for(int* n:{&setup.custom.turn,&setup.custom.edge,&setup.custom.glide})
            for(int j=0;j<3;++j){
                const int d=tape[i++]-'0';
                if(d<0||d>9)return false;
                *n=*n*10+d;
            }
    }
    if(!setup.valid())return false;
    s=State(setup);
    if(frames)frames->push_back(s);
    while(i<tape.size()){
        if(s.done||s.dnf)return false;
        const char c=tape[i++];
        if(c=='x'||c=='y'){
            if(tape.size()-i<16)return false;
            sc::Control input{};input.press=c=='y';
            for(float* axis:{&input.analog,&input.throttle}){
                uint32_t bits=0;
                for(int j=0;j<8;++j){
                    char h=tape[i++];
                    if(h>='0'&&h<='9')bits=bits*16+(h-'0');
                    else if(h>='a'&&h<='f')bits=bits*16+(h-'a'+10);
                    else return false;
                }
                *axis=std::bit_cast<float>(bits);
                if(!std::isfinite(*axis)||std::abs(*axis)>1.f)return false;
            }
            step(s,input);
        }else{
            if(c<'A'||!valid(c-'A'))return false;
            step(s,unsigned(c-'A'));
        }
        if(frames)frames->push_back(s);
    }
    return s.done&&!s.dnf&&s.next==GateCount;
}
inline int millis(const State& s){return int(std::llround(1000.*s.total()));}
// Each split ends at a gate or the finish. Penalties belong to the segment
// where they occurred, so a single missed gate does not pollute later splits.
struct SectorReview {
    int sector=-1,seekFrame=0;
    double loss=0;
};
inline SectorReview review(const std::vector<State>& run,const std::vector<State>& rival){
    SectorReview out;
    if(run.empty()||rival.empty()||!run.back().done||!rival.back().done)return out;
    auto split=[](const std::vector<State>& frames,double x){
        return std::lower_bound(frames.begin(),frames.end(),x,[](const State& a,double b){return a.progress<b;});
    };
    double delta=0;
    int prev=0;
    for(int i=0;i<=GateCount;++i){
        const double x=i==GateCount?Finish:gate(i).x;
        const auto a=split(run,x),b=split(rival,x);
        if(a==run.end()||b==rival.end())return {};
        const double now=a->total()-b->total();
        if(now-delta>out.loss+.0005)out={i,std::max(0,prev-Hz),now-delta};
        prev=int(a-run.begin());delta=now;
    }
    return out;
}
struct V {
    double x=0,y=0,z=0;
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(double k)const{return {x*k,y*k,z*k};}
    double dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    double len()const{return std::sqrt(dot(*this));}
    V norm()const{return *this*(1./std::max(len(),.000001));}
};
struct Pose {
    V hip,shoulders,head,feet[2],tips[2],tails[2],knees[2],elbows[2],hands[2],poles[2],right;
};
inline Pose pose(const State& s){
    Pose p;
    const V front={std::cos(s.yaw),std::sin(s.yaw),0},right={-front.y,front.x,0},up={0,0,1};
    const V origin={s.x,s.y,s.z};
    const double tuck=clamp(.24+.67*s.tuck+.33*s.impact+.19*std::abs(s.steer),0.,1.);
    const double lean=s.steer*(s.grounded?.24:.08);
    auto contact=[&](double u,double v){
        V a=origin+front*u+right*v;
        a.z=s.grounded?height(a.x,a.y):std::max(height(a.x,a.y),s.z+u*s.body.rotation.axes.front.y+v*s.body.rotation.axes.right.y);
        return a;
    };
    p.right=right;
    p.hip=origin+up*(.93-.24*tuck)+front*(-.125-.12*tuck)+right*lean;
    p.shoulders=p.hip+front*(.19+.34*tuck)+up*(.52-.265*tuck)+right*(.37*lean);
    p.head=p.shoulders+front*(.07+.12*tuck)+up*.205;
    for(int i=0;i<2;++i){
        const double sign=i?1.:-1.,offset=sign*(.155+.095*s.brake);
        p.feet[i]=contact(0,offset);
        p.tips[i]=contact(1.19,offset-sign*s.brake*.12)+up*.055;
        p.tails[i]=contact(-.81,offset+sign*s.brake*.19);
        const V ankle=p.feet[i]+up*.135,hip=p.hip+right*(sign*.11);
        const V axis=(hip-ankle).norm(),bend=(front-axis*front.dot(axis)).norm();
        p.knees[i]=(ankle+hip)*.5+bend*std::sqrt(std::max(.0,.46*.46-.25*sq((hip-ankle).len())));
        const V shoulder=p.shoulders+right*(sign*.195);
        p.elbows[i]=shoulder+front*(-.17*tuck)+right*(sign*(.105+.14*s.brake))+up*(-.30+.09*tuck);
        p.hands[i]=p.elbows[i]+front*.318-right*(sign*.045)+up*(.12*tuck-.07);
        p.poles[i]=p.hands[i]-front*1.14+right*(sign*.16)-up*.32;
    }
    return p;
}
} // namespace alpin
