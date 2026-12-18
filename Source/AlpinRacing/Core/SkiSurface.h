#pragma once
#include "SkiTuning.h"
#include <span>

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin::sc {
// View over the alpha channel in the exported PNG's top-to-bottom order.
// The caller supplies the original posMap0 world bounds, not normalized
// progress on an unrelated piste. No allocation, image conversion or clamping.
struct FeatureMap {
    std::span<const uint8_t> alpha;
    int width=0,height=0;
    float minX=0,minZ=0,maxX=0,maxZ=0;
    bool flipX=true,flipZ=true;
    float read(float x,float z,bool smooth=true)const{
        if(width<=0||height<=0||alpha.size()!=size_t(width)*size_t(height)||
           !(x>=minX&&x<maxX&&z>=minZ&&z<maxZ))return -1.f;
        float u=(x-minX)/(maxX-minX)*width;
        float v=(z-minZ)/(maxZ-minZ)*height;
        if(flipX)u=std::abs(u-(width-1));
        if(flipZ)v=std::abs(v-(height-1));
        const int i=int(u),j=int(v);
        if(i>=width||j>=height)return -1.f;
        auto at=[&](int a,int b){return float(alpha[size_t(height-1-b)*width+a])/255.f;};
        const float a=at(i,j);
        if(!smooth)return a;
        const float b=i+1<width?at(i+1,j):a;
        const float c=j+1<height?at(i,j+1):a;
        // The original uses the upper-right neighbour here even at the last column.
        const float d=i+1<width&&j+1<height?at(i+1,j+1):b;
        const float dx=u-i,dz=v-j;
        return (1.f-dz)*((1.f-dx)*a+dx*b)+dz*((1.f-dx)*c+dx*d);
    }
    bool crash(float x,float z)const{return !alpha.empty()&&read(x,z,false)<1.f;}
};
struct SurfaceModel {
    TuningTable table;
    Weather weather;
    bool extreme;
    SurfaceModel(Ski ski,Weather w,bool ice):table(ski,ice),weather(w),extreme(ice){}
    Tuning at(const FeatureMap& map,float x,float z)const{
        return table.sample(weather,map.read(x,z),extreme);
    }
};
}
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
