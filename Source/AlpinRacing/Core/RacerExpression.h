#pragma once
#include "RaceSim.h"

namespace alpin {
// Local joint offsets in centimetres. Race and replay use the same 100 Hz
// sample. After the line, replay time is derived from the runout frame.
struct Expression {
    double jawDegrees, width, lift;
};

namespace face {
inline double smooth(double t) {
    t=clamp(t,0.,1.);
    return t*t*(3.-2.*t);
}
inline double breathing(double time) {
    return .5-.5*std::cos(2.*Pi*(time*.61+.18*std::sin(time*.93)));
}

inline Expression raceMouth(const State& s) {
    const double pace=smooth((s.measuredSpeed()-5.)/27.);
    const double effort=smooth((std::abs(s.steer)-.06)/.75);
    const double pressure=smooth((s.modern.pressure-1.)/.65);
    const double flight=smooth(s.air/.20);
    const double landing=smooth(s.impact/.52);
    const double brace=clamp(.65*effort+.42*pressure+landing+.6*s.brake+.12*s.tuck,0.,1.);
    const double breath=breathing(s.tick*Dt);
    const double opening=(.55+pace*1.35+(1.15+1.15*pace)*breath)*(1.-.86*brace);
    Expression pose{opening+flight*2.35, .29*brace-.12*flight, -.28*brace-.08*flight};
    if(s.crashed||s.dnf)return {.32,.38,-.54};
    return pose;
}
} // namespace face

// Average the last 120 ms of simulation, never the previous render. This
// filters the step from flight to impact even when seeking into a landing.
inline Expression racerExpression(const State& s, const std::vector<State>& history,
                                  double resultSeconds=0., bool personalBest=false) {
    Expression pose=face::raceMouth(s);
    if(s.tick>0 && size_t(s.tick)<history.size() && history[s.tick].tick==s.tick){
        constexpr int window=12;
        const int n=std::min(s.tick+1,window);
        for(int i=1;i<n;++i){
            const auto prior=face::raceMouth(history[s.tick-i]);
            pose.jawDegrees+=prior.jawDegrees;
            pose.lift+=prior.lift;
            pose.width+=prior.width;
        }
        pose.jawDegrees/=n;pose.lift/=n;pose.width/=n;
    }
    if(s.done && resultSeconds>0.) {
        using face::smooth;
        const double breath=face::breathing(s.tick*Dt+resultSeconds);
        const double ease=smooth(resultSeconds/.33);
        const double cheer=personalBest?smooth((resultSeconds-.22)/.30):0.;
        const double shout=cheer*(1.-smooth((resultSeconds-1.)/.68));
        pose.jawDegrees=std::lerp(pose.jawDegrees,3.+2.8*breath,ease)+5.6*shout;
        pose.width=std::lerp(pose.width,-.08,ease)+.69*cheer;
        pose.lift=std::lerp(pose.lift,0.,ease)+1.03*cheer;
    }
    return pose;
}
}
