#pragma once
#include "RaceSim.h"

namespace alpin::stelvio {
// A visual tail on the flat apron. Live, verified replay, ghost and clock
// end together on the finish plane. No extra physics or input samples.
inline constexpr int RunoutTicks=420;
inline bool canCoast(const State& last){
    return isStelvio() && !Original && last.done && !last.dnf && !last.crashed;
}
inline State runout(const State& last,double seconds){
    State s=last;
    if(seconds<=0. || !canCoast(last))return s;
    constexpr double duration=RunoutTicks*Dt;
    const double u=clamp(seconds/duration,0.,1.);
    const double v0=last.measuredSpeed();
    // Integrate a linearly decreasing speed along a gentle constant-radius arc.
    // The skidding skis turn across the travel direction as speed dies away.
    const double distance=v0*duration*(u-.5*u*u);
    const double side=last.y>center(Finish)?-1.:1.;
    const double entry=clamp(last.yaw,-.12,.12);
    const double curve=side*.0042;
    const double angle=entry+curve*distance;
    s.x+=(std::sin(angle)-std::sin(entry))/curve;
    s.y+=(std::cos(entry)-std::cos(angle))/curve;
    s.z=height(s.x,s.y);
    s.speed=v0*(1.-u);s.vz=0.;
    const double turn=u*u*(3.-2.*u);
    const double rise=std::min(1.,u*4.);
    s.yaw=angle+side*turn*.98;
    s.tuck*=1.-rise;s.steer=s.steer*(1.-rise)+side*.6*std::sin(Pi*u);
    s.brake=rise*(1.-turn);s.brakeHeld=s.brake>.1;
    s.body.position=s.body.groundPoint={float(s.y),float(s.z),float(s.x)};
    s.body.momentum=sc::Vec{float(std::sin(angle)*s.speed),0,float(std::cos(angle)*s.speed)}*sc::Mass;
    s.body.posture=float(.5*(1.-s.tuck+s.brake));s.body.lean=float(-s.steer);
    s.modern.legExtension=float((1.-rise)*s.modern.legExtension+rise*(.72+.28*turn));
    s.body.flying=false;s.grounded=true;s.impact=0;
    return s;
}
}
