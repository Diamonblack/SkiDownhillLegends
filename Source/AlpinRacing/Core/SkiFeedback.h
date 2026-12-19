#pragma once

#include <algorithm>
#include <cmath>

namespace alpin {
struct SkiFeedback {
    float edge=0.f, release=0.f, landing=0.f;
};

inline float feedbackClamp(float value,float low,float high) {
    return std::max(low,std::min(value,high));
}

inline SkiFeedback measureSkiFeedback(float edgeUse,float pressure,float slip,float flexion,
                                      float legExtension,float landingSpeed,bool grounded,bool wasAirborne) {
    SkiFeedback out;
    const float slipLevel=feedbackClamp((std::abs(slip)-.16f)/1.4f,0.f,1.f);
    out.edge=grounded?feedbackClamp((edgeUse-.68f)/.32f,0.f,1.f)*(.25f+.75f*slipLevel):0.f;
    out.release=grounded?feedbackClamp(flexion*.8f+(1.f-feedbackClamp(pressure,0.f,1.f))*.25f,0.f,1.f)
        *feedbackClamp(.2f+legExtension*.8f,0.f,1.f):0.f;
    out.landing=wasAirborne&&grounded?feedbackClamp(landingSpeed/8.f,0.f,1.f):0.f;
    return out;
}

inline bool feedbackAllowed(bool enabled,bool running,bool focused,bool hasController,bool eligibleMode) {
    return enabled&&running&&focused&&hasController&&eligibleMode;
}
}
