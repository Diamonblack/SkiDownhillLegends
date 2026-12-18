#pragma once
#include "PisteData.h"
#include "SkiPhysics.h"
#include "SkiSurface.h"
#include <cstring>
#include <vector>
#include <type_traits>

// The cache is a byte-for-byte copy of the numerical data in Unity space.
// No Unreal dependencies. Only the renderer changes axes and metres to cm.
#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin {
struct CourseMaps {sc::FeatureMap ground[3],crash;};

namespace tracks {
using sc::Vec;
struct Reader {
    std::span<const uint8_t> bytes;
    bool copy(void* out,size_t size){
        if(size>bytes.size())return false;
        std::memcpy(out,bytes.data(),size);
        bytes=bytes.subspan(size);
        return true;
    }
    template<class T> bool one(T& value){
        static_assert(std::is_trivially_copyable_v<T>);
        return copy(&value,sizeof(T));
    }
    template<class T> bool list(std::vector<T>& values,uint32_t limit){
        static_assert(std::is_trivially_copyable_v<T>);
        uint32_t n=0;
        if(!one(n)||!n||n>limit||n>bytes.size()/sizeof(T))return false;
        values.resize(n);
        return copy(values.data(),sizeof(T)*n);
    }
};
struct Triangle {uint32_t a,b,c;};
struct Mesh {
    std::vector<Vec> vertices;
    std::vector<Triangle> triangles;
    bool valid()const{
        for(auto t:triangles)
            if(std::max({t.a,t.b,t.c})>=vertices.size())return false;
        for(auto p:vertices)if(!std::isfinite(p.x+p.y+p.z))return false;
        return true;
    }
};
struct RenderPart : Mesh {
    enum Layer : uint32_t {Piste,Slope,World,Marking,Net};
    uint32_t layer=0;
    std::vector<Vec> normals;
    bool load(Reader& in){
        return in.one(layer)&&layer<=Net&&in.list(vertices,500000)&&in.list(normals,500000)
            &&vertices.size()==normals.size()&&in.list(triangles,1000000)&&valid();
    }
};
struct Grid : Mesh {
    uint32_t nx=0,nz=0;
    float cellSize=0;
    Vec low,high;
    std::vector<uint32_t> offsets,ids;
    bool load(Reader& in){
        if(!in.one(nx)||!in.one(nz)||!in.one(cellSize)||!in.one(low)||!in.one(high)
           ||nx==0||nz==0||nx>4096||nz>4096||!(cellSize>0)
           ||!in.list(vertices,500000)||!in.list(triangles,1000000)
           ||!in.list(offsets,4000000)||!in.list(ids,8000000)
           ||offsets.size()!=nx*nz+1||offsets.front()!=0||offsets.back()!=ids.size()
           ||!std::is_sorted(offsets.begin(),offsets.end())||!valid())return false;
        return *std::max_element(ids.begin(),ids.end())<triangles.size();
    }
    int column(float x)const{return int((x-low.x)/cellSize);}
    int row(float z)const{return int((z-low.z)/cellSize);}
    std::span<const uint32_t> cell(int x,int z)const{
        if(x<0||z<0||x>=int(nx)||z>=int(nz))return {};
        // e.eb generates AND looks up ushort cell ids, including on grids
        // larger than 65536. The imported triangle lists contain these aliases.
        const auto i=uint16_t(z*nx+x);
        return {ids.data()+offsets[i],offsets[i+1]-offsets[i]};
    }

    // Same one-sided segment test and edge tolerance as E.EC on E.Ek.
    // The projected point for the three edge tests differs by roundoff from
    // the hit returned by j.js. Preserve both expressions and the first tie.
    sc::Ground ground(Vec p,float range=1000.f)const{
        const Vec a{p.x,p.y+range,p.z};
        const Vec delta=Vec{p.x,p.y-range,p.z}-a;
        const Vec b=a+delta;
        float nearest=1.f;
        Vec normal{};
        for(uint32_t id:cell(column(p.x),row(p.z))){
            const auto t=triangles[id];
            Vec v0=vertices[t.a],v1=vertices[t.b],v2=vertices[t.c];
            Vec n=(v1-v0).cross(v2-v0);
            const float plane=v0.dot(n),da=n.dot(a)-plane,db=n.dot(b)-plane;
            if(da*db>=0.f||da>0.f)continue;
            const float fraction=da/(da-db);
            if(!(fraction<nearest))continue;
            const float limit=n.length()*2.f*-.0001f;
            const Vec hit=a*(1.f-fraction)+b*fraction;
            v0=v0-hit;v1=v1-hit;v2=v2-hit;
            if(v0.cross(v1).dot(n)<limit||v1.cross(v2).dot(n)<limit||v2.cross(v0).dot(n)<limit)continue;
            nearest=fraction;
            normal=n*(-1.f);
        }
        if(nearest==1.f)return {-100000.f,sc::Up,-1};
        normal.normalize();
        return {(a+delta*nearest).y,normal};
    }

    // j.js.a(jy) on obstacleColl. E.Ek supplies a triangle expanded by
    // 5 cm along the search direction. E.EE supplies the oriented box.
    // E.El uses Minkowski portal refinement. Only Bfo is consumed by d.db,
    // so the barycentric contact position computed after the result is omitted.
    static bool contact(Vec a,Vec b,Vec c,const sc::Basis& R,Vec center){
        auto sign=[](float v){return v<0.f?-1.f:v==0.f?0.f:1.f;};
        auto small=[](Vec v){return v.dot(v)<1.4210854e-24f;};
        auto support=[&](Vec n){
            // Preserve the first vertex when projections coincide.
            // E.Ek.b() is true, so E.El swaps the shapes before discovery.
            const Vec dir=n;
            const Vec inverse=n*(-1.f);
            Vec vertex=a;
            if(b.dot(dir)>vertex.dot(dir))vertex=b;
            if(c.dot(dir)>vertex.dot(dir))vertex=c;
            const Vec tri=vertex+(dir*(1.f/dir.length()))*.05f;
            const Vec box=center+R*Vec{sign(inverse.dot(R.right))*.4f,
                sign(inverse.dot(R.up))*.1f,sign(inverse.dot(R.front))*1.2f};
            return tri-box;
        };
        Vec base=(a+b+c)*(1.f/3.f)-center;
        if(small(base))base={1e-5f,0,0};
        Vec n=base*(-1.f);
        Vec p=support(n);
        if(p.dot(n)<=0.f)return false;
        n=p.cross(base);
        if(small(n))return true;
        Vec q=support(n);
        if(q.dot(n)<=0.f)return false;
        n=(p-base).cross(q-base);
        if(n.dot(base)>0.f){std::swap(p,q);n=n*(-1.f);}
        Vec r;
        for(int i=0;;++i){
            if(i>34)return false;
            r=support(n);
            if(r.dot(n)<=0.f)return false;
            if(p.cross(r).dot(base)<0.f)q=r;
            else if(r.cross(q).dot(base)<0.f)p=r;
            else break;
            n=(p-base).cross(q-base);
        }
        bool inside=false;
        for(int i=1;;++i){
            n=(q-p).cross(r-p);
            if(small(n))return true;
            n=n*(1.f/n.length());
            if(n.dot(p)>=0.f)inside=true;
            const Vec s=support(n);
            if((s-r).dot(n)<=.0001f||s.dot(n)<=0.f||i>34)return inside;
            if(s.cross(p).dot(base)<0.f){
                if(s.cross(q).dot(base)<0.f)p=s;
                else r=s;
            }else if(s.cross(r).dot(base)<0.f)q=s;
            else p=s;
        }
    }

    // Dn.s -> DP.B -> jS.a -> eD.A. The round trip is part of the old
    // contact query. Direct use of the raw skier axes changes borderline hits.
    static sc::Basis queryAxes(const sc::Basis& axes){
        const Vec a=axes.right,b=axes.up,c=axes.front;
        float x,y,z,w;
        const float trace=a.x+b.y+c.z;
        if(trace>0.f){
            const float root=std::sqrt(trace+1.f),k=.5f/root;
            w=root*.5f;x=(b.z-c.y)*k;y=(c.x-a.z)*k;z=(a.y-b.x)*k;
        }else if(a.x>=b.y&&a.x>=c.z){
            const float root=std::sqrt(1.f+a.x-b.y-c.z),k=.5f/root;
            x=root*.5f;y=(a.y+b.x)*k;z=(a.z+c.x)*k;w=(b.z-c.y)*k;
        }else if(b.y>c.z){
            const float root=std::sqrt(1.f+b.y-a.x-c.z),k=.5f/root;
            x=(b.x+a.y)*k;y=root*.5f;z=(c.y+b.z)*k;w=(c.x-a.z)*k;
        }else{
            const float root=std::sqrt(1.f+c.z-a.x-b.y),k=.5f/root;
            x=(c.x+a.z)*k;y=(c.y+b.z)*k;z=root*.5f;w=(a.y-b.x)*k;
        }
        return {{1.f-2.f*(y*y+z*z),2.f*(x*y+z*w),2.f*(z*x-y*w)},
                {2.f*(x*y-z*w),1.f-2.f*(z*z+x*x),2.f*(y*z+x*w)},
                {2.f*(z*x+y*w),2.f*(y*z-x*w),1.f-2.f*(y*y+x*x)}};
    }

    bool touches(const sc::Skier& skier)const{
        const auto R=queryAxes(skier.rotation.axes);
        auto absVec=[](Vec v){return Vec{std::abs(v.x),std::abs(v.y),std::abs(v.z)};};
        const Vec half=absVec(R.right)*.4f+absVec(R.up)*.1f+absVec(R.front)*1.2f;
        const Vec margin{.05f,.05f,.05f};
        const Vec bottom=skier.position-half,top=skier.position+half;
        if(low.x-.05f>top.x||high.x+.05f<bottom.x||low.y-.05f>top.y||high.y+.05f<bottom.y
           ||low.z-.05f>top.z||high.z+.05f<bottom.z)return false;
        const Vec lo=bottom-margin,hi=top+margin;
        for(int z=std::max(0,row(lo.z));z<=std::min(int(nz)-1,row(hi.z));++z)
            for(int x=std::max(0,column(lo.x));x<=std::min(int(nx)-1,column(hi.x));++x)
                for(uint32_t id:cell(x,z)){
                    const auto t=triangles[id];
                    if(contact(vertices[t.a],vertices[t.b],vertices[t.c],R,skier.position))return true;
                }
        return false;
    }
};

struct Sample {float u;Vec point;};
struct Flag {float at;Vec left,right;};
static_assert(sizeof(Sample)==16&&sizeof(Flag)==28&&sizeof(Triangle)==12);
struct Track {
    Layout layout{};
    float start=0,length=0;
    Vec end{};
    std::vector<Sample> curve;
    std::vector<Flag> flags;
    std::vector<float> splits;
    CourseMaps maps{};
    std::vector<uint8_t> pixels[4];
    Grid piste,obstacles;
    std::vector<RenderPart> scenery;

    bool load(const char* key,std::span<const uint8_t> bytes){
        Reader in{bytes};
        char magic[8];
        if(!in.one(magic)||std::memcmp(magic,"SC16TR01",8)!=0
           ||!in.one(start)||!in.one(length)||!in.one(end)||!in.list(curve,20000)
           ||!in.list(flags,500)||!in.list(splits,100)||curve.size()<3
           ||!(start>=0&&start<flags.front().at&&flags.back().at<splits.back()
             &&splits.back()<length&&length>=curve.size()-1&&length<=curve.size()))return false;
        for(int i=0;i<4;++i){
            auto& m=i==3?maps.crash:maps.ground[i];
            uint32_t fx,fz;
            if(!in.one(m.width)||!in.one(m.height)||!in.one(fx)||!in.one(fz)
               ||!in.one(m.minX)||!in.one(m.minZ)||!in.one(m.maxX)||!in.one(m.maxZ)
               ||m.width<1||m.height<1||m.width>8192||m.height>8192||fx>1||fz>1
               ||!(m.maxX>m.minX&&m.maxZ>m.minZ))return false;
            const size_t count=size_t(m.width)*m.height;
            if(count>in.bytes.size())return false;
            pixels[i].resize(count);
            if(!in.copy(pixels[i].data(),count))return false;
            m.alpha=pixels[i];m.flipX=fx!=0;m.flipZ=fz!=0;
        }
        uint32_t parts=0;
        if(!piste.load(in)||!obstacles.load(in)||!in.one(parts)||parts<3||parts>512)return false;
        scenery.resize(parts);
        for(auto& part:scenery)if(!part.load(in))return false;
        layout={key,"SC16","",splits.back()-start,splits.back(),0,int(flags.size()),0,nullptr,nullptr,0};
        const Vec first=pointAt(start);
        return in.bytes.empty()&&piste.ground({first.x,0,first.z},5000).material==0
            &&!maps.crash.crash(first.x,first.z);
    }
    // G.Gn. The distance samples and the normalized spline parameters u
    // are both required. Tangents are evaluated in parameter space.
    Vec pointAt(float at)const{
        if(at<=0)return curve.front().point;
        if(at>=length)return end;
        const int i=int(at);
        const float f=at-i;
        return curve[i].point*(1.f-f)+(i+1<int(curve.size())?curve[i+1].point:end)*f;
    }
    Vec direction(float at)const{
        const int last=int(curve.size())-1;
        at=std::clamp(at,0.f,float(last));
        const int i=int(at);
        const float f=at-i;
        const float u=curve[i].u*(1.f-f)+(i==last?1.f:curve[i+1].u)*f;
        const int j=std::clamp(int(last*u),0,last-1);
        const float t=std::clamp((u-curve[j].u)/(curve[j+1].u-curve[j].u),0.f,1.f);
        const Vec a=curve[j+1].point-curve[std::max(0,j-1)].point;
        const Vec b=curve[std::min(last,j+2)].point-curve[j].point;
        Vec v=a+(b-a)*t;v.normalize();
        return v;
    }
    sc::Basis orientation(float at)const{
        Vec front=direction(at);front.y=0;front.normalize();
        Vec right=sc::Up.cross(front),up=front.cross(right);
        right.normalize();up.normalize();front.normalize();
        // Preserve the horizontal basis -> quaternion -> DP round trip.
        const float trace=right.x+up.y+front.z;
        float y,w;
        if(trace>0.f){
            const float r=std::sqrt(trace+1.f);
            w=r*.5f;y=(front.x-right.z)*(.5f/r);
        }else{
            const float r=std::sqrt(1.f+up.y-right.x-front.z);
            y=.5f*r;w=(front.x-right.z)*(.5f/r);
        }
        return {{1.f-2.f*(y*y),0,-2.f*(y*w)},sc::Up,{2.f*(y*w),0,1.f-2.f*(y*y)}};
    }
    float station(Vec p,Vec prev,float at)const{
        const float span=2.f*(p-prev).length();
        const float from=std::clamp(at-span-1.f,0.f,length);
        const float to=std::clamp(at+span+1.f,0.f,length);
        const int count=int(curve.size());
        int nearest=int(from);
        float best=3.402823466e38f;
        for(int i=int(from);i<=int(from)+int(to-from);++i){
            const Vec d=p-(i<count?curve[i].point:end);
            const float d2=d.dot(d);
            if(d2<best){best=d2;nearest=i;}
        }
        const Vec base=nearest<count?curve[nearest].point:end;
        Vec before=nearest?curve[nearest-1].point-base:Vec{};
        Vec after=nearest==count?before*(-1.f):(nearest==count-1?end:curve[nearest+1].point)-base;
        if(!nearest)before=after*(-1.f);
        const Vec off=p-base;
        const float prior=before.dot(off)/before.length();
        const float origin=nearest==count?length:float(nearest);
        return prior>0.f?origin-prior:origin+after.dot(off)/after.length();
    }
};
} // namespace tracks
inline const tracks::Track* Original=nullptr;
} // namespace alpin
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
