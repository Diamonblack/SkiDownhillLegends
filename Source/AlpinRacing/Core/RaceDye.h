#pragma once
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

// Visual coordinates on the race mesh, in metres relative to the course axis.
// No collision geometry, timing planes or ski contact samples are changed.
namespace alpin::dye {
struct Anchor { double x, left, right; };
struct Bar { double x, left, right; };
struct Row {
    double left=0, right=0;
    double barDistance=4, reachLeft=0, reachRight=0, strength=0;
};

class Layout {
    std::vector<Anchor> anchors;
    std::vector<Bar> bars;
    static double ramp(double t){
        t=std::clamp(t,0.,1.);
        return t*t*(3.-2.*t);
    }
public:
    template<class GateAt, class Centre, class Elevation>
    void build(int count,double finish,GateAt gateAt,Centre centre,Elevation elevation){
        anchors.clear();
        bars.clear();
        if(count<1)return;
        anchors.push_back({0.,-4.1,4.1});
        for(int i=0;i<count;++i){
            const auto g=gateAt(i);
            const double offset=g.y-centre(g.x);
            if(g.x<=anchors.back().x||g.x>=finish||g.half<=0.){anchors.clear();return;}
            anchors.push_back({g.x,offset-g.half,offset+g.half});
        }
        anchors.push_back({finish,-8.4,8.4});
        // Centre transverse dye on real mesh rows. The distance field remains
        // linear on either side of the centre even at the 120 m chunk seams.
        double next=28.;
        for(double x=28.;x<finish-4.;x+=.5){
            const double z=elevation(x);
            const double uphill=(elevation(x-10.)-z)*.1;
            const double downhill=(z-elevation(x+10.))*.1;
            const double crest=std::max(0.,downhill-uphill);
            const double bend=std::abs(centre(x+18.)+centre(x-18.)-2.*centre(x));
            const double relief=std::clamp(crest*5.+bend*.35+(uphill+downhill)*.6,0.,1.);
            if(x<next && !(crest>.085 && !bars.empty() && x-bars.back().x>=10.))continue;
            const bool pair=crest>.065;
            const bool left=bars.size()%2==0;
            const double reach=.44+.10*relief+.105*std::sin(x*.213);
            bars.push_back({x,pair?.37:left?reach:0.,pair?.34:left?0.:reach});
            next=x+19.-6.*relief+1.6*std::sin(x*.089);
        }
    }
    // A reference pattern covers one gate interval. Fractions stay attached to
    // the same two gates when their positions change. Endpoints are excluded.
    bool pattern(int gateNumber,std::initializer_list<Bar> marks){
        if(gateNumber<1||static_cast<size_t>(gateNumber+1)>=anchors.size())return false;
        const double start=anchors[gateNumber].x,end=anchors[gateNumber+1].x;
        std::vector<Bar> replacement;
        const auto first=std::lower_bound(bars.begin(),bars.end(),start,
            [](const Bar& b,double x){return b.x<x;});
        const auto last=std::lower_bound(first,bars.end(),end,
            [](const Bar& b,double x){return b.x<x;});
        double previous=first==bars.begin()?start-8.:(first-1)->x;
        for(auto b:marks){
            b.x=std::round(2.*(start+(end-start)*b.x))*.5;
            if(b.x<=start||b.x>=end||b.x-previous<8.||b.left<0.||b.right<0.||
                b.left+b.right<=0.||b.left+b.right>1.)return false;
            previous=b.x;
            replacement.push_back(b);
        }
        if(replacement.empty()||(last!=bars.end()&&last->x-previous<8.))return false;
        bars.insert(bars.erase(first,last),replacement.begin(),replacement.end());
        return true;
    }
    bool ready() const {return anchors.size()>=3;}
    Row at(double x) const {
        if(!ready())return {};
        const auto it=std::upper_bound(anchors.begin()+1,anchors.end()-1,x,
            [](double s,const Anchor& a){return s<a.x;});
        const auto& a=*(it-1);
        const auto& b=*it;
        const double t=ramp((x-a.x)/(b.x-a.x));
        // Widen slightly between flags. Both edges meet their own timing pole
        // with zero relative derivative and continuous direction at every gate.
        const double opening=4.*t*(1.-t);
        Row row;
        row.left=a.left+(b.left-a.left)*t-opening*(.56+.21*std::sin(.068*x));
        row.right=a.right+(b.right-a.right)*t+opening*(.58+.19*std::sin(.072*x+.9));
        row.strength=ramp((x+1.)/3.)*(1.-ramp((x-anchors.back().x-10.)/22.));
        auto bar=std::lower_bound(bars.begin(),bars.end(),x,
            [](const Bar& v,double s){return v.x<s;});
        if(bar!=bars.begin()&&(bar==bars.end()||x-(bar-1)->x<bar->x-x))--bar;
        if(bar!=bars.end()&&std::abs(x-bar->x)<3.5){
            row.barDistance=std::abs(x-bar->x);
            row.reachLeft=bar->left;
            row.reachRight=bar->right;
        }
        return row;
    }
};
}
