#pragma once
#include "RaceSim.h"
#include <array>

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
// A held tuck must not cancel a brake request. Resolve the pedals before
// recording so replays contain one unambiguous posture command per tick.
inline float raceThrottle(bool tuck,bool brake,float stickY,float rightTrigger,float leftTrigger){
    if(brake)return -1.f;
    if(leftTrigger>0.f)return -leftTrigger;
    if(tuck)return 1.f;
    return rightTrigger>0.f?rightTrigger:stickY;
}
inline sc::Control raceControl(bool left,bool right,bool tuck,bool brake,bool press,
                               float stickX,float stickY,float rightTrigger,float leftTrigger){
    sc::Control input{};
    if(left||right)input.digital=float(int(right)-int(left));
    else input.analog=padAxis(stickX);
    input.throttle=raceThrottle(tuck,brake,padAxis(stickY),padAxis(rightTrigger),padAxis(leftTrigger));
    input.press=press;
    return input;
}

// Store button transitions between rendered frames and consume them at the
// fixed simulation boundary. Slate callbacks and the consumer run on the game
// thread, so this needs no lock or cross-thread clock assumptions.
struct TimedInput {
    enum Button : uint8_t { Left,Right,Up,W,Down,S,Space,Reset,Start,Pause,Ghost,Ground,Forward,Backward,Camera,Review,SkipJump,SlowMotion,TV,Radio,Count };
    std::array<bool,Count> down{};
    std::array<bool,Count> pressed{};
    std::array<bool,Count> released{};
    float stickX=0,stickY=0,leftTrigger=0,rightTrigger=0;
    void key(Button key,bool value){
        const auto i=size_t(key);
        if(value!=down[i]){down[i]=value;(value?pressed:released)[i]=true;}
    }
    void axis(float& slot,float value){if(std::isfinite(value))slot=std::clamp(value,-1.f,1.f);}
    bool held(Button key)const{return down[size_t(key)];}
    bool hit(Button key)const{return pressed[size_t(key)];}
    bool consume(Button key){auto& value=pressed[size_t(key)];const bool result=value;value=false;return result;}
    void discardButtons(){pressed.fill(false);released.fill(false);}
    void clearEdges(){pressed.fill(false);released.fill(false);}
    void releaseAll(){down.fill(false);pressed.fill(false);released.fill(false);stickX=stickY=leftTrigger=rightTrigger=0;}
    sc::Control sample(bool focused=true){
        if(!focused){releaseAll();return {};}
        const bool left=held(Left);
        const bool right=held(Right);
        const bool tuck=held(Up);
        const bool brake=held(Down);
        const auto input=raceControl(left,right,tuck,brake,held(Space),
            stickX,stickY,rightTrigger,leftTrigger);
        clearEdges();
        return input;
    }
};

// Convert a wall-time event into the first fixed 100 Hz tick at or after it.
inline int64_t timedInputTick(double eventSeconds,double raceStartSeconds){
    if(!std::isfinite(eventSeconds)||!std::isfinite(raceStartSeconds))return 0;
    return std::max<int64_t>(0,int64_t(std::ceil((eventSeconds-raceStartSeconds)*Hz-1.e-9)));
}
}
