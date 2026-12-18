#pragma once
#include "SkiTuning.h"

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin::sc {
// Coordinates in metres: x right, y up, z forward. Preserve single precision
// and order of integration, including the two momentum updates per clock tick.
inline constexpr int Rate=100;
inline constexpr float Step=1.f/Rate, PiF=3.14159265358979323846f;
inline constexpr float Mass=40.f, InvMass=1.f/Mass, Inertia=80.f;
struct Vec {
    float x=0,y=0,z=0;
    Vec operator+(Vec v)const{return {x+v.x,y+v.y,z+v.z};}
    Vec operator-(Vec v)const{return {x-v.x,y-v.y,z-v.z};}
    Vec operator*(float f)const{return {x*f,y*f,z*f};}
    float dot(Vec v)const{return x*v.x+y*v.y+z*v.z;}
    Vec cross(Vec v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
    float length()const{return std::sqrt(dot(*this));}
    float normalize(){
        const float n=length();
        if(n>1.1920929e-12f){*this=*this*(1.f/n);return n;}
        *this={};return 0;
    }
    Vec alongSurface(Vec normal) const {return *this-normal*dot(normal);}
};
inline constexpr Vec Up{0,1,0};
struct Basis {
    Vec right,up,front; // column vectors
    Vec operator*(Vec v) const {return right*v.x+up*v.y+front*v.z;}
    Basis operator*(const Basis& b) const {return {*this*b.right,*this*b.up,*this*b.front};}
    Basis transpose() const {
        return {{right.x,up.x,front.x},{right.y,up.y,front.y},{right.z,up.z,front.z}};
    }
    static constexpr Basis diagonal(float f){return {{f,0,0},{0,f,0},{0,0,f}};}
    static Basis axisAngle(Vec a,float angle) {
        const float c=float(std::cos(double(angle))),s=float(std::sin(double(angle))),t=1.f-c;
        const float xy=a.x*a.y*t,xz=a.x*a.z*t,yz=a.y*a.z*t;
        return {{a.x*a.x*t+c,xy+a.z*s,xz-a.y*s},
                {xy-a.z*s,a.y*a.y*t+c,yz+a.x*s},
                {xz+a.y*s,yz-a.x*s,a.z*a.z*t+c}};
    }
    void correctDrift(){
        const float det=right.x*(up.y*front.z-front.y*up.z)
            +up.x*(front.y*right.z-right.y*front.z)+front.x*(right.y*up.z-up.y*right.z);
        if(std::abs(det-1.f)<=.03f)return;
        right.normalize();
        up=up.alongSurface(right);up.normalize();
        front=front-(right*right.dot(front)+up*up.dot(front));front.normalize();
    }
};
inline constexpr Basis Moment=Basis::diagonal(Inertia);
inline constexpr Basis InvMoment=Basis::diagonal((Inertia*Inertia)*(1.f/(Inertia*Inertia*Inertia)));
struct Rotation {
    Basis axes=Basis::diagonal(1),inverse{},worldInv{};
    void integrate(Vec& spin){
        Vec axis=worldInv*spin;
        const float angleSq=axis.dot(axis)*Step*Step;
        if(angleSq>9.869605f)spin={};
        else if(angleSq>0.f){
            const float angle=axis.normalize()*Step;
            axes=Basis::axisAngle(axis,angle)*axes;
            axes.correctDrift();
        }
        inverse=axes.transpose();
        worldInv=axes*InvMoment*inverse;
    }
};
struct Random {
    uint32_t v[5]{};
    uint32_t next(){
        const uint64_t n=2111111111ull*v[3]+1492ull*v[2]+1776ull*v[1]+5115ull*v[0]+v[4];
        v[4]=uint32_t(n>>32);
        for(int i=3;i>0;--i)v[i]=v[i-1];
        return v[0]=uint32_t(n);
    }
    explicit Random(uint32_t seed=0){
        for(auto& x:v){seed=seed*29943829u-1u;x=seed;}
        for(int i=0;i<19;++i)next();
    }
    float variation(){return float(next())/4294967296.f;}
};
struct Control {
    float throttle=0,digital=0,analog=0;
    bool press=false;
};
struct Ground {
    float height=0;
    Vec normal=Up;
    int material=0;
};
struct Skier {
    Vec position{},momentum{},spin{},normal=Up,groundPoint{},motion{},smoothedAccel{};
    Rotation rotation{};
    Random random{};
    float posture=.5f,pressTime=0,leanAngle=PiF/2,lean=0;
    float slip=0,gripForce=0,flightLength=0,landingTime=0;
    Vec takeoff{};
    int stance=0;
    bool flying=false,pressing=false,landingPredicted=false,shallow=false;

    // The start routine places the board first. Its inverse tensors are first
    // calculated by the predicted transform update, not by the start routine.
    void start(float height,float startSpeed=5.f,uint32_t seed=0){
        *this=Skier{};
        position.y=height+.06f;
        groundPoint.y=height;
        momentum=rotation.axes.front*(startSpeed*Mass);
        random=Random(seed);
    }
    Vec velocity()const{return momentum*InvMass;}
    float forwardSpeed()const{return velocity().dot(rotation.axes.front);}
    void changePosture(float throttle){
        // Hysteresis reads the previous frame. Press time also lags by a tick.
        const float p=posture*2;
        const int base=std::min(1,int(p));
        if(p-base<.4f)stance=base;
        else if(p-base>1.f-.4f)stance=base+1;
        const float target=std::clamp((1.f-throttle)*.5f,0.f,1.f);
        if(std::abs(target-.5f)>.1f){
            if(target<posture)posture-=Step*1.35f;
            else if(target>posture)posture+=Step*1.35f;
        }else if(posture>.5f)posture=std::max(.5f,posture-Step*1.35f);
        else posture=std::min(.5f,posture+Step*1.35f);
        if(pressTime>0.f){
            if(double(pressTime)<=.33)posture+=Step*3.f;
            else if(pressTime<1.f)posture-=Step;
        }
        posture=std::clamp(posture,0.f,1.f);
    }
    struct Loads {Vec force,torque;};
    Loads forces(Control input,const Tuning& ski) {
        changePosture(input.throttle);
        const auto& axes=rotation.axes;
        const Vec omega=rotation.worldInv*spin;
        const float factor=1.f+std::max(0.f,float(stance)*.85f-.33f)/.52f*1.9f;
        const float drag=(flying?.0015f:.00075f)*factor;
        Vec dir=velocity();
        const float speed=dir.normalize();
        Vec accel{},torque{},force{0,-5.41f*Mass,0};
        pressTime=input.press?pressTime+Step:0.f;
        if(!flying){
            pressing=double(pressTime)>.7 && pressTime<1.f;
            if(pressing)force=force+normal*(-1.f)*Mass*7.f;
            Vec side=axes.right.alongSurface(normal);
            side.normalize();
            const Vec forward=axes.front.alongSurface(normal);
            const float lateral=momentum.dot(side)*InvMass;
            constexpr float hz=1.f/Step;
            const float angle=(ski.turn[stance]+random.variation())*PiF/180.f*Step;
            const Vec steerMoment=axes*Moment*rotation.inverse*normal*angle;
            const float steer=std::clamp(input.digital==0?input.analog:input.digital,-1.f,1.f);
            torque=steerMoment*steer*hz;
            if(steer!=0.f && input.digital==0.f){
                const Vec wanted=InvMoment*(Moment*Up*angle*steer*hz)*.5f;
                const Vec bodyOmega=rotation.inverse*omega;
                const float correction=std::clamp(((wanted-bodyOmega)*hz+bodyOmega*2.f).y*(1.f/(hz*angle)),-2.f,2.f)-steer;
                torque=torque+steerMoment*correction*hz;
            }
            const float limit=9.81f*ski.grip[stance];
            const float sliding=-lateral*ski.lateral[stance];
            float edge=-lateral*hz;
            const float demand=std::abs(edge);
            if(demand>limit)edge=edge*limit/demand;
            const float applied=std::min(demand,limit)>std::abs(sliding)?edge:sliding;
            accel=side*applied+forward*(-1.f)*forward.dot(velocity())*ski.glide;
            slip=slip*.9f+applied*.1f;
            gripForce=gripForce*.9f+edge*.1f;
        }
        accel=accel+dir*(-speed*speed*drag);
        torque=torque-axes*Moment*axes.transpose()*(omega*2.f);
        return {force+accel*Mass,torque};
    }
    void integrate(const Loads& load){
        momentum=momentum+load.force*Step;
        spin=spin+load.torque*Step;
    }
    void advance(){
        position=position+velocity()*Step;
        rotation.integrate(spin);
    }
    struct Contact {Vec point,axis;};
    void resolve(const Contact& contact){
        const Vec arm=contact.point-position;
        const Vec axis=contact.axis;
        const Vec relative=(rotation.worldInv*spin).cross(arm)+velocity();
        const float closing=-relative.dot(axis);
        if(closing<=0.f)return;
        const float inverseMass=axis.dot((arm*(-1.f)).cross(rotation.worldInv*arm.cross(axis)))+InvMass;
        const Vec impulse=axis*((1.f/inverseMass)*closing);
        spin=spin+arm.cross(impulse);
        momentum=momentum+impulse;
    }
    void updateFlight(bool touching){
        if(!flying){
            if(position.y>groundPoint.y+.3f){flying=true;takeoff=position;flightLength=0;}
        }else{
            flightLength=(takeoff-position).length();
            if(touching)flying=false;
        }
        const float towards=velocity().dot(normal);
        landingTime=0;landingPredicted=false;shallow=false;
        if(std::abs(towards)>=.0001f){
            landingTime=-(position-groundPoint).dot(normal)/towards;
            landingPredicted=landingTime>=0.f;
            shallow=landingPredicted&&std::abs(towards)<3.f;
        }
    }
    void updateLean(Vec lastPos){
        const Vec prev=motion;
        motion=(position-lastPos)*(1.f/Step);
        smoothedAccel=smoothedAccel*.92f+(motion-prev)*(1.f/Step)*.08f;
        Vec side=rotation.axes.right;side.y=0;side.normalize();
        Vec load=smoothedAccel;load.y=9.81f;load.normalize();
        auto angle=[](float y,float x){
            if(x==0.f)return y==0.f?0.f:(y>0?PiF/2:-PiF/2);
            const float a=float(std::atan(double(y/x)));
            return x<0.f?a+(y>=0.f?PiF:-PiF):a;
        };
        const float target=(angle(load.y,side.dot(load))-PiF/2)*.3f+PiF/2;
        leanAngle=leanAngle*.94f+std::clamp(target,PiF/5,PiF*4/5)*.06f;
        lean=(leanAngle-angle(rotation.axes.up.y,side.dot(rotation.axes.up)))/(PiF/4);
    }
    template<class Terrain> bool tick(Control input,const Tuning& ski,const Terrain& sample){
        const Vec last=position;
        const Rotation original=rotation;
        const Loads load=forces(input,ski);
        integrate(load);advance();
        const Ground center=sample(position);
        if(center.material!=0 || std::abs(center.height-position.y)>1000.f)return false;
        groundPoint={position.x,center.height,position.z};
        normal=center.normal;
        Contact hits[8];
        int count=0;
        // Order affects angular momentum, including the contacts above the board.
        for(float h:{-.1f,.1f}){
            for(Vec local:{Vec{.4f,h,1.2f},Vec{-.4f,h,1.2f},Vec{-.4f,h,-1.2f},Vec{.4f,h,-1.2f}}){
                const Vec point=rotation.axes*local+position;
                const Ground floor=sample(point);
                if(point.y<floor.height && floor.height-point.y<=1000.f)hits[count++]={point,floor.normal};
            }
        }
        // Rewind the transform only. Both applications of force are intentional.
        rotation=original;position=last;
        auto passes=[&](int n){for(int i=0;i<n;++i)for(int j=0;j<count;++j)resolve(hits[j]);};
        passes(3);integrate(load);passes(4);advance();
        updateFlight(count!=0);
        updateLean(last);
        return true;
    }
};
} // namespace alpin::sc
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
