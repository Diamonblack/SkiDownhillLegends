#pragma once
#include "RaceSim.h"
#include <cassert>
#include <iostream>

namespace alpin::test {
inline void checkModern(){
    // The returned normal must be perpendicular to both measured tangents,
    // including the bank and the shoulder beyond the groomed part.
    for(double x:{25.,175.,380.,574.,808.,1250.})for(double offset:{-14.,0.,9.,15.}){
        const double y=center(x)+offset;
        const auto n=snow({float(y),0,float(x)}).normal;
        constexpr double h=.001;
        const double dx=(height(x+h,y)-height(x-h,y))/(2*h);
        const double dy=(height(x,y+h)-height(x,y-h))/(2*h);
        assert(std::abs(n.z+n.y*dx)<.00001&&std::abs(n.x+n.y*dy)<.00001);
    }
    const auto flat=[](sc::Vec){return sc::Ground{};};
    // At fixed attitude the drag force scales with speed squared. An open
    // tuck or a skid exposes more area on either side of the fall line.
    sc::Skier compact;
    compact.posture=0;
    sc::ModernSki aero;
    assert(aero.airResistance(compact,{}).length()==0.f&&aero.airDrag==0);
    aero.airResistance(compact,{0,0,15});
    const float slowForce=aero.airDrag;
    const auto fast=aero.airResistance(compact,{0,0,30});
    assert(aero.airDrag==4.f*slowForce&&std::abs(aero.dragArea-.235f)<1.e-6f);
    assert(std::abs(fast.z-30.f/(1.f+.5f*1.08f*.235f*30.f*sc::Step/85.f))<1.e-5f);
    const auto area=sc::ModernSki::frontalArea;
    assert(area(0,.7f,0)>area(0,0,0)&&area(0,0,.2f)>area(0,0,0));
    assert(area(0,.7f,.2f)==area(0,-.7f,-.2f));
    assert(area(0,0,0)<area(.25f,0,0)&&area(.25f,0,0)<area(.5f,0,0)&&area(.5f,0,0)<area(1,0,0));
    // A short W release extends the legs before the torso rises; an analog
    // release in between tuck and upright gives a stable, learnable setting.
    sc::Skier released,analogRelease,held;
    released.posture=analogRelease.posture=held.posture=0.f;
    sc::ModernSki releasedSim,analogSim,heldSim;
    for(int i=0;i<8;++i){
        releasedSim.controls(released,{0.f});
        analogSim.controls(analogRelease,{.5f});
        heldSim.controls(held,{1.f});
    }
    assert(releasedSim.legExtension>heldSim.legExtension&&releasedSim.legExtension>2*released.posture);
    for(int i=0;i<10;++i){
        releasedSim.controls(released,{0.f});
        analogSim.controls(analogRelease,{.5f});
    }
    assert(releasedSim.legExtension==1.f&&analogSim.legExtension==.5f);
    assert(released.posture<.3f&&analogRelease.posture<.3f);
    sc::Skier flightBody;flightBody.flying=true;
    sc::ModernSki flightSim;
    flightSim.controls(flightBody,{1.f});
    flightSim.airResistance(flightBody,{0,0,35});
    const float compactFlight=flightSim.dragArea;
    flightBody.posture=.6f;
    flightSim.airResistance(flightBody,{0,0,35});
    assert(flightSim.dragArea>compactFlight);
    flightBody.start(100.f,35.f);flightBody.position.y=100.f;flightBody.flying=true;
    flightBody.posture=0.f;
    flightSim.initialized=true;
    assert(flightSim.tick(flightBody,{},sc::TuningTable(sc::Presets[0]).sample(sc::Weather::Sun),flat));
    assert(flightBody.flying&&flightSim.aeroLift>0.f&&flightSim.aeroLift<=.28f*sc::ModernSki::Gravity*sc::ModernSki::RaceMass);
    assert(flightSim.lift(flightBody,{}).length()==0.f&&flightSim.aeroLift==0);
    flightSim.lift(flightBody,{0,0,15});
    const float lift15=flightSim.aeroLift;
    const auto redirected=flightSim.lift(flightBody,{0,0,30});
    assert(lift15>0.f&&flightSim.aeroLift==4*lift15&&std::abs(redirected.length()-30.f)<1e-5f);
    assert(redirected.y>0&&flightSim.glideLoss(30,.01f,0)==0);
    const auto sun=sc::TuningTable(sc::Presets[0]).sample(sc::Weather::Sun);
    const auto ice=sc::TuningTable(sc::Presets[0],true).sample(sc::Weather::Ice,-1,true);
    auto run=[&](sc::Control input,float speed,int ticks,const sc::Tuning& ski){
        sc::Skier b;b.start(0,speed);
        sc::ModernSki solver;
        for(int i=0;i<ticks;++i){
            const auto prior=b.velocity().length();
            assert(solver.tick(b,input,ski,flat));
            assert(!b.flying&&b.velocity().length()<=prior+.0001f);
            assert(solver.edgeUse>=0&&solver.edgeUse<=1&&solver.flexion==0);
            assert(std::abs(b.rotation.axes.front.length()-1.f)<.00001f);
        }
        return b;
    };
    const auto left=run(keyboard(Left),30,60,sun);
    const auto right=run(keyboard(Right),30,60,sun);
    const auto half=run({0,0,.5f,false},30,60,sun);
    const auto stick=run({0,0,1,false},30,60,sun);
    const auto slick=run(keyboard(Right),30,60,ice);
    assert(left.position.x==-right.position.x&&left.position.z==right.position.z);
    assert(stick.position.x==right.position.x&&half.position.x>0&&half.position.x<right.position.x);
    assert(slick.position.x<right.position.x&&std::abs(slick.slip)>std::abs(right.slip));
    assert(run(keyboard(Right),12,60,sun).rotation.axes.front.x>right.rotation.axes.front.x);
    auto speedAfter=[&](float throttle){return run({throttle},30,100,sun).velocity().length();};
    for(float level=-1.f;level<1.f;level+=.25f)assert(speedAfter(level)<speedAfter(level+.25f));
    std::cout<<"SC8 flat 108 km/h after 1s: tuck="<<3.6*speedAfter(1)<<" upright="<<3.6*speedAfter(0)
             <<" brake="<<3.6*speedAfter(-1)<<" km/h, steer 0.6s: half="<<half.position.x
             <<" full="<<right.position.x<<" extreme_ice="<<slick.position.x<<" m"<<std::endl;

    // Drop off a ledge. Opposite keys and the jump button cannot supply a
    // lateral impulse in the air. Landing removes the closing velocity once.
    auto ledge=[](sc::Vec p){return sc::Ground{p.z<1.f?0.f:-5.f};};
    sc::Skier a;a.start(0,20);
    sc::ModernSki sim;
    for(int i=0;i<10;++i)assert(sim.tick(a,{},sun,ledge));
    assert(a.flying);
    auto other=a;auto copy=sim;
    for(int i=0;i<150&&a.flying;++i){
        assert(sim.tick(a,keyboard(Left|Press),sun,ledge));
        assert(copy.tick(other,keyboard(Right),sun,ledge));
        assert(a.position.x==0.f&&a.position.y==other.position.y&&a.position.z==other.position.z);
        if(a.flying)assert(a.gripForce==0&&!a.pressing);
    }
    assert(!a.flying&&sim.landingSpeed>8.f&&sim.landingSpeed<10.f&&std::abs(a.velocity().y)<.0001f);
    assert(sim.tick(a,{},sun,ledge)&&sim.landingSpeed==0&&!a.flying);
    std::cout<<"PASS terrain tangents, no flat acceleration, symmetric steering, grip, posture, free flight, landing\n";
}
}
