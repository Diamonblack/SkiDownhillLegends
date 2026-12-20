#pragma once
#include <cmath>
// OpenStreetMap contributors, ODbL 1.0, 2026-12-20, ways 32471905 and 32488156.
// https://www.openstreetmap.org/copyright
// Projected on the valley axes used by the local finish district. Positions
// describe the route. Support heights and spacing are render approximations.
namespace alpin::stelvio {
struct LiftPoint { double x,y; };
inline constexpr LiftPoint Gondola[] = {
    {3309.89,-284.11},
    {3252.7,-289.12},
    {3100.86,-309.46},
    {2953.15,-329.25},
    {2796.46,-350.23},
    {2604.68,-375.92},
    {2437.82,-398.27},
    {2322.33,-413.74},
    {2174.93,-433.47},
    {1929.02,-466.39},
    {1781.4,-486.16},
    {1558.49,-516.0},
    {1388.71,-538.72},
    {1218.24,-561.53},
    {1062.78,-582.33},
    {1002.03,-590.46},
};
inline constexpr LiftPoint Ciuk[] = {
    {1837.99,35.21},
    {1757.83,11.31},
    {1701.99,-6.91},
    {1673.83,-16.1},
    {1570.2,-49.92},
    {1488.9,-76.45},
    {1413.81,-100.94},
    {1348.65,-122.21},
    {1251.99,-153.76},
    {1180.62,-177.04},
    {1107.77,-200.81},
    {1019.87,-229.49},
};
// Visual reconstruction from the forest crossing in Paris 00:07.32.
// Unlike the OSM routes above, this historical alignment is not surveyed.
// Coordinates run uphill. Keep supports outside the netted race corridor.
// The trail bends sharply to skier's left. Intersect the downhill side
// of the bend, with the two nearest towers outside both catch-net lines.
// Local world metres, origin at the start. Mast sizes are visual estimates.
inline constexpr double UpperForestMastCm=965.;
inline constexpr LiftPoint UpperForestReference[] = {
    {1100.,125.36},
    {992.,64.88},
    {922.,25.68},
    {874.,-1.20},
    {804.,-40.40},
    {753.,-68.96},
    {667.,-117.12},
    {561.,-176.48},
    {469.,-228.00},
};

// Irregular overlapping stands. Lateral distance here is relative to the
// piste, unlike the absolute Y coordinate of the cable. Keep the original
// shoulder around the red gate and close the gaps behind the crossing.
inline constexpr LiftPoint ForestShoulder[] = {
    {535.,-111.},{556.,-99.},{579.,-87.},{603.,-73.},{628.,-59.},
    {654.,-45.},{680.,-31.},{706.,-17.},{732.,-3.},{758.,11.},
    {784.,25.},{810.,39.},{836.,53.},{862.,67.},{888.,81.},
    {914.,95.},{940.,109.},
    {535.,-48.},{556.,-36.},{579.,-24.},{603.,-10.},{628.,4.},
    {654.,18.},{680.,32.},{706.,46.},{732.,60.},{758.,74.},
    {784.,88.},{810.,102.},{836.,116.},{862.,130.},{888.,144.},
    {914.,158.},{940.,172.},
    {827.,39.},{846.,52.},{867.,32.},{888.,47.},{907.,56.},{921.,34.},
    {804.,-53.},{821.,-43.},{841.,-39.},{853.,-60.},
    {864.,-41.},{885.,-32.},{901.,-46.},{924.,-40.},{940.,-55.},
    {937.,35.},{961.,51.},{973.,32.},{989.,68.},
};

template<int N> inline bool nearLift(const LiftPoint (&route)[N],double x,double y){
    if(x>route[0].x||x<route[N-1].x)return false;
    for(int i=1;i<N;++i){
        auto a=route[i-1],b=route[i];
        if(x>=b.x)return std::abs(y-a.y-(x-a.x)*(b.y-a.y)/(b.x-a.x))<9.;
    }
    return false;
}
inline bool liftCorridor(double x,double y){
    return nearLift(Ciuk,x,y)||nearLift(Gondola,x,y)||nearLift(UpperForestReference,x,y);
}
}
