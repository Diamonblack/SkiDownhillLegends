#pragma once
#include "RaceInput.h"
#include <cassert>
#include <iostream>

namespace alpin::test {
inline void checkTimedInput(){
    using C=TimedInput;
    C input;
    input.push(.010,C::Left,1);
    input.push(.014,C::A,1);
    input.push(.017,C::Left,0);
    input.push(.029,C::A,0);
    input.push(.025,C::StickX,.6f);
    input.push(.025,C::RT,.8f);
    assert(input.sampleThrough(.009).digital==0);
    assert(input.sampleThrough(.010).digital==-1&&input.sampleThrough(.020).digital==-1);
    auto axis=input.sampleThrough(.030);
    assert(axis.digital==0&&axis.analog==padAxis(.6f)&&axis.throttle==padAxis(.8f));
    input.push(.031,C::LT,.7f);
    input.push(.032,C::W,1);
    input.push(.036,C::PadPress,1);
    auto brake=input.sampleThrough(.04);
    assert(brake.throttle==-padAxis(.7f)&&brake.press&&brake.digital==0);
    input.push(.05,C::Space,1);
    input.releaseAll();
    assert(!input.sampleThrough(.06).press&&input.held[C::W]==0&&input.held[C::StickX]==0);
    input.push(.1,C::Left,1);input.push(.2,C::Left,0);
    input.push(.3,C::S,1);
    input.sync();
    const auto resumed=input.sampleThrough(3.);
    assert(!resumed.digital&&resumed.throttle==-1);
}

// Generate independent press/release events halfway through their intended
// 10 ms ticks. Deliver them only at the end of the next render frame.
inline void checkTimedRace(const std::vector<sc::Control>& keys,const std::string& expected,const State& finish){
    using C=TimedInput;
    const double origin=137.125,count=2.5;
    std::vector<C::Event> events;
    sc::Control old;
    for(size_t i=0;i<keys.size();++i){
        const auto& c=keys[i];
        auto edge=[&](C::Channel k,bool prev,bool next){
            if(prev!=next)events.push_back({origin+count+(i+.5)*Dt,k,float(next)});
        };
        edge(C::A,old.digital<0,c.digital<0);edge(C::D,old.digital>0,c.digital>0);
        edge(C::W,old.throttle>0,c.throttle>0);edge(C::S,old.throttle<0,c.throttle<0);
        edge(C::Space,old.press,c.press);
        old=c;
    }
    assert(!events.empty());
    for(int fps:{60,144,240})for(bool stall:{false,true}){
        C queue;
        State run;
        double countdown=count,carry=0,last=origin;
        size_t next=0;
        std::string tape=header(run);
        for(int frame=1;!run.done&&!run.dnf&&frame<660*fps;++frame){
            const double now=origin+double(frame)/fps+(stall&&frame>=fps*10?.37-1./fps:0.);
            while(next<events.size()&&events[next].time<=now){
                const auto& e=events[next++];
                queue.push(e.time,e.channel,e.value);
            }
            const int due=raceSteps(now-last,countdown,carry);
            last=now;
            for(int j=0;j<due&&!run.done;++j){
                const auto input=queue.sampleThrough(stepBoundary(now,carry,due,j));
                assert(size_t(run.tick)<keys.size());
                const auto& k=keys[run.tick];
                assert(input.digital==k.digital&&input.throttle==k.throttle&&input.press==k.press);
                record(tape,input);step(run,input);
            }
        }
        assert(next==events.size()&&tape==expected&&run.done&&run.time==finish.time&&run.y==finish.y);
    }
    std::cout<<"PASS SC8 timestamped race: "<<events.size()<<" events, 60/144/240 FPS, with/without 370 ms hitch\n";
}
}
