#pragma once
#include "RaceInput.h"
#include "TrainingPilot.h"
#include <cassert>
#include <iostream>

namespace alpin::test {
inline void checkCompetition(){
    const auto flat=[](sc::Vec){return sc::Ground{};};
    const auto run=[&](Setup setup,bool press,int pattern){
        sc::ModernSki solver;
        sc::Skier b;b.start(0,40);
        const auto tuning=sc::TuningTable(setup.values(),setup.weather==3).sample(
            sc::Weather(setup.weather==3?1:setup.weather),-1.f,setup.weather==3);
        for(int i=1;i<=200;++i){
            auto c=keyboard(Tuck);
            c.press=press&&i!=101;
            if(pattern==0&&i>50)c.digital=1;
            if(pattern==1)c.digital=i%2==0?1.f:-1.f;
            assert(solver.tick(b,c,tuning,flat));
            assert(!b.pressing&&solver.pressure==1.f);
        }
        return b;
    };
    int cases=0;
    for(int weather=0;weather<4;++weather){
        for(const sc::Ski ski:{sc::Presets[0],sc::Presets[1],sc::Presets[2],sc::Presets[3],
                               sc::Presets[4],sc::Ski{0,0,100},sc::Ski{100,0,0},sc::Ski{0,100,0}}){
            const Setup setup{5,weather,ski};
            const auto plain=run(setup,false,0),pump=run(setup,true,0);
            assert((plain.position-pump.position).length()==0.f&&(plain.momentum-pump.momentum).length()==0.f);
            assert(plain.slip==pump.slip&&plain.gripForce==pump.gripForce);
            assert(run(setup,false,1).velocity().length()<=run(setup,false,2).velocity().length()+.0001f);
            ++cases;
        }
    }
    const auto glide=run({3,0},false,2),edge=run({2,0},false,2);
    assert(glide.velocity().length()>edge.velocity().length());
    assert(run({3,0},false,0).position.x<run({2,0},false,0).position.x);
    // Compare the same direction change over the same time and surface.
    // Vary steering duration and solve for the matching stick angle.
    const auto turn=[&](int duration){
        const auto tuning=sc::TuningTable(sc::Presets[0]).sample(sc::Weather::Sun);
        float lo=0,hi=1;
        sc::Skier b;
        for(int trial=0;trial<20;++trial){
            const float stick=(lo+hi)*.5f;
            sc::ModernSki solver;
            b.start(0,30);
            for(int i=0;i<200;++i){
                const bool steering=std::abs(i-90)<duration/2;
                assert(solver.tick(b,{0,0,steering?stick:0,false},tuning,flat));
            }
            const auto v=b.velocity();
            if(std::atan2(v.x,v.z)<.30f)lo=stick;else hi=stick;
        }
        const auto v=b.velocity();
        assert(std::abs(std::atan2(v.x,v.z)-.30f)<.00001f);
        return v.length()*3.6;
    };
    const double smooth=turn(130),abrupt=turn(60);
    std::cout<<"SC8 flat, matched 0.30 rad after 2 seconds: smooth="<<smooth<<" abrupt="<<abrupt<<" km/h"<<std::endl;
    assert(smooth>abrupt);
    assert(padAxis(0)==0&&padAxis(.04f)==0&&padAxis(-.04f)==0&&padAxis(1)==1&&padAxis(-1)==-1);
    auto combo=raceControl(false,true,false,false,true,0,0,.62f,0);
    assert(combo.digital==1.f&&combo.press&&combo.throttle>0&&combo.throttle<1);
    const auto mixed=raceControl(false,false,true,false,true,-.6f,0,0,0);
    assert(mixed.analog<0&&mixed.throttle==1.f&&mixed.press);
    const auto brake=raceControl(true,true,true,true,false,.8f,1,1,0);
    assert(brake.digital==0&&brake.analog==0&&brake.throttle==-1);
    const auto pedal=raceControl(false,true,true,false,true,0,1,1,.62f);
    assert(pedal.digital==1&&pedal.press&&pedal.throttle==-padAxis(.62f));
    assert(raceControl(false,false,true,false,false,0,0,1,.04f).throttle==1.f);
    assert(raceThrottle(false,false,0,1,1)==-1.f);
    assert(std::abs(raceControl(false,false,false,false,false,.62f,.35f,.2f,.4f).analog-padAxis(.62f))<1e-6f);
    assert(std::abs(raceControl(false,false,false,false,false,.62f,.35f,.2f,.4f).throttle+padAxis(.4f))<1e-6f);
    sc::Control received;
    const MotionDriver observer{&received,[](void* dst,State&,sc::Control c){
        *static_cast<sc::Control*>(dst)=c;return true;
    }};
    State playback;
    for(bool press:{false,true}){
        auto turnBrake=pedal;turnBrake.press=press;
        auto sample=header({},observer)+std::string(300,'A');
        record(sample,turnBrake);
        replay(sample,playback,nullptr,observer);
        assert(playback.tick==301&&received.throttle==turnBrake.throttle&&received.press==press);
        assert(received.digital==1.f&&received.analog==0.f);
    }
    State braking,gliding;
    for(int i=0;i<300;++i){step(braking,brake);step(gliding,Tuck);}
    assert(!braking.brakeHeld&&braking.x==gliding.x);
    // Follow the opening bend during the pedal test. A collision freezes
    // the posture for the duration of a reset and invalidates the trial.
    const Pilot pilot;
    auto follow=[&](State& run,sc::Control posture){
        posture.digital=keyboard(pilot(run)).digital;
        step(run,posture);
        assert(!run.dnf&&!run.contacts&&!run.misses);
    };
    for(int i=0;i<100;++i){follow(braking,brake);follow(gliding,{});}
    assert(braking.brakeHeld&&braking.brake==1.&&braking.speed<gliding.speed);
    for(int i=0;i<80;++i)follow(braking,raceControl(false,false,true,false,false,0,0,0,0));
    assert(!braking.brakeHeld&&braking.brake==0.&&braking.tuck==1.);
    std::cout<<"PASS "<<cases<<" flat setups: no press grip or steering spam boost, ski tradeoff, input mixing\n";

    for(int fps:{30,60,90,120,144,240}){
        double countdown=2.5,carry=0.;
        int count=0;
        for(int frame=0;frame<5*fps;++frame)count+=raceSteps(1.f/fps,countdown,carry);
        assert(count==250&&countdown==0.&&raceSteps(.370,countdown,carry)==37);
    }
    double countdown=.004,carry=.007;
    assert(raceSteps(.012,countdown,carry)==1&&countdown==0.&&std::abs(carry-.005)<1.e-12);
}
// Compare the live record/step loop to independent replay after EVERY
// simulation tick, including the fractional finish. No padding-byte memcmp.
inline void checkFrameGroups(const std::vector<sc::Control>& inputs,const std::string& tape,const State& finish,
                             std::ostream* report=nullptr,const char* name="reference"){
    State decoded;
    std::vector<State> reference;
    assert(replay(tape,decoded,&reference)&&reference.size()==inputs.size()+1);
    assert(decoded.time==finish.time&&decoded.y==finish.y&&decoded.top==finish.top);
    auto same=[](sc::Vec a,sc::Vec b){return a.x==b.x&&a.y==b.y&&a.z==b.z;};
    for(int fps:{30,60,90,120,144,240})for(bool stall:{false,true}){
        State s(static_cast<const Setup&>(finish));
        auto recorded=header(s);
        double countdown=2.5,carry=0;
        for(int frame=1;!s.done&&!s.dnf&&frame<=fps*665;++frame){
            const int ticks=raceSteps(stall&&frame==fps*10?.37f:1.f/fps,countdown,carry);
            // An independent integer clock catches lost time even if a run
            // could eventually reach the same finish a few frames later.
            const bool afterStall=stall&&frame>=fps*10;
            const int due=(frame-int(afterStall))*Hz/fps+(afterStall?37:0)-250;
            assert(s.tick+ticks==std::max(0,due));
            for(int i=0;i<ticks&&!s.done&&!s.dnf;++i){
                assert(size_t(s.tick)<inputs.size());
                const auto c=inputs[s.tick];
                record(recorded,c);
                step(s,c);
                const auto& r=reference[s.tick];
                assert(s.tick==r.tick&&s.time==r.time&&s.next==r.next&&s.misses==r.misses&&s.contacts==r.contacts);
                assert(same(s.body.position,r.body.position)&&same(s.body.momentum,r.body.momentum)&&
                       same(s.body.rotation.axes.front,r.body.rotation.axes.front)&&same(s.body.spin,r.body.spin));
                assert(s.body.posture==r.body.posture&&s.body.slip==r.body.slip&&s.body.pressing==r.body.pressing&&
                       s.grounded==r.grounded&&s.jumps==r.jumps&&s.flyTime==r.flyTime&&s.modern.holdTicks==r.modern.holdTicks);
                assert(s.modern.pressure==r.modern.pressure&&s.modern.flexion==r.modern.flexion&&
                       s.modern.airDrag==r.modern.airDrag&&s.modern.edgeUse==r.modern.edgeUse);
                assert(s.modern.legExtension==r.modern.legExtension&&s.modern.travel==r.modern.travel&&
                       s.modern.edgeLoad==r.modern.edgeLoad&&s.modern.glideDecel==r.modern.glideDecel&&
                       s.modern.compressionSpeed==r.modern.compressionSpeed&&s.modern.aeroLift==r.modern.aeroLift);
            }
        }
        assert(s.done&&s.tick==finish.tick&&s.time==finish.time&&s.y==finish.y&&s.top==finish.top&&recorded==tape);
        if(report)*report<<name<<','<<fps<<','<<(stall?370:0)<<','<<s.tick<<','<<s.time<<','<<s.next<<','
                         <<s.misses<<','<<s.contacts<<','<<s.top*3.6<<','<<(recorded==tape)<<'\n';
    }
    std::cout<<"PASS 30/60/90/120/144/240 FPS, with/without 370 ms hitch: identical "<<inputs.size()
             <<" ticks, tape, finish "<<millis(finish)<<" ms\n";
}
}
