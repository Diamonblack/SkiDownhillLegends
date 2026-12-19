#pragma once
#include "RaceSim.h"

// All TV measurements are read-only, indexed by simulation tick. No wall
// clock or render-frame history, including after a replay seek or a return.
namespace alpin::tv {
using Run=std::vector<State>;
inline double start(){return Original?Original->start:0.;}
inline double fraction(double at){return clamp((at-start())/(Finish-start()),0.,1.);}
inline int splitCount(){return Original?int(Original->splits.size()):5;}
inline double splitAt(int i){
    if(Original)return Original->splits[i];
    return i==splitCount()-1?Finish:gate((i+1)*GateCount/splitCount()-1).x;
}
struct Reading {int index=-1; double time=0,speed=0;};
inline Reading sample(const Run& run,double at){
    if(run.empty()||at<start())return {};
    if(at>=Finish&&run.back().done)return {int(run.size())-1,run.back().total(),run.back().measuredSpeed()};
    const auto it=std::lower_bound(run.begin(),run.end(),at,[](const State& s,double d){return s.progress<d;});
    if(it==run.end())return {};
    const int n=int(it-run.begin());
    if(n==0)return {n,it->total(),it->measuredSpeed()};
    // First crossing. During a reset, progress can plateau for many ticks.
    const auto& a=run[n-1];
    const double t=clamp((at-a.distance())/std::max(.000001,it->distance()-a.distance()),0.,1.);
    return {n,a.total()+t*(it->total()-a.total()),a.measuredSpeed()+t*(it->measuredSpeed()-a.measuredSpeed())};
}
struct Split {int number=0; double time=0,delta=0,sector=0; bool duel=false;};
inline Split split(const Run& run,const Run& rival,const State& s,int i){
    if(splitAt(i)>s.progress||(!s.done&&i+1==splitCount()))return {};
    auto timed=[](const Run& frames,int part){
        if(Original)return sample(frames,splitAt(part));
        const auto p=passage(frames,part+1==splitCount()?GateCount:(part+1)*GateCount/splitCount()-1);
        return Reading{p.frame,p.time,p.speed};
    };
    const auto a=timed(run,i),b=timed(rival,i);
    if(a.index<0||a.index>s.tick)return {};
    const double d=a.time-b.time;
    const double previous=i?timed(run,i-1).time-timed(rival,i-1).time:0.;
    return {i+1,a.time,d,d-previous,b.index>=0};
}
inline Split lastSplit(const Run& run,const Run& rival,const State& s){
    for(int i=splitCount()-1;i>=0;--i){
        auto r=split(run,rival,s,i);
        if(r.number)return r;
    }
    return {};
}
struct Jump {int first=-1,last=-1; double length=0,air=0,height=0;};
inline Jump flight(const Run& run,int end){
    if(end<0||end>=int(run.size())||run[end].grounded||run[end].crashed)return {};
    Jump j;
    j.last=end;j.first=end;
    while(j.first>0&&!run[j.first-1].grounded&&!run[j.first-1].crashed)--j.first;
    j.air=run[end].air;
    j.length=run[end].body.flightLength;
    for(int i=j.first;i<=end;++i)j.height=std::max(j.height,run[i].clearance());
    return j;
}
inline Jump recentJump(const Run& run,int tick){
    if(tick<0||tick>=int(run.size())||run[tick].crashed)return {};
    for(int i=tick;i>=std::max(0,tick-3*Hz);--i){
        if(run[i].grounded||run[i].crashed)continue;
        auto j=flight(run,i);
        if(i<tick&&run[i+1].grounded&&!run[i+1].crashed)j.length=run[i+1].body.flightLength;
        if(j.length>=10.||(j.air>=.18&&i==tick))return j;
        i=j.first;
    }
    return {};
}
inline Jump matchingJump(const Run& run,double at){
    // Match the take-off by course position, never by ordinal or wall time.
    const int n=sample(run,at).index;
    if(n<0)return {};
    Jump best;
    double near=18.;
    for(int i=std::max(1,n-Hz*2);i<std::min(int(run.size()),n+Hz*2);++i){
        if(!run[i-1].grounded||run[i].grounded||run[i].crashed)continue;
        const double gap=std::abs(run[i].distance()-at);
        if(gap>=near)continue;
        int e=i;
        while(e+1<int(run.size())&&!run[e+1].grounded&&!run[e+1].crashed)++e;
        auto j=flight(run,e);
        if(e+1<int(run.size())&&run[e+1].grounded)j.length=run[e+1].body.flightLength;
        if(j.length>=10.){best=j;near=gap;}
        i=e;
    }
    return best;
}
struct Loads {bool valid=false;double accel=0,g=0;};
inline Loads loads(const Run& run,int tick){
    const int from=std::max(0,tick-Hz/5);
    if(tick<=from||tick>=int(run.size()))return {};
    const auto& s=run[tick];const auto& a=run[from];
    for(int i=from;i<=tick;++i)
        if(run[i].crashed||run[i].resetIn>0|| (i>from&&run[i].distance()+1.<run[i-1].distance()))return {};
    const double dt=(tick-from)*Dt;
    const auto acc=(s.body.velocity()-a.body.velocity())*float(1./dt)+sc::Up*9.80665f;
    return {true,(s.measuredSpeed()-a.measuredSpeed())/dt,acc.length()/9.80665};
}
} // namespace alpin::tv
