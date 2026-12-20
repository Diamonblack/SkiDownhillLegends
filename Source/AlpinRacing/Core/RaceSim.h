#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <bit>
#include "PisteData.h"
#include "StelvioGeometry.h"
#include "StelvioPace.h"
#include "ModernSki.h"
#include "SkiSurface.h"
#include "SC16Track.h"

// Sonnenjoch. Distances are metres, Z is up and +X is down the valley.
// Only the renderer translates metres to Unreal centimetres.
namespace alpin {
constexpr int Hz = sc::Rate, MaxSteps = 660 * Hz, MaxTape = MaxSteps*17+14;
constexpr double Dt = 1.0/Hz, Edge = 17.0;
// One course per standalone game. Cup verification serializes access to this selection.
inline const Layout* Practice = nullptr;
inline double Finish = 1440.0;
inline int GateCount = 20;
inline bool isStelvio(){return Practice&&std::string_view(Practice->key)=="Stelvio";}
// Include the layout revision in both local replay names and the Cup event.
// Old input streams retain their own files and cannot become course records.
inline const char* courseRevision(const Layout* layout=Practice){
    return layout&&std::string_view(layout->key)=="Stelvio"?"-geo2":"";
}
inline std::string competitionKey(const Layout& layout){
    return std::string(layout.key)+courseRevision(&layout);
}
// Only the matching SC16 mesh and maps share world coordinates.
inline const CourseMaps* Maps=nullptr;
inline void selectLayout(const Layout* layout,const CourseMaps* maps=nullptr){
    Original=nullptr;
    Maps=maps;
    Practice=layout;
    Finish=isStelvio()?stelvio::XMax:layout?layout->xmax:1440.;
    GateCount=layout?layout->gates:20;
}
inline void selectOriginal(const tracks::Track& track){
    selectLayout(&track.layout,&track.maps);
    Original=&track;
}
constexpr const char* Course = "sonnenjoch-sc8";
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
    // Original curves can turn back on themselves. In this branch only
    // a spline distance can identify the centre, never a world X.
    if(Original)return Original->pointAt(float(x)).x;
    if(isStelvio())return stelvio::at(x).y;
    if(Practice)return profileAt(x,&Knot::y);
    return 13*std::sin(x*.018) - 6*std::sin(x*.039) + 10*std::sin(x*.009);
}
inline double ridge(double x,double m,double w){return std::exp(-sq((x-m)/w));}
inline double height(double x,double y){
    if(Original)return Original->piste.ground({float(y),0,float(x)},5000.f).height;
    const double d=y-center(x), bank=.041*std::sin(x*.019);
    const double berm=std::max(0.,std::abs(d)-13.0);
    if(isStelvio()){auto p=stelvio::at(x);return p.z+d*p.bank+.025*berm*berm/(1+.075*berm);}
    if(Practice)return profileAt(x,&Knot::z)+d*bank+.025*berm*berm/(1+.075*berm);
    return -.263*x + 4.8*std::sin(.011*x) + 1.45*std::sin(.031*x)
        + 2.05*ridge(x,346,10) + 2.6*ridge(x,808,12) + 2.25*ridge(x,1222,10)
        + .39*std::sin(.235*x)*ridge(x,575,94) + .36*std::sin(.265*x)*ridge(x,1040,80)
        + d*bank + .025*berm*berm/(1+.075*berm);
}
struct Gate { double x,y,half; };
inline Gate gate(int i) {
    if(Original){
        const auto& g=Original->flags[i];
        const auto mid=(g.left+g.right)*.5f;
        return {mid.z,mid.x,(g.right-g.left).length()*.5};
    }
    if(Practice){
        const auto& g=Practice->flags[i];
        const double at=isStelvio()?g.x*(Finish/Practice->xmax):g.x;
        return {at,center(at)+g.offset,g.half};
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
    if(Original)return Original->piste.ground(point);
    const double x=point.z,y=point.x,d=y-center(x),bank=.041*std::sin(x*.019);
    const double berm=std::max(0.,std::abs(d)-13.0);
    const double crossfall=isStelvio()?stelvio::at(x).bank:bank;
    const double dy=crossfall+std::copysign(.025*berm*(2.+.075*berm)/sq(1.+.075*berm),d);
    double along,across;
    double bankSlope=.041*.019*std::cos(.019*x);
    if(isStelvio()){
        // Derive the ski contact plane from the same centre, elevation and
        // varying bank as the mesh. The lateral offset changes at fixed y.
        constexpr double h=.001;
        const auto a=stelvio::at(x-h),b=stelvio::at(x+h);
        across=(b.y-a.y)/(2*h);
        along=(b.z-a.z)/(2*h);
        bankSlope=(b.bank-a.bank)/(2*h);
    }else if(Practice){
        across=profileAt<true>(x,&Knot::y);
        along=profileAt<true>(x,&Knot::z);
    }else{
        across=.234*std::cos(.018*x)-.234*std::cos(.039*x)+.09*std::cos(.009*x);
        auto derivative=[&](double m,double w){return -2*(x-m)/sq(w)*ridge(x,m,w);};
        auto waves=[&](double k,double m,double w){
            return k*std::cos(k*x)*ridge(x,m,w)+std::sin(k*x)*derivative(m,w);
        };
        along=-.263+.0528*std::cos(.011*x)+.04495*std::cos(.031*x)
            +2.05*derivative(346,10)+2.6*derivative(808,12)+2.25*derivative(1222,10)
            +.39*waves(.235,575,94)+.36*waves(.265,1040,80);
    }
    const double dx=along-across*dy+d*bankSlope;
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
// The optional SC16 desktop solver supplies the original 32-bit ground query
// and spline orientation only. Race rules, time and station stay in this core.
struct ReturnPose {
    sc::Vec position;
    sc::Basis axes;
    sc::Vec momentum,ground,normal;
};
static_assert(sizeof(ReturnPose)==84);
struct ReturnSolver {
    void* session=nullptr;
    bool (*solve)(void*,float,ReturnPose&)=nullptr;
};
inline thread_local ReturnSolver DesktopReturn{};
struct State : Setup {
    sc::Vec crashMotion{};
    sc::Skier body{};
    sc::ModernSki modern{};
    sc::Tuning tuning{};
    double x=0,y=0,z=height(0,0),speed=5.,vz=0,yaw=0,steer=0,tuck=0,brake=0;
    double air=0,impact=0,time=0,top=0,flyTime=0,progress=0;
    int tick=0,next=0,misses=0,jumps=0,flights=0,contacts=0,lastGateTick=-1000;
    double lastGateOffset=0;
    float missedThrottle=0,resetIn=0;
    double resetAt=0;
    float station=0,groundAlpha=-1.f;
    void readSurface(){
        const int condition=weather==3?1:weather;
        groundAlpha=Maps?Maps->ground[condition].read(body.position.x,body.position.z):-1.f;
        tuning=sc::TuningTable(values(),weather==3).sample(sc::Weather(condition),groundAlpha,weather==3);

    }
    double distance()const{return Original?station:x;}
    void placeOnTrack(float at,bool start){
        station=at;
        auto p=Original->pointAt(at);p.y=0.f;
        const auto floor=Original->piste.ground(p,5000.f);
        if(floor.material){dnf=true;return;}
        const float initialSpeed=start?5.f:10.f;
        body.rotation.axes=Original->orientation(at);
        body.normal=floor.normal;body.normal.normalize();
        body.groundPoint={p.x,floor.height,p.z};
        body.position={p.x,floor.height+(start?.06f:.5f),p.z};
        body.momentum=body.rotation.axes.front*initialSpeed*sc::Mass;
        ReturnPose exact;
        if(!start&&DesktopReturn.solve&&DesktopReturn.solve(DesktopReturn.session,at,exact)){
            body.position=exact.position;body.rotation.axes=exact.axes;
            body.momentum=exact.momentum;body.groundPoint=exact.ground;body.normal=exact.normal;
        }
        const auto front=body.rotation.axes.front;
        body.flying=false;
        readSurface();
        x=body.position.z;y=body.position.x;z=body.groundPoint.y;speed=initialSpeed;vz=0;
        yaw=std::atan2(double(front.x),double(front.z));
        grounded=true;crashed=false;resetIn=0;missedThrottle=0;air=0;
    }
    bool brakeHeld=false,crashed=false;
    bool lastMiss=false,grounded=true,done=false,dnf=false;
    State(Setup setup={}):Setup(setup){
        if(!setup.valid()){dnf=true;return;}
        if(Original){
            placeOnTrack(Original->start,true);
            progress=station;
            return;
        }
        readSurface();
        body.start(float(z));
        body.normal=snow(body.position).normal;
    }
    double measuredSpeed()const{return modern.initialized?body.velocity().length():body.forwardSpeed();}
    double total()const{return time;}
    double clearance()const{
        const double floor=height(x,y);
        return Original&&floor< -90000.?0.:z-floor;
    }
};
// SC16 uses distance on the start spline. The equivalent coordinate here is
// the course's downhill X. Preserve spin, posture and RNG across a return.
inline void returnToCourse(State& s){
    s.modern={};
    double at=std::max(0.,s.resetAt);
    if(Original){
        if(s.next<GateCount&&Original->flags[s.next].at<at)at=std::max(0.,Original->flags[s.next].at-20.);
        s.placeOnTrack(float(at),false);
        return;
    }
    if(s.next<GateCount&&gate(s.next).x<at)at=std::max(0.,gate(s.next).x-20.);
    s.x=at;s.y=center(at);s.z=height(s.x,s.y);
    const double slope=isStelvio()?(center(at+.01)-center(at-.01))/.02:Practice?profileAt<true>(at,&Knot::y):
        .234*std::cos(.018*at)-.234*std::cos(.039*at)+.09*std::cos(.009*at);
    auto& b=s.body;
    sc::Vec front{float(slope),0,1};front.normalize();
    b.rotation.axes={sc::Up.cross(front),sc::Up,front};
    b.position={float(s.y),float(s.z)+.5f,float(at)};
    b.normal=snow(b.position).normal;
    b.groundPoint={float(s.y),float(s.z),float(at)};
    b.momentum=front*10.f*sc::Mass;
    b.flying=false;
    s.grounded=true;s.crashed=false;s.resetIn=0;s.missedThrottle=0;
    s.speed=10;s.vz=0;s.yaw=std::atan(slope);s.air=0;
}
// D.DE tests the actual line through the pair of poles in the XZ plane.
// Distance along the line is measured with the 3D pole separation.
inline bool crossFlag(State& s,sc::Vec from,sc::Vec to){
    const auto& gatePair=Original->flags[s.next];
    const auto width=gatePair.right-gatePair.left;
    auto side=[&](sc::Vec p){
        const float d=width.z*p.x-width.x*p.z-(width.z*gatePair.left.x-width.x*gatePair.left.z);
        return int(d>0)-int(d<0);
    };
    if(side(from)==side(to))return false;
    const auto move=to-from,offset=from-gatePair.left;
    const float det=move.x*width.z-width.x*move.z;
    if(det==0)return false;
    const float u=-(offset.x*move.z-offset.z*move.x)/det;
    const float distance=width.length();
    s.lastGateOffset=distance*u-distance*.5f;
    s.lastGateTick=s.tick;
    s.lastMiss=u<0.f||u>1.f;
    if(s.lastMiss){
        ++s.misses;s.missedThrottle=1.5f;s.resetIn=1.f;s.resetAt=s.station-20.f;
    }else ++s.next;
    return true;
}
inline void crash(State& s){
    ++s.contacts;s.crashed=true;
    s.crashMotion=s.body.motion;
    if(s.resetIn<=0){s.resetIn=2.2f;s.resetAt=s.distance()-5.;}
}
// A legacy session advances the original desktop simulation. Unbound runs,
// including the server and SC8 replays, use the project's C++ skier.
struct MotionDriver {
    void* session=nullptr;
    bool (*advance)(void*,State&,sc::Control)=nullptr;
    explicit operator bool()const{return advance!=nullptr;}
};
inline void step(State& s,sc::Control input,MotionDriver driver={}){
    if(s.done||s.dnf)return;
    if(s.tick>=MaxSteps){s.dnf=true;return;}
    if(s.crashed){
        ++s.tick;s.time=s.tick*Dt;
        s.resetIn-=sc::Step;
        if(s.resetIn<=0.f)returnToCourse(s);
        if(s.tick==MaxSteps)s.dnf=true;
        return;
    }
    const double oldX=s.x,oldY=s.y,oldZ=s.z;
    const auto previous=s.body.position;
    // d.dE increments the tick after collecting input, before updating d.db.
    const float clock=float(s.tick+1)*sc::Step;
    if(clock<=3.f){
        input.digital=input.analog=0;
        if(!driver)input.press=false;
        input.throttle=clock<=1.f?0.f:1.f;
    }
    s.brakeHeld=input.throttle<0.f;
    if(s.missedThrottle>0.f)s.missedThrottle-=sc::Step;
    if(s.missedThrottle>0.f)input.throttle=-.5f;
    const bool wasFlying=s.body.flying;
    const float oldDistance=s.body.flightLength;
    const float priorY=s.body.velocity().y;
    if(Maps)s.readSurface();
    if(!driver && isStelvio()){
        const auto pace=stelvio::resistance(s.x);
        s.modern.courseDragFactor=pace.drag;
        s.modern.courseSnowFactor=pace.snow;
    }
    const bool terrain=driver?driver.advance(driver.session,s,input):s.modern.tick(s.body,input,s.tuning,snow);
    if(s.dnf)return;
    if(!terrain){
        if(!Original){s.dnf=true;return;}
        ++s.tick;s.time=s.tick*Dt;s.body.position=previous;crash(s);
        return;
    }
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
        if(!wasFlying)++s.flights;
        if(oldDistance<10.f&&b.flightLength>=10.f)++s.jumps;
        s.air+=Dt;s.flyTime+=Dt;
    }else{
        if(wasFlying)s.impact=clamp(driver?(v.y-priorY)/10.:s.modern.landingSpeed/8.,0.,1.);
        s.air=0;
    }
    ++s.tick;s.time=s.tick*Dt;s.top=std::max(s.top,s.measuredSpeed());
    if(!std::isfinite(s.x+s.y+s.z+s.speed+s.yaw)){s.dnf=true;return;}
    if(!Original)s.progress=std::max(s.progress,s.x);
    if((Maps&&Maps->crash.crash(b.position.x,b.position.z))||
       (Original?Original->obstacles.touches(b):std::abs(s.y-center(s.x))>Edge)||v.dot({f.x,0,f.z})< -10.f){
        if(Original&&floorZ< -90000.)s.z=oldZ;
        if(Original&&v.dot({f.x,0,f.z})< -10.f){s.body.motion={};s.body.momentum={};}
        crash(s);return;
    }
    if(Original){
        if(s.resetIn<=0&&s.next<GateCount)crossFlag(s,previous,b.position);
        if(s.resetIn>0.f){
            s.resetIn-=sc::Step;
            if(s.resetIn<=0.f){returnToCourse(s);return;}
        }
        const float before=s.station;
        s.station=Original->station(b.position,previous,before);
        s.progress=std::max(s.progress,double(s.station));
        if(s.station>=Finish&&before<Finish&&s.next==GateCount){
            const float fraction=(float(Finish)-before)/(s.station-before);
            s.done=true;s.progress=Finish;
            // The desktop driver keeps its own clock convention. Modern
            // crosses the finish inside the step that has just completed.
            s.time=driver?int((clock+sc::Step*fraction)*1000.f)/1000.:
                (s.tick-1+(Finish-before)/(s.station-before))*Dt;
        }else if(s.tick==MaxSteps)s.dnf=true;
        return;
    }
    if(s.resetIn<=0 && s.next<GateCount){
        const Gate g=gate(s.next);
        if(s.x>=g.x && oldX<g.x){
            const double gateY=oldY+(s.y-oldY)*(g.x-oldX)/(s.x-oldX);
            s.lastGateOffset=gateY-g.y;
            s.lastGateTick=s.tick;
            s.lastMiss=std::abs(s.lastGateOffset)>g.half;
            if(s.lastMiss){
                ++s.misses;s.missedThrottle=1.5f;s.resetIn=1.f;s.resetAt=s.x-20.;
            }else ++s.next;
        }
    }
    if(s.resetIn>0.f){
        s.resetIn-=sc::Step;
        if(s.resetIn<=0.f)returnToCourse(s);
    }
    if(s.x>=Finish&&s.next==GateCount){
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
inline std::string header(Setup setup,MotionDriver driver={}){
    std::string tape=driver?"L16":"SC8";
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
    // Legacy has distinct steering laws for keys and stick. Preserve a
    // digital turn with a partial trigger without changing old x/y samples.
    const bool keyed=c.digital!=0.f&&tape.compare(0,3,"L16")==0;
    tape+=keyed?(c.press?'v':'u'):(c.press?'y':'x');
    for(float axis:{c.digital!=0.f?c.digital:c.analog,c.throttle}){
        const auto bits=std::bit_cast<uint32_t>(axis);
        for(int b=28;b>=0;b-=4)tape+="0123456789abcdef"[(bits>>b)&15];
    }
}
using ReplayObserver=void (*)(const State&,sc::Control);
inline bool replay(const std::string& tape,State& s,std::vector<State>* frames=nullptr,MotionDriver driver={},ReplayObserver observe=nullptr){
    if(frames)frames->clear();
    s=State{};
    if(tape.size()<6||tape.size()>MaxTape||tape.compare(0,3,driver?"L16":"SC8"))return false;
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
        const bool keyed=driver&&(c=='u'||c=='v');
        if(keyed||c=='x'||c=='y'){
            if(tape.size()-i<16)return false;
            sc::Control input{};input.press=c=='y'||c=='v';
            for(float* axis:{keyed?&input.digital:&input.analog,&input.throttle}){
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
            if(keyed&&std::abs(input.digital)!=1.f)return false;
            if(observe)observe(s,input);
            step(s,input,driver);
        }else{
            if(c<'A'||!valid(c-'A'))return false;
            const auto input=keyboard(unsigned(c-'A'));
            if(observe)observe(s,input);
            step(s,input,driver);
        }
        if(frames)frames->push_back(s);
    }
    return s.done&&!s.dnf&&s.next==GateCount;
}
inline int millis(const State& s){return int(std::llround(1000.*s.total()));}
// Find the accepted gate crossing, even if an earlier attempt reached its
// longitudinal coordinate before a miss. Interpolate within the accepted tick.
struct Passage {int frame=-1; double time=0,speed=0;};
inline Passage passage(const std::vector<State>& frames,int index){
    if(frames.empty()||index>GateCount||index< -1)return {};
    if(index<0)return {0,frames.front().time,frames.front().measuredSpeed()};
    if(index==GateCount)return frames.back().done?
        Passage{int(frames.size())-1,frames.back().time,frames.back().measuredSpeed()}:Passage{};
    const auto it=std::lower_bound(frames.begin(),frames.end(),index+1,[](const State& a,int n){return a.next<n;});
    if(it==frames.begin()||it==frames.end())return {};
    const auto& prev=*(it-1);
    const double t=Original||it->x<=prev.x?1.:clamp((gate(index).x-prev.x)/(it->x-prev.x),0.,1.);
    return {int(it-frames.begin()),std::lerp(prev.time,it->time,t),
        std::lerp(prev.measuredSpeed(),it->measuredSpeed(),t)};
}
// All gains/losses here start at the gate BEFORE the selected turn. The
// second reading includes the following two turns, or ends at the finish.
struct SectorReview {
    int sector=-1,seekFrame=0;
    double loss=0;
    int through=-1;
    double throughLoss=0,gateSpeed=0,rivalGateSpeed=0,exitSpeed=0,rivalExitSpeed=0;
    bool reset=false;
};
inline SectorReview reviewSection(const std::vector<State>& run,const std::vector<State>& rival,int sector){
    if(sector<0||sector>GateCount||run.empty()||rival.empty()||!run.back().done||!rival.back().done)return {};
    const int through=std::min(GateCount,sector+2);
    const auto a=passage(run,sector-1),b=passage(rival,sector-1);
    const auto g=passage(run,sector),h=passage(rival,sector);
    const auto x=passage(run,through),y=passage(rival,through);
    if(std::min({a.frame,b.frame,g.frame,h.frame,x.frame,y.frame})<0)return {};
    const double before=a.time-b.time;
    auto recovery=[](const State& start,const State& end){
        return start.misses!=end.misses||start.contacts!=end.contacts;
    };
    return {sector,std::max(0,a.frame-Hz),g.time-h.time-before,through,x.time-y.time-before,
            g.speed,h.speed,x.speed,y.speed,recovery(run[a.frame],run[x.frame])||recovery(rival[b.frame],rival[y.frame])};
}
inline SectorReview review(const std::vector<State>& run,const std::vector<State>& rival){
    SectorReview out;
    if(run.empty()||rival.empty()||!run.back().done||!rival.back().done)return out;
    for(int i=0;i<=GateCount;++i){
        const auto window=reviewSection(run,rival,i);
        if(window.sector<0)return {};
        if(window.loss>.0005&&window.loss>out.loss)out=window;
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
    const double brake=s.grounded&&!s.crashed?s.brake:0.;
    const double tuck=clamp(.24*(1.-brake)+.67*s.tuck+.33*s.impact+.19*std::abs(s.steer),0.,1.);
    const double lean=s.steer*(s.grounded?.24:.08);
    auto contact=[&](double u,double v){
        V a=origin+front*u+right*v;
        a.z=s.grounded?height(a.x,a.y):std::max(height(a.x,a.y),s.z+u*s.body.rotation.axes.front.y+v*s.body.rotation.axes.right.y);
        return a;
    };
    p.right=right;
    const double knees=s.modern.initialized?clamp(.24*(1.-brake)+.67*(1.-s.modern.legExtension)+
        .33*s.impact+.19*std::abs(s.steer)+.12*s.modern.flexion,0.,1.):tuck;
    p.hip=origin+up*(.93-.24*knees)+front*(-.125-.12*knees)+right*lean;
    p.shoulders=p.hip+front*(.19+.34*tuck-.10*brake)+up*(.52-.265*tuck)+right*(.37*lean);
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
        p.hands[i]=p.elbows[i]+front*(.318-.15*brake)+right*(sign*(.19*brake-.045))+up*(.12*tuck-.07);
        p.poles[i]=p.hands[i]-front*1.14+right*(sign*.16)-up*.32;
    }
    return p;
}
} // namespace alpin
