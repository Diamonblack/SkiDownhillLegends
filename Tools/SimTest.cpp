#include "Pilot.h"
#include "ModernChecks.h"
#include "CompetitionChecks.h"
#include "LineChecks.h"
#include "FeedbackChecks.h"
#include "StelvioChecks.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace alpin;
int main(int argc,char** argv){
    const bool focused=argc==3&&std::string(argv[1])=="--physics";
    if(argc>1&&!focused)return 2;
    if(focused){
        for(const auto& layout:Layouts)if(layout.key==std::string(argv[2]))selectLayout(&layout);
        if(!Practice)return 2;
        std::cout<<"Modern focus "<<Practice->key<<", "<<GateCount<<" gates"<<std::endl;
    }
    test::checkModern();
    test::checkCompetition();
    test::checkTimedInput();
    test::checkFeedback();
    if(focused){
        const auto prefix=std::string("Saved/Test/")+Practice->key+courseRevision();
        std::ofstream rates(prefix+"-fps-sc8.csv");
        rates<<"line,fps,hitch_ms,ticks,time_s,gates,misses,crashes,top_kmh,identical_tape\n"<<std::fixed<<std::setprecision(9);
        test::checkLines(rates);
        State reference;
        const test::Pilot driver;
        std::string samples=header(reference);
        std::vector<sc::Control> keys;
        while(!reference.done&&!reference.dnf){
            const auto c=keyboard(driver(reference));
            keys.push_back(c);record(samples,c);step(reference,c);
        }
        assert(reference.done&&reference.next==GateCount&&!reference.contacts&&!reference.misses);
        test::checkFrameGroups(keys,samples,reference,&rates);
        test::checkStelvioLine(samples);
        rates.close();
        std::ofstream file(prefix+"-sc8.run",std::ios::binary);
        file<<samples;file.close();
        return file&&rates?0:3;
    }
    State s;
    const test::Pilot pilot;
    std::string tape=header(s);
    std::vector<sc::Control> inputs;
    std::ofstream csv("Saved/Test/telemetry.csv");
    csv<<"time,x,y,z,kmh,above_snow,grounded,steer,left_z,right_z,passed,misses\n";
    int landings=0; double high=0,dist=0;
    while(!s.done&&!s.dnf){
        unsigned key=pilot(s);tape+=char(65+key);inputs.push_back(keyboard(key));
        bool prev=s.grounded;step(s,key);
        if(!prev&&s.grounded)++landings;
        const auto p=pose(s);
        assert(s.clearance()>=-1e-8);
        for(int i=0;i<2;++i){
            auto a=p.feet[i];double h=height(a.x,a.y);
            assert(a.z>=h-1e-7 && (!s.grounded || std::abs(a.z-h)<1e-8));
            assert(std::abs((p.knees[i]-(a+V{0,0,.135})).len()-.46)<.005);
        }
        high=std::max(high,s.clearance());dist=std::max(dist,std::abs(s.y-center(s.x)));
        if(s.tick%6==0||s.done)csv<<s.time<<','<<s.x<<','<<s.y<<','<<s.z<<','<<s.measuredSpeed()*3.6<<','<<s.clearance()<<','<<s.grounded<<','<<s.steer<<','<<p.feet[0].z<<','<<p.feet[1].z<<','<<s.next<<','<<s.misses<<'\n';
    }
    csv.close(); std::cout<<"Course "<<Course<<" time="<<s.total()<<" gates="<<s.next<<" misses="<<s.misses<<" speed_kmh="<<s.top*3.6<<" jumps="<<s.jumps<<" landings="<<landings<<" max_air_m="<<high<<" max_dev_m="<<dist<<" contacts="<<s.contacts<<std::endl;
    assert(s.done && s.next==GateCount && !s.misses && !s.contacts && landings>=3 && high>0.3);
    test::checkFrameGroups(inputs,tape,s);
    State copy;
    std::vector<State> frames;
    assert(replay(tape,copy,&frames) && copy.time==s.time && copy.y==s.y && frames.size()==size_t(s.tick+1));
    assert(review(frames,frames).sector==-1&&review(frames,{}).sector==-1);
    auto slower=frames;
    const int delayAt=passage(slower,8).frame-1;
    for(auto& f:slower)if(f.tick>=delayAt)f.time+=2.;
    const auto loss=review(slower,frames);
    assert(loss.sector==8&&std::abs(loss.loss-2.)<1e-6&&loss.seekFrame>0&&slower[loss.seekFrame].x<gate(7).x);
    for(int ski:{1,2,3,4,5}){
        State custom(Setup{ski,0,{32,33,35}});
        std::string samples=header(custom);
        inputs.clear();
        while(!custom.done&&!custom.dnf){
            auto control=keyboard(pilot(custom));
            if(ski==5&&custom.tick==460)control={.234f,0,-.418f,false};
            if(ski==5&&custom.tick==465)control=raceControl(false,true,false,false,true,0,0,.62f,0);
            if(ski==5&&custom.tick>=740&&custom.tick<770)
                control=raceControl(false,false,false,false,true,.18f,.15f,.2f,.4f);
            inputs.push_back(control);
            record(samples,control);step(custom,control);
        }
        assert(replay(samples,copy)&&copy.ski==ski&&copy.time==custom.time&&copy.y==custom.y&&copy.time!=s.time);
        if(ski==5)test::checkFrameGroups(inputs,samples,custom);
        std::ofstream("Saved/Test/setup"+std::to_string(ski)+"-sc8.run",std::ios::binary)<<samples;
    }
    assert(!replay(tape+"A",copy) && !replay(tape.substr(0,tape.size()-1),copy) && !replay("D",copy));
    State b,c;
    for(int i=0;i<900;i++){step(b,Brake);step(c,Tuck);}
    assert(b.speed<c.speed && b.x<c.x);
    // Tiny map with distinct corner pixels: PNG rows run opposite to Unity v.
    const uint8_t testPixels[]={255,64,128,0};
    const sc::FeatureMap testMap{testPixels,2,2,0,0,2,2,true,true};
    assert(testMap.read(0,0)==64.f/255.f&&testMap.read(1,0)==1.f&&testMap.read(2,0)<0.f);
    assert(testMap.crash(0,0)&&!testMap.crash(1,0));
    CourseMaps maps{};maps.ground[0]=testMap;
    selectLayout(nullptr,&maps);
    State mapped;step(mapped,Tuck);
    assert(mapped.tuning.glide==sc::TuningTable(sc::Presets[0]).node[1].glide);
    selectLayout(nullptr);
    State wall;
    while(!wall.contacts&&!wall.dnf)step(wall,Right);
    assert(wall.contacts==1&&wall.crashed&&wall.resetIn==2.2f);
    while(wall.crashed&&!wall.dnf)step(wall,0);
    assert(!wall.dnf&&wall.speed==10.&&wall.y==center(wall.x));
    State held,normal;
    for(int i=1;i<=110;++i){
        step(held,Press|Right);step(normal,0);
        if(i==1)assert(held.grounded&&held.x==normal.x&&held.body.posture==.5f);
        assert(!held.body.pressing&&held.body.pressTime==0.f);
    }
    assert(held.body.position.x==normal.body.position.x&&held.body.position.z==normal.body.position.z);
    State straight,turn;
    for(int i=0;i<300;++i){step(straight,Brake);step(turn,Tuck|Right);}
    assert(straight.x==turn.x&&straight.y==turn.y);
    step(straight,Brake);step(turn,Tuck|Right);
    assert(straight.body.spin.y!=turn.body.spin.y);
    for(int i=-20;i<=20;++i){
        State nearGate;
        const Gate first=gate(0);
        const double x=first.x-.01,y=first.y+first.half+i*.01;
        nearGate.x=x;nearGate.y=y;nearGate.z=height(x,y);
        nearGate.body.position={float(y),float(nearGate.z+.5),float(x)};
        step(nearGate,0);
        const bool missed=double(float(y))-first.y>first.half;
        assert(nearGate.next==int(!missed)&&nearGate.lastMiss==missed);
        if(missed){
            assert(nearGate.resetIn>0&&nearGate.misses==1);
            while(nearGate.resetIn>0&&!nearGate.dnf)step(nearGate,0);
            assert(nearGate.next==0&&nearGate.x<first.x&&nearGate.speed==10.);
        }
    }
    assert(!replay("SC6"+tape.substr(3),copy));
    assert(!replay("SC850100100000A",copy)&&!replay("SC800x7fc0000000000000",copy));
    assert(!replay("SC800x",copy)&&!replay("0"+tape.substr(5),copy));
    std::ofstream file("Saved/Test/reference-sc8.run",std::ios::binary);file<<tape;
    std::cout<<"PASS replay, custom and analog inputs, missed gate and crash returns, braking, press window, grounded skis, legs\n";
    return 0;
}
