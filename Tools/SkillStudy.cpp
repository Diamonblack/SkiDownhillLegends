// Reproducible, offline experiments. No game settings, personal records or
// replay files are read or written. Only the active Modern course is selected.
#include "LineChecks.h"
#include <stdexcept>

namespace {
using namespace alpin;
using Frames=std::vector<State>;

// Use the original solver's exact drag update in isolation. For comparison,
// measure the net loss of mechanical energy, including landing and integrator
// effects. The residual is not a measurement of pure ski/snow friction.
void energy(std::ostream& out,const char* name,const Frames& frames){
    constexpr int start=3*Hz;
    const auto mechanical=[](const State& s){
        return sc::ModernSki::Gravity*double(s.body.position.y)+.5*sq(s.measuredSpeed());
    };
    double air=0,limit=0,ground=0;
    for(size_t i=start+1;i<frames.size();++i){
        const auto& a=frames[i-1];
        const auto& b=frames[i];
        auto solver=a.modern;
        auto body=a.body;
        solver.legExtension=b.modern.legExtension;
        body.posture=b.body.posture;
        const auto v=body.velocity(),after=solver.airResistance(body,v);
        assert(solver.airDrag==b.modern.airDrag);
        const double dt=b.time-a.time;
        air+=.5*(sq(v.length())-sq(after.length()))*dt/Dt;
        if(a.grounded){
            ground+=dt;
            if(b.modern.edgeUse>=.95f)limit+=dt;
        }
    }
    const auto& last=frames.back();
    const auto& prior=frames[frames.size()-2];
    const auto end=std::lerp(mechanical(prior),mechanical(last),(last.time-prior.time)/Dt);
    const double loss=mechanical(frames[start])-end;
    assert(air>0&&loss>air&&ground>0);
    out<<name<<','<<last.time<<','<<air<<','<<loss<<','<<100*air/loss<<','<<100*limit/ground<<'\n';
}

struct Segment {
    bool valid=false;
    double first=0,exit=0,speed=0,slide=0;
};
// Sensitivity test only. Could a faster recovery of grip before the torso
// opens make a short release worth learning? Keep both endpoint grips,
// steering rate, posture and air drag laws unchanged. No production hooks.
void earlyGrip(State& s,sc::Control c,const sc::Tuning& original){
    auto solver=s.modern;
    auto body=s.body;
    solver.controls(body,c);
    s.tuning=original;
    const float u=2.f*solver.edgePosture(body);
    if(u>0&&u<1){
        const float grip=sc::ModernSki::blend(original.grip,.5f*u*(2.f-u));
        s.tuning.grip[0]=s.tuning.grip[1]=grip;
    }
}
// Start on the same 100 ms decision boundary as the base pilot. Steering
// policy stays identical, but can respond to the changed trajectory.
Segment segment(State s,const test::Pilot& pilot,int gateIndex,int duration,bool early=false){
    const auto original=s.tuning;
    const int releaseEnd=s.tick+duration;
    Segment result;
    sc::Control c;
    while(!s.dnf&&!s.done&&s.next<=gateIndex+2){
        if(s.tick%10==0)c=keyboard(pilot(s));
        c.throttle=s.tick<releaseEnd?0.f:1.f;
        const int before=s.next;
        const double x=s.x,time=s.time,speed=s.measuredSpeed();
        if(early)earlyGrip(s,c,original);
        step(s,c);
        if(s.misses||s.contacts||s.dnf)return result;
        double fraction=1;
        if(s.next!=before){
            const double f=(gate(before).x-x)/(s.x-x);
            assert(f>=0&&f<=1);
            if(before==gateIndex)result.first=time+f*Dt;
            if(before==gateIndex+2){
                result.valid=true;
                result.exit=time+f*Dt;
                result.speed=std::lerp(speed,s.measuredSpeed(),f);
                fraction=f;
            }
        }
        result.slide+=fraction*Dt*std::abs(s.body.slip);
    }
    return result;
}

double crossing(const Frames& frames,int index){
    const auto end=std::lower_bound(frames.begin(),frames.end(),index+1,[](const State& s,int n){return s.next<n;});
    assert(end!=frames.end()&&end!=frames.begin());
    const auto& start=*(end-1);
    return start.time+Dt*(gate(index).x-start.x)/(end->x-start.x);
}
struct Choice { int gate=-1,start=0,width=0; double gain=0; };
Choice posture(std::ostream& out,const char* name,const Frames& frames,const test::Pilot& pilot){
    Choice best;
    for(int g=0;g+2<GateCount;++g){
        const double first=crossing(frames,g),end=crossing(frames,g+2);
        for(int lead:{30,60,90,120}){
            const int tick=int(std::floor((first*Hz-lead)/10.))*10;
            if(tick<3*Hz||!frames[tick].grounded)continue;
            const auto base=segment(frames[tick],pilot,g,0);
            assert(base.valid&&base.first==first&&base.exit==end);
            const auto check=segment(frames[tick],pilot,g,0,true);
            assert(check.valid&&check.exit==end&&check.speed==base.speed);
            for(int duration:{10,20,40,60})for(bool early:{false,true}){
                const auto trial=segment(frames[tick],pilot,g,duration,early);
                out<<name<<','<<(early?"early_grip":"sc8")<<','<<g+1<<','<<g+3<<','<<tick<<','<<(first-tick*Dt)*1000<<','<<duration*10<<',';
                if(!trial.valid){out<<"invalid,,,,\n";continue;}
                if(!early&&base.exit-trial.exit>best.gain)
                    best={g,tick,duration,base.exit-trial.exit};
                out<<"ok,"<<1000*(base.first-trial.first)<<','<<1000*(base.exit-trial.exit)
                   <<','<<3.6*(trial.speed-base.speed)<<','<<base.slide-trial.slide<<'\n';
            }
        }
    }
    return best;
}

// Follow the largest local gain on the direct line to the finish. Deliberately
// vary timing off the 100 ms steering grid. Hold steering until the scheduled
// decision boundary. Only change the tuck request in between.
void robustness(std::ostream& out,const Frames& frames,const test::Pilot& pilot,const Choice& best){
    if(best.gate<0)return;
    const double baseExit=crossing(frames,best.gate+2);
    const int first=std::max(3*Hz,best.start-10);
    for(int delta=-10;delta<=10;++delta)for(int dw:{-2,0,2}){
        const int start=best.start+delta,width=best.width+dw;
        if(start<first)continue;
        State s=frames[first];
        sc::Control c;
        double exit=0;
        while(!s.done&&!s.dnf&&!s.misses&&!s.contacts){
            if(s.tick%10==0)c=keyboard(pilot(s));
            c.throttle=(s.tick>=start&&s.tick<start+width)?0.f:1.f;
            const double x=s.x,time=s.time;
            const int before=s.next;
            step(s,c);
            if(s.next!=before&&before==best.gate+2)
                exit=time+Dt*(gate(before).x-x)/(s.x-x);
        }
        out<<best.gate+1<<','<<best.gate+3<<','<<start<<','<<10*delta<<','<<10*width<<',';
        if(!s.done||s.contacts||s.misses||!exit){out<<"invalid,,,\n";continue;}
        if(!delta&&!dw)assert(baseExit-exit==best.gain);
        out<<"ok,"<<1000*(baseExit-exit)<<','<<s.time<<','<<1000*(frames.back().time-s.time)<<'\n';
    }
}

// A single steering pulse with press and release halfway between whole
// milliseconds. Compare the old frame poll with the production SC8 queue.
// No assumed hardware latency. Frames with no due tick still deliver events.
void sampling(std::ostream& out){
    static_assert(Hz==100);
    for(int width:{10,30,100})for(int fps:{60,144,240}){
        int dropped=0,shifted=0,resized=0,changed=0,worst=0,queueErrors=0;
        // Model the wait to the render frame that runs the first affected
        // tick. This excludes hardware polling, rendering and display latency.
        std::vector<double> waitMs;
        for(int phase=0;phase<1000;++phase){
            const int on=phase*1000+500,off=on+width*1000;
            const int stamps[]={on,off};
            int delivered=0;
            TimedInput queue;
            bool mismatch=false;
            int tick=0,count=0,first=0,queued=0,firstQueued=0;
            double carry=0,wait=0;
            for(int frame=1;frame<=fps*2;++frame){
                const double now=double(frame)/fps;
                while(delivered<2&&stamps[delivered]*fps<=frame*1000000){
                    queue.push(stamps[delivered]*1.e-6,TimedInput::D,delivered?0.f:1.f);
                    ++delivered;
                }
                const bool polled=delivered==1;
                const int due=raceSteps(1.f/fps,wait,carry);
                for(int i=0;i<due;++i){
                    ++tick;
                    if(polled){++count;if(!first)first=tick;}
                    const bool held=queue.sampleThrough(stepBoundary(now,carry,due,i)).digital>0;
                    const bool ideal=on*Hz<=tick*1000000&&tick*1000000<off*Hz;
                    if(held){
                        ++queued;
                        if(!firstQueued){
                            firstQueued=tick;
                            waitMs.push_back((now-on*1.e-6)*1000.);
                        }
                    }
                    mismatch|=held!=ideal;
                }
            }
            assert(tick==2*Hz&&queued==width/10&&firstQueued==phase/10+1);
            queueErrors+=mismatch;
            dropped+=count==0;
            shifted+=count&&first!=firstQueued;
            resized+=count!=queued;
            changed+=count!=queued||first!=firstQueued;
            if(count)worst=std::max(worst,std::abs(first-firstQueued));
        }
        assert(queueErrors==0&&waitMs.size()==1000);
        std::sort(waitMs.begin(),waitMs.end());
        assert(waitMs.front()>=0.&&waitMs.back()<=1000./fps+1000./Hz);
        out<<fps<<','<<width<<",1000,"<<dropped<<','<<shifted<<','<<resized<<','<<changed<<','<<worst<<','<<queueErrors
           <<','<<.5*(waitMs[499]+waitMs[500])<<','<<waitMs[949]<<'\n';
    }
}
}

int main(int argc,char** argv){
    using namespace alpin;
    if(argc!=2)return 2;
    for(const auto& layout:Layouts)if(std::string(argv[1])==layout.key)selectLayout(&layout);
    if(!Practice||Original)return 2;
    const std::string base=std::string("Saved/Test/")+Practice->key+courseRevision()+"-study-";
    std::ofstream work(base+"energy-sc8.csv"),trials(base+"tuck-sc8.csv"),pulses(base+"input-sc8.csv");
    std::ofstream follow(base+"timing-sc8.csv");
    work<<std::fixed<<std::setprecision(9)<<"line,time_s,air_J_kg,net_loss_J_kg,air_share_pct,near_limit_ground_pct\n";
    follow<<std::fixed<<std::setprecision(9)<<"gate,exit_gate,start_tick,offset_ms,open_ms,status,exit_gain_ms,time_s,finish_gain_ms\n";
    trials<<std::fixed<<std::setprecision(6)<<"line,model,gate,exit_gate,start_tick,lead_ms,open_ms,status,gate_gain_ms,exit_gain_ms,exit_speed_gain_kmh,drift_saved_m\n";
    pulses<<"fps,width_ms,phases,missed,shifted_when_seen,length_changed,any_difference,max_onset_error_ticks_when_seen,queue_differences,simulated_frame_wait_median_ms,simulated_frame_wait_p95_ms\n";
    auto measure=[&](const char* name,double preview,double weight,const std::vector<double>& marks){
        const auto run=test::runLine(preview,weight,marks);
        State s;
        Frames frames;
        if(!replay(run.tape,s,&frames)||s.misses||s.contacts||s.time!=run.finish.time)
            throw std::runtime_error(std::string("Invalid baseline: ")+name);
        energy(work,name,frames);
        if(marks.empty()){
            const test::Pilot pilot{preview,.13,.3,34.,weight};
            const auto best=posture(trials,name,frames,pilot);
            if(weight==0.)robustness(follow,frames,pilot,best);
        }
        return run.marks;
    };
    measure("late",.65,1.,{});
    measure("centre",.85,1.,{});
    const auto marks=measure("cut",.85,0.,{});
    if(marks.empty())return 3;
    measure("cut_press",.85,0.,marks);
    sampling(pulses);
    work.close();trials.close();pulses.close();follow.close();
    std::cout<<base<<"{energy,tuck,input,timing}-sc8.csv\n";
    return work&&trials&&pulses&&follow?0:4;
}
