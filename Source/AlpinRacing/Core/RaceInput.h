#pragma once
#include "RaceSim.h"

namespace alpin {
// Only the fraction of a rendered frame after the countdown belongs to
// the race. Keep every elapsed tick, including the ones in a slow frame.
inline int raceSteps(double seconds,double& countdown,double& carry){
    if(!(seconds>0.)||!std::isfinite(seconds))return 0;
    const double waiting=std::min(seconds,countdown);
    countdown-=waiting;
    carry+=seconds-waiting;
    // Tolerate rounding of Unreal's single-precision frame duration.
    const int steps=int(std::min(double(MaxSteps),std::floor((carry+1.e-7)*Hz)));
    carry-=steps*Dt;
    return steps;
}

// A released stick is always zero, independent of the preceding samples.
// Rescale the range outside the dead zone without losing full lock.
inline float padAxis(float value){
    constexpr float dead=.05f;
    if(!std::isfinite(value)||std::abs(value)<=dead)return 0.f;
    return std::copysign((std::min(std::abs(value),1.f)-dead)/(1.f-dead),value);
}
inline sc::Control raceControl(bool left,bool right,bool tuck,bool brake,bool press,
                               float stickX,float stickY,float triggers){
    const float pedal=padAxis(triggers);
    sc::Control input{};
    if(left||right)input.digital=float(int(right)-int(left));
    else input.analog=padAxis(stickX);
    if(tuck||brake)input.throttle=float(int(tuck)-int(brake));
    else input.throttle=pedal!=0.f?pedal:padAxis(stickY);
    input.press=press;
    return input;
}
}
