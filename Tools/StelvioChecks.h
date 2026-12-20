#pragma once
#include "StelvioRunout.h"
#include "StelvioDye.h"
#include <cassert>
#include <iostream>

namespace alpin::test {
inline void checkStelvioLine(const std::string& tape){
    if(!isStelvio()||Original)return;
    std::vector<State> frames;
    State finish;
    assert(replay(tape,finish,&frames)&&finish.done&&finish.next==40);
    assert(std::abs(finish.x-Finish)<.001 && courseRevision()==std::string("-geo2"));
    const auto at=std::find_if(frames.begin(),frames.end(),[](const State& s){return s.next==28;});
    assert(at!=frames.end() && at!=frames.begin() && at->grounded);
    const auto land=std::find_if(frames.begin()+1,at,[](const State& s){
        return s.x>2050.&&s.grounded&&s.body.flightLength>10.;
    });
    const auto g=gate(27);
    assert(land!=at&&land->x<g.x&&g.x<gate(28).x);
    const auto peak=std::max_element(frames.begin(),frames.end(),[](const State& a,const State& b){
        return a.measuredSpeed()<b.measuredSpeed();
    });
    assert(peak->x>land->x&&peak->x<2350.);
    for(double side:{-1.,1.}){
        State missed=*(at-1);
        missed.y=g.y+side*(g.half+1.);
        missed.body.position.x=float(missed.y);
        step(missed,Tuck);
        assert(missed.lastMiss&&missed.misses==1&&missed.next==27&&missed.resetIn>0);
    }
    double speed=finish.measuredSpeed();
    for(int tick=0;tick<=stelvio::RunoutTicks;++tick){
        const auto display=stelvio::runout(finish,tick*Dt);
        assert(display.time==finish.time&&display.tick==finish.tick&&display.next==finish.next);
        assert(display.x>=Finish-.001&&display.x<=Finish+85.&&std::abs(display.y-center(display.x))<Edge);
        assert(display.measuredSpeed()<=speed+.001);
        speed=display.measuredSpeed();
    }
    assert(speed<.01);
    dye::Layout marks;
    marks.build(GateCount,Finish,gate,center,[](double x){return height(x,center(x));});
    assert(stelvio::applyDye(marks));
    std::cout<<"PASS Stelvio landing x="<<land->x<<", gate 28 margin="<<g.half-std::abs(at->lastGateOffset)
             <<", both misses, dye, fixed clock through stop"<<std::endl;
}
}
