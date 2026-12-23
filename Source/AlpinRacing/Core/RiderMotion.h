#pragma once
#include "RaceSim.h"

namespace alpin {
// All channels are sampled from the 100 Hz race tape, including when seeking.
// Signed quantities are positive towards the skier's right.
struct RiderMotion {
    double edge=0.,reach=0.,support=0.,look=0.,push=0.;
    double stride=0.,plant=0.,carry=0.;
    double rise=0.,retract=0.;
    double flight=0.,prepare=0.,landing=0.,absorb=0.;
    double airborne() const;
    double tuck(double posture) const {return posture*(1.-.88*rise);}
    double outside(double side) const {return std::max(0.,-side*reach);}
    double inside(double side) const {return std::max(0.,side*reach);}
};

namespace rider {
inline double ease(double t){
    t=clamp(t,0.,1.);
    return t*t*(3.-2.*t);
}
inline double effort(const State& s){
    // Use the physical lean and the load carried by the edge. A steering
    // input alone cannot throw the skier across the skis while airborne.
    return s.done?s.steer:.82*s.steer+.18*s.modern.edgeLoad;
}
inline double gaze(const State& s){
    const double arc=s.steer*10.;
    if(s.next<0||s.next>=GateCount||s.done)return arc;
    const double forward=std::cos(s.yaw),right=std::sin(s.yaw);
    auto sight=[&](int index){
        if(index>=GateCount)return arc;
        const auto g=gate(index);
        const double x=g.x-s.x,y=g.y-s.y;
        const double ahead=x*forward+y*right;
        const double bearing=std::atan2(y*forward-x*right,ahead)*180./Pi;
        return std::lerp(arc,clamp(bearing,-19.,19.),.76*ease((112.-ahead)/55.));
    };
    // Finish transferring the gaze before passing the gate. At the index
    // change the new target is already being tracked, even on a wide line.
    const auto g=gate(s.next);
    const double ahead=(g.x-s.x)*forward+(g.y-s.y)*right;
    return std::lerp(sight(s.next+1),sight(s.next),ease((ahead-7.)/21.));
}
inline RiderMotion sample(const State& s,const std::vector<State>& history){
    RiderMotion m;
    const bool tape=s.tick>0 && size_t(s.tick)<history.size() && history[s.tick].tick==s.tick;
    const auto past=[&](int ago)->const State&{
        return tape && ago>0 && !s.done ? history[std::max(0,s.tick-ago)] : s;
    };
    // Skis tip first. The arms stay open through the release instead of
    // snapping shut on the frame where lean goes through zero.
    constexpr int legs=15,arms=25;
    double load=0.,balance=0.,hands=0.;
    for(int i=0;i<arms;++i){
        const auto& a=past(i);
        const double turn=effort(a);
        if(i<legs)load+=turn*(legs-i);
        // Filter the resolved arm opening. Filtering lean before a steep
        // response curve made the hands whip inward during fast releases.
        // Preserve the full weight transfer. In the tuck, a shallow arc
        // does not require opening the arms or lifting the chest.
        const double normal=ease((std::abs(turn)-.15)/.41);
        const double racing=ease((std::abs(turn)-.39)/.27);
        balance+=std::copysign(normal,turn);
        hands+=std::copysign(std::lerp(normal,racing,a.tuck),turn);
        m.support+=a.modern.pressure;

        // A ground press briefly unloads the legs before folding back
        // into the tuck. Only the first pulse of a held button counts.
        // Fade short taps using tape history, including on direct seeks.
        if(i<12 && a.grounded && a.modern.holdTicks>0 && a.modern.holdTicks<60){
            const int held=a.modern.holdTicks;
            if(held<=a.tick && past(i+held-1).grounded){
                const double up=ease(held/33.)*(1.-ease((held-33.)/24.));
                m.rise=std::max(m.rise,up*(1.-ease(i/12.)));
            }
        }
        // Only actual stroke from the physical crest window can pull
        // skis up. A late press in mid-air cannot manufacture compression.
        if(i<8)m.retract+=a.modern.flexion/8.;
    }
    load/=legs*(legs+1)*.5;
    balance/=arms;
    m.support=clamp(m.support/arms-1.,-.7,.8);
    m.edge=std::tanh(1.95*load);
    m.carry=balance*(1.-s.brake);
    m.reach=hands/arms*(1.-s.brake);
    m.rise*=(1.-s.brake);
    m.look=gaze(s);
    const double t=s.tick*Dt;
    // Two alternating pushes off the start ramp. Release the trailing
    // ski before setting the other one out. Steering and braking take over
    // immediately on an early turn. These channels never drive the solver.
    if(t<1.53 && !s.done && !s.crashed){
        const double launch=(1.-ease(std::abs(s.steer)/.25))*(1.-s.brake);
        const auto stroke=[&](double begin,double peak,double end){
            return ease((t-begin)/(peak-begin))*(1.-ease((t-peak)/(end-peak)));
        };
        m.stride=launch*(stroke(.05,.38,.77)-.90*stroke(.73,1.08,1.53));
        m.push=launch*(stroke(0.,.34,.71)+.84*stroke(.67,1.01,1.41));
        m.plant=launch*(stroke(0.,.13,.37)+.84*stroke(.56,.78,1.07));
    }

    // Reconstruct the contact frame even if the replay starts mid-recovery.
    // The impact channel decays with strength, so it is not an animation clock.
    constexpr int recovery=48;
    int age=0;
    if(s.grounded && tape && s.flights>0){
        while(age<recovery && age<s.tick && past(age+1).grounded)++age;
    }
    if(!s.grounded){
        m.flight=s.air;
        if(s.body.landingPredicted)m.prepare=ease(1.-s.body.landingTime/.22);
    }else if(age<recovery && age<s.tick && !past(age+1).grounded){
        const auto& air=past(age+1);
        m.flight=air.air;
        m.prepare=air.body.landingPredicted?ease(1.-air.body.landingTime/.22):0.;
        m.landing=double(age)/recovery;
        m.absorb=clamp(past(age).modern.landingSpeed/6.,0.,1.)*
            ease(age/10.)*(1.-ease((age-10.)/33.));
    }
    return m;
}
} // namespace rider
inline double RiderMotion::airborne() const {
    return rider::ease(flight/.18)*(1.-rider::ease(landing));
}
} // namespace alpin
