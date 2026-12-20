#pragma once
#include "TrainingPilot.h"
#include "CompetitionChecks.h"
#include "ReviewChecks.h"
#include "StelvioChecks.h"
#include "InputChecks.h"
#include <fstream>
#include <iomanip>

namespace alpin::test {
struct LineRun {
    State finish;
    double distance=0,slipDistance=0,margin=100.;
    std::vector<double> marks;
    std::vector<sc::Control> inputs;
    std::string tape=header({});
};
// A decision every 100 ms. Keep full tuck and identical equipment. For
// space-bar timing, learn course markers from the unpressed run once.
// Reuse those distances even if an earlier landing changes the next split.
inline LineRun runLine(double preview,double gateWeight,const std::vector<double>& marks={},bool hold=false,bool analog=false){
    LineRun out;
    auto& s=out.finish;
    const Pilot pilot{preview,.13,.3,34.,gateWeight};
    std::vector<double> positions;
    sc::Control c;
    int lift=0,release=0;
    size_t nextMark=0;
    while(!s.done&&!s.dnf&&!s.misses&&!s.contacts){
        positions.push_back(s.x);
        if(s.tick%10==0){
            c=keyboard(pilot(s));
            c.throttle=1.f;
            if(analog)c=raceControl(false,false,false,false,false,
                float(clamp(8.*pilot.headingError(s),-1.,1.)),0,.81f,0);
        }
        if(nextMark<marks.size()&&s.x>=marks[nextMark]){
            ++nextMark;
            release=s.tick+100;
        }
        c.press=hold||s.tick<release;
        const int gateIndex=s.next;
        const auto last=s.body.position;
        const bool onSnow=s.grounded;
        record(out.tape,c);
        out.inputs.push_back(c);
        step(s,c);
        // Truncate the last path segment at the timing line.
        const double f=s.done?(s.time-(s.tick-1)*Dt)/Dt:1.;
        out.distance+=f*(s.body.position-last).length();
        out.slipDistance+=f*std::abs(s.body.slip)*Dt;
        if(s.next!=gateIndex||s.misses)
            out.margin=std::min(out.margin,gate(gateIndex).half-std::abs(s.lastGateOffset));
        if(onSnow&&!s.grounded)lift=s.tick;
        if(!onSnow&&s.grounded&&s.body.flightLength>=10.f&&lift>80)out.marks.push_back(positions[lift-80]);
    }
    return out;
}
inline void checkLines(std::ostream& rates){
    assert(Practice&&!Original);
    const auto late=runLine(.65,1.),centre=runLine(.85,1.),cut=runLine(.85,0.);
    const auto pressed=runLine(.85,0.,cut.marks);
    const auto held=runLine(.85,0.,{},true);
    assert(held.finish.time==cut.finish.time&&held.finish.y==cut.finish.y&&held.finish.flyTime==cut.finish.flyTime);
    const auto oversteer=runLine(.85,-.5);
    const auto analog=runLine(.85,0.,{},false,true);
    // The wider mapped bends leave a small positive margin with .85 s of
    // anticipation. Deliberately steer late for the missed-gate test.
    const auto outside=runLine(.65,-1.);
    assert(outside.finish.misses==1&&outside.margin<0&&outside.finish.resetIn>0);
    const std::string prefix=std::string("Saved/Test/")+Practice->key+courseRevision();
    std::ofstream csv(prefix+"-technique-sc8.csv");
    csv<<"line,time_s,path_m,drift_m,min_gate_margin_m,gates,misses,crashes,air_s\n"<<std::fixed<<std::setprecision(6);
    auto report=[&](const char* name,const LineRun& run){
        const auto& s=run.finish;
        std::cout<<name<<" time="<<s.time<<" path="<<run.distance<<" slip="<<run.slipDistance
                 <<" margin="<<run.margin<<" gates="<<s.next<<" air="<<s.flyTime<<std::endl;
        assert(s.done&&!s.dnf&&!s.misses&&!s.contacts&&s.next==GateCount&&run.margin>0);
        State repeated;
        assert(replay(run.tape,repeated)&&repeated.time==s.time&&repeated.y==s.y&&repeated.top==s.top);
        csv<<name<<','<<s.time<<','<<run.distance<<','<<run.slipDistance<<','<<run.margin<<','
           <<s.next<<','<<s.misses<<','<<s.contacts<<','<<s.flyTime<<'\n';
    };
    report("late",late);report("centre",centre);report("cut",cut);
    report("oversteer",oversteer);report("cut_held",held);report("cut_press",pressed);
    report("analog",analog);
    assert(oversteer.finish.time>cut.finish.time&&oversteer.margin<cut.margin);
    assert(csv&&centre.finish.time+.1<late.finish.time&&centre.distance<late.distance);
    assert(cut.finish.time+.2<centre.finish.time&&cut.distance<centre.distance&&cut.margin<centre.margin);
    assert(cut.slipDistance<centre.slipDistance);
    assert(!cut.marks.empty()&&pressed.finish.flyTime<cut.finish.flyTime&&pressed.finish.time<cut.finish.time);
    checkReview(prefix,late.tape,pressed.tape);
    checkTimedRace(pressed.inputs,pressed.tape,pressed.finish);
    checkFrameGroups(late.inputs,late.tape,late.finish,&rates,"late");
    checkFrameGroups(cut.inputs,cut.tape,cut.finish,&rates,"cut");
    checkFrameGroups(pressed.inputs,pressed.tape,pressed.finish,&rates,"cut_press");
    checkFrameGroups(analog.inputs,analog.tape,analog.finish,&rates,"analog");
    for(const auto& item:{std::pair{"late",&late},std::pair{"cut",&cut},std::pair{"cut-press",&pressed}}){
        checkStelvioLine(item.second->tape);
        std::ofstream file(prefix+"-"+item.first+"-sc8.run",std::ios::binary);
        file<<item.second->tape;
        file.close();assert(file);
    }
}
}
