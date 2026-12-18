#pragma once
#include "RaceSim.h"

// Feedback driver shared by the standalone and desktop replay tests.
// This only selects ordinary keys. Never mutate the skier to pass a gate.
namespace alpin::test {
using sc::Vec;
inline unsigned sc16Pilot(const State& s,double ahead,double damping,double drift,double limit){
    const float look=float(clamp(s.speed*ahead,7.,45.));
    const auto& track=*Original;
    Vec target=track.pointAt(s.station+look);
    if(s.next<GateCount){
        const auto& g=track.flags[s.next];
        const Vec middle=(g.left+g.right)*.5f;
        const Vec delta=middle-track.pointAt(g.at);
        target=target+delta*float(ridge(s.station+look,g.at,22.));
    }
    const auto v=s.body.velocity();
    const auto omega=s.body.rotation.worldInv*s.body.spin;
    auto wrap=[](double a){return std::remainder(a,2*Pi);};
    const double heading=std::atan2(target.x-s.y,target.z-s.x);
    const double error=wrap(heading-s.yaw)-omega.y*damping+drift*wrap(s.yaw-std::atan2(double(v.x),double(v.z)));
    const unsigned pace=s.speed>limit?Brake:s.speed<limit-3.?Tuck:0u;
    return (error>.008?Right:error<-.008?Left:0u)|pace;
}
// Modern test runs: look ahead for bends that need an upright stance or
// braking before turn-in. The pilot has only the same five keys as the player.
inline unsigned modernPilot(const State& s,double limit=27.){
    const auto& track=*Original;
    auto chord=[&](float at){
        Vec d=track.pointAt(at+10.f)-track.pointAt(at);
        d.y=0.f;d.normalize();return d;
    };
    float at=s.station;
    auto prev=chord(at);
    for(int i=1;i<=5&&at+20.f<Finish;++i){
        at+=10.f;
        const auto next=chord(at);
        const double curvature=(prev-next).length()/10.;
        // v^2 = a*r in the bend, plus braking distance at 2.5 m/s^2.
        const double safeSpeed=std::sqrt(9./std::max(.001,curvature)+5.*(i-1)*10.);
        limit=std::min(limit,std::max(14.,safeSpeed));
        prev=next;
    }
    return sc16Pilot(s,.85,.13,.3,limit);
}
}
