#pragma once
#include <cmath>
// Visual layout estimates from the historical finish shot, Paris 01:14.80.
// Distances are relative to the timing plane, in world metres.
namespace alpin::stelvio {
struct DeckSite {double station,offset;};
inline constexpr DeckSite CameraDecks[]={{-43.,34.},{11.,-32.}};
inline constexpr double FinishSigns[]={136.,102.,68.,31.};
inline constexpr double ArchFoot=17.65,ArchRise=7.4;
inline bool nearFinishSign(double gap){
    for(double sign:FinishSigns)if(std::abs(gap-sign)<2.1)return true;
    return false;
}
}
