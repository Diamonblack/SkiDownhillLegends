#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin::sc {
// Desktop build 54431M. Channels follow the ski menu (turn, edge, glide).
struct Ski {
    int turn, edge, glide;
    bool valid() const {
        return turn>=0 && turn<=100 && edge>=0 && edge<=100 && glide>=0 && glide<=100 && turn+edge+glide<=100;
    }
};
inline constexpr Ski Presets[]={{33,33,34},{70,15,15},{35,50,15},{25,15,60},{25,75,0}};
enum class Weather : int { Sun, Ice, Snow };
struct Tuning {
    float turn[3]{}, grip[3]{}, lateral[3]{}, glide=0;
};
struct Range {
    float lo,hi;
    float at(float x,float divisor=1.f) const {return (1.f-x)*(lo/divisor)+x*(hi/divisor);}
};
// D.Du: ground map nodes at 0,64,128,192,255. Each row has tuck,
// neutral and brake entries. The ice modifier divides endpoints before mixing.
struct Surface {
    float glideExponent,scale,base,turnExponent;
    Range rate[3];
    float edgeExponent;
    Range slide[3],hold[3];
};
inline constexpr Surface Surfaces[]={
    {.65f,.013f,0,1.1f,{{28,160},{37,220},{150,230}},.7f,{{.15f,1.5f},{.25f,2.1f},{.05f,2.1f}},{{.05f,.3f},{0,.6f},{0,.75f}}},
    {.65f,.013f,0,1.1f,{{28,160},{37,220},{150,230}},.7f,{{.3f,3},{.5f,4.2f},{.1f,4.2f}},{{.1f,.6f},{0,1.8f},{0,1.5f}}},
    {.5f,.015f,0,1.1f,{{28,160},{37,220},{150,230}},.5f,{{1,4},{3.1f,6.2f},{1.5f,5}},{{.2f,.6f},{.2f,1.8f},{.2f,1.5f}}},
    {1,.03f,.002f,.8f,{{28,180},{37,240},{150,280}},.4f,{{.6f,4},{2.1f,6.2f},{1.5f,5}},{{.3f,.6f},{0,1.8f},{0,1.5f}}},
    {1,.03f,.015f,.8f,{{28,180},{37,240},{150,280}},.4f,{{.6f,4},{2.1f,6.2f},{1.5f,5}},{{.3f,.6f},{0,1.8f},{0,1.5f}}}
};
struct TuningTable {
    Tuning node[5]{};
    explicit TuningTable(Ski ski,bool extremeIce=false) {
        auto curve=[](int points,float exponent){
            return float(std::pow(double(float(points)/100.f),double(exponent)));
        };
        for(int i=0;i<5;++i){
            const auto& row=Surfaces[i];
            auto& out=node[i];
            const float divisor=extremeIce&&i<3?3.f:1.f;
            out.glide=(1.f-curve(ski.glide,row.glideExponent))*row.scale+row.base;
            const float t=curve(ski.turn,row.turnExponent), e=curve(ski.edge,row.edgeExponent);
            for(int j=0;j<3;++j){
                out.turn[j]=row.rate[j].at(t);
                out.lateral[j]=row.slide[j].at(e,divisor);
                out.grip[j]=row.hold[j].at(e,divisor);
            }
        }
    }
    Tuning sample(Weather weather,float alpha=-1.f,bool extremeIce=false) const {
        if(alpha<0.f)return node[weather==Weather::Ice?1:weather==Weather::Snow?3:2];
        if(extremeIce)alpha=std::max(0.f,alpha-.25f);
        const int value=int(std::min(1.f,alpha)*255.f),i=value/64;
        const float u=float(value-64*i)/(i==3?63.f:64.f);
        auto mix=[u](float a,float b){return u*b+(1.f-u)*a;};
        const auto& a=node[i];const auto& b=node[i+1];
        Tuning out;
        out.glide=mix(a.glide,b.glide);
        for(int j=0;j<3;++j){
            out.turn[j]=mix(a.turn[j],b.turn[j]);
            out.lateral[j]=mix(a.lateral[j],b.lateral[j]);
            out.grip[j]=mix(a.grip[j],b.grip[j]);
        }
        return out;
    }
};
} // namespace alpin::sc
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
