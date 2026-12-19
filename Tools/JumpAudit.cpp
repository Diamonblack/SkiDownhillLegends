#include "RaceSim.h"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace alpin;

// Change only the press onset. Continue with the recorded steering, posture
// and brake samples to the same point 50 m beyond the unpressed landing.
struct Trial {
    double flight=0,air=0,landing=0,impact=0,time=0;
    int absorbed=0;
    const char* status="ok";
};
static Trial trial(const std::vector<State>& frames,const std::string& tape,int lift,int lead,double at){
    State run=frames[lift-160];
    Trial result;
    bool tracking=false;
    for(int k=run.tick+1;k<int(frames.size());++k){
        const unsigned key=tape[k+4]-'A';
        if(!valid(key)||(key&Press))return {};
        const bool onSnow=run.grounded;
        const double before=run.x,clock=run.time;
        const bool press=lead>0&&k>lift-lead;
        step(run,key|(press?Press:0u));
        if(run.misses||run.contacts||run.dnf){
            result.status=run.misses?"missed_gate":run.contacts?"crash":"dnf";
            return result;
        }
        if(run.body.pressing){
            if(!onSnow||run.modern.holdTicks<70||run.modern.holdTicks>=100)return {};
            ++result.absorbed;
        }
        if(!result.landing&&onSnow&&!run.grounded&&k>=lift-30&&before<at-50.)tracking=true;
        if(tracking){
            if(run.grounded){
                result.flight=run.body.flightLength;
                result.landing=run.x;
                result.impact=run.modern.landingSpeed;
                tracking=false;
            }else result.air+=Dt;
        }
        if(run.x>=at){
            if(tracking||run.x<=before)return {};
            result.time=clock+(at-before)/(run.x-before)*(run.time-clock);
            return result;
        }
        if(run.done)break;
    }
    return {};
}
int main(int argc,char** argv){
    const bool focused=argc==2;
    if(argc>2)return 2;
    std::ofstream csv;
    if(focused){
        for(const auto& l:Layouts)if(std::string(argv[1])==l.key){
            selectLayout(&l);
            csv.open(std::string("Saved/Test/")+l.key+courseRevision()+"-jumps-sc8.csv");
        }
        if(!csv.is_open())return 2;
    }
    std::ostream& report=focused?csv:std::cout;
    int tests=0,wins=0,shorter=0,invalid=0;
    double gain=0;
    report<<"course,takeoff_m,lead_ticks,press_at_m,absorption_ticks,flight_m,air_seconds,landing_m,impact_mps,checkpoint_m,checkpoint_s,gain_ms,status\n"
             <<std::fixed<<std::setprecision(6);
    for(const Layout& l:Layouts){
        if(focused&&std::string(argv[1])!=l.key)continue;
        selectLayout(&l);
        std::string tape;
        State finish;
        std::vector<State> frames;
        if(!(std::ifstream(std::string("Saved/Test/")+l.key+courseRevision()+(focused?"-cut-sc8.run":"-sc8.run"))>>tape)||
           !tape.starts_with(header({}))||!replay(tape,finish,&frames)||frames.size()+4!=tape.size())return 2;
        for(int i=460;i<int(frames.size());++i){
            if(frames[i].grounded||!frames[i-1].grounded)continue;
            int end=i;
            while(end<int(frames.size())&&!frames[end].grounded)++end;
            if(end>=int(frames.size())||frames[end].body.flightLength<10.f)continue;
            const double at=frames[end].x+50.;
            if(at>=Finish)continue;
            Trial base;
            for(int lead:{0,12,70,80,85,90,100,135,160}){
                const auto t=trial(frames,tape,i,lead,at);
                if(!t.time){
                    if(!lead||lead==12||lead==80||lead==160||std::string(t.status)=="ok")return 3;
                    ++invalid;
                    report<<l.key<<','<<frames[i].x<<','<<lead<<','<<(lead?frames[i-lead].x:0.)<<','<<t.absorbed<<",,,,,"<<at<<",,,"<<t.status<<'\n';
                    continue;
                }
                if(!lead){
                    if(t.flight!=frames[end].body.flightLength||t.landing!=frames[end].x)return 4;
                    base=t;
                    ++tests;
                }
                const double ms=(base.time-t.time)*1000.;
                if((lead==12||lead==160)&&(t.absorbed||ms!=0.||t.flight!=base.flight))return 5;
                if(lead==80){
                    if(!t.absorbed)return 6;
                    if(t.flight<base.flight)++shorter;
                    if(ms>0)++wins;
                    gain+=ms;
                }
                report<<l.key<<','<<frames[i].x<<','<<lead<<','<<(lead?frames[i-lead].x:0.)<<','<<t.absorbed<<','<<t.flight<<','<<t.air
                         <<','<<t.landing<<','<<t.impact<<','<<at<<','<<t.time<<','<<ms<<','<<t.status<<'\n';
            }
        }
    }
    std::cerr<<tests<<" long flights, 0.80 s lead: "<<shorter<<" shorter, "<<wins
             <<" faster, mean gain "<<gain/std::max(1,tests)<<" ms, other invalid variants "<<invalid<<"\n";
    // Consecutive crests and flat landings can favour staying airborne.
    // Require a repeatable advantage across the suite, not a time bonus.
    report.flush();
    return report&&tests>=(focused?1:30)&&shorter*4>=tests*3&&wins*4>=tests*3&&gain>tests*5.?0:1;
}
