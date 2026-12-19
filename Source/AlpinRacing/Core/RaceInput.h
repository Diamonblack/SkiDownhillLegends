#pragma once
#include "RaceSim.h"
#include <array>
#include <deque>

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

// Slate gives each event a monotonic creation timestamp. Keep aliases as
// distinct keys so releasing an arrow cannot cancel a still-held WASD key.
struct TimedInput {
    enum Channel : uint8_t { Left,Right,Up,Down,A,D,W,S,Space,PadPress,StickX,StickY,RT,LT,Count };
    struct Event {double time; Channel channel; float value;};
    std::array<float,Count> held{};
    std::deque<Event> pending;
    void push(double seconds,Channel channel,float value){
        if(!std::isfinite(seconds)||!std::isfinite(value)||channel>=Count)return;
        Event event{seconds,channel,std::clamp(value,-1.f,1.f)};
        if(pending.empty()||seconds>=pending.back().time)pending.push_back(event);
        else pending.insert(std::upper_bound(pending.begin(),pending.end(),seconds,
            [](double at,const Event& e){return at<e.time;}),event);
    }
    void releaseAll(){pending.clear();held.fill(0.f);}
    void sync(){
        for(const Event& e:pending)held[e.channel]=e.value;
        pending.clear();
    }
    sc::Control sampleThrough(double stepEnd){
        while(!pending.empty()&&pending.front().time<=stepEnd+1.e-9){
            const auto& e=pending.front();
            held[e.channel]=e.value;
            pending.pop_front();
        }
        return raceControl(held[Left]||held[A],held[Right]||held[D],held[Up]||held[W],
                           held[Down]||held[S],held[Space]||held[PadPress],
                           held[StickX],held[StickY],held[RT],held[LT]);
    }
};
// End of step i in the same clock as the events. Subtract the fractional
// remainder so a frame containing several ticks cannot backdate input.
inline double stepBoundary(double frameEnd,double carry,int due,int i){
    return frameEnd-carry-(due-1-i)*Dt;
}
}
