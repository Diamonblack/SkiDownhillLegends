#pragma once
#include "RaceSim.h"
namespace alpin::test {
// A feedback skier, using ordinary keys only. No changes to the course,
// forces, time, body, or state during reference generation.
struct Pilot {
    double ahead=Practice?.93:.72,damping=Practice?.13:.22,drift=Practice?.3:.7,standAt=Practice?34.:25.;
    // 1 aims at the gate centre, 0 follows the piste without the alternating
    // offset. Only the test driver's target changes, never the gate or solver.
    double gateWeight=1.;
    double headingError(const State& s) const {
        const double look=clamp(s.speed*ahead,8.,50.);
        double target=center(s.x+look);
        if(s.next<GateCount){
            const auto g=gate(s.next);
            target+=gateWeight*(g.y-center(g.x))*ridge(s.x+look,g.x,26.);
        }
        const auto v=s.body.velocity();
        const auto rotation=s.body.rotation.worldInv*s.body.spin;
        const double direction=std::atan2(double(v.x),double(v.z));
        return std::atan2(target-s.y,look)-s.yaw-rotation.y*damping+drift*(s.yaw-direction);
    }
    unsigned operator()(const State& s) const {
        const double error=headingError(s);
        const unsigned pace=Practice?(s.speed<standAt?Tuck:0u):
            (s.speed>standAt?Brake:s.speed<standAt-3.?Tuck:0u);
        return (error>.008?Right:error<-.008?Left:0u)|pace;
    }
};
}
