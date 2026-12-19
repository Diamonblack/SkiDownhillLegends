#pragma once
#include "RaceTV.h"
#include <cassert>
#include <fstream>
#include <iomanip>

namespace alpin::test {
inline void checkReview(const std::string& prefix,const std::string& late,const std::string& fast){
    tv::Run a,b;
    State finish;
    assert(!replay("SC7"+fast.substr(3),finish));
    assert(replay(late,finish,&a)&&replay(fast,finish,&b));
    assert(review(a,a).sector<0&&review(a,{}).sector<0&&reviewSection(a,b,GateCount+1).sector<0);
    std::ofstream csv(prefix+"-turns-sc8.csv");
    csv<<"gate,x_m,late_s,fast_s,late_kmh,fast_kmh,late_loss_ms,through,through_loss_ms,fast_pressure_g,fast_drift_mps,fast_radius_m\n"
       <<std::fixed<<std::setprecision(6);
    double sum=0;
    for(int i=0;i<=GateCount;++i){
        const auto window=reviewSection(a,b,i),other=reviewSection(b,a,i);
        const auto slow=passage(a,i),quick=passage(b,i);
        assert(window.sector==i&&window.through==std::min(i+2,GateCount)&&!window.reset);
        assert(window.loss==-other.loss&&window.throughLoss==-other.throughLoss);
        assert(window.exitSpeed==other.rivalExitSpeed&&window.rivalGateSpeed==quick.speed);
        assert(window.seekFrame>=0&&window.seekFrame<slow.frame);
        sum+=window.loss;
        const auto& s=b[quick.frame];
        if(i<GateCount){
            const auto& prev=b[quick.frame-1];
            assert(prev.next==i&&s.next==i+1&&quick.time>prev.time&&quick.time<=s.time);
            assert(std::abs(quick.time-tv::sample(b,gate(i).x).time)<1e-8);
            assert(std::abs(s.lastGateOffset)<=gate(i).half);
        }
        csv<<i+1<<','<<(i==GateCount?Finish:gate(i).x)<<','<<slow.time<<','<<quick.time
           <<','<<slow.speed*3.6<<','<<quick.speed*3.6<<','<<window.loss*1000<<','<<window.through+1
           <<','<<window.throughLoss*1000<<','<<s.modern.pressure<<','<<s.body.slip<<',';
        // Horizontal radius from the change of velocity direction over 0.4 s.
        // Leave straight glides, takeoffs and landings blank.
        if(quick.frame>20&&quick.frame+20<int(b.size())){
            const auto& l=b[quick.frame-20];
            const auto& r=b[quick.frame+20];
            const auto u=l.body.velocity(),v=r.body.velocity();
            const double yaw=std::abs(std::atan2(u.x*v.z-u.z*v.x,u.x*v.x+u.z*v.z));
            if(yaw>.001&&l.grounded&&r.grounded&&l.flights==r.flights)
                csv<<.2*(l.speed+r.speed)/yaw;
        }
        csv<<'\n';
    }
    csv.close();assert(csv);
    assert(std::abs(sum-(a.back().time-b.back().time))<1e-8);
    for(int part=0;part<tv::splitCount();++part){
        const auto split=tv::split(a,b,a.back(),part);
        assert(split.duel&&split.number==part+1);
        assert(std::abs(split.time-tv::sample(a,tv::splitAt(part)).time)<1e-8);
    }
    // A false first crossing must not become the sector time. Reuse an
    // earlier sample as a failed attempt with unchanged accepted-gate count.
    const int splitGate=GateCount/tv::splitCount()-1;
    const auto accepted=passage(a,splitGate);
    const int failed=accepted.frame-5;
    assert(failed>0&&a[failed].next==splitGate);
    a[failed].x=gate(splitGate).x+.1;
    for(size_t i=failed;i<a.size();++i){
        ++a[i].misses;
        a[i].progress=std::max(a[i].progress,a[failed].x);
    }
    assert(!tv::split(a,b,a[failed],0).number);
    assert(tv::split(a,b,a.back(),0).time==accepted.time);
    assert(reviewSection(a,b,splitGate).reset);
    std::cout<<"PASS SC8 isolation, interpolated accepted gates, two following gates and finish\n";
}
}
