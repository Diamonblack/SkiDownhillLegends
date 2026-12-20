#pragma once
#include "RaceDye.h"

namespace alpin::stelvio {
// Visual estimates from the edited Paris broadcast, not surveyed settings.
// Each row gives progress from this gate to the next and the fractions of
// the dyed corridor reached from skier left and right respectively.
inline double iceWear(double x){
    // Polished shoulder on the diagonal, softer glare across the landing.
    const auto patch=[x](double centre,double radius){
        const double t=std::max(0.,1.-std::abs(x-centre)/radius);
        return t*t*(3.-2.*t);
    };
    return 1.+.14*patch(737.,115.)-.17*patch(2096.,72.);
}
inline bool applyDye(dye::Layout& layout){
    // Tor 27 -> 28: short, alternating blue strokes around the crest and
    // landing. Gate positions are training estimates; dye remains visual only.
    const bool landing=layout.pattern(27,{
        {.53,.34,.31},{.72,0.,.39},{.84,.32,0.},{.94,.39,.34}});
    // 00:57.00: two shorter arms open in the middle at the crest.
    const bool crest=layout.pattern(26,{
        {.14,.35,.37},{.34,.57,0.},{.54,.38,.35},{.75,0.,.61},{.91,.46,0.}});
    // 01:02.48: camera looking uphill. Longer arms on screen left.
    const bool pitch=layout.pattern(29,{
        {.08,0.,.66},{.22,0.,.49},{.37,.37,0.},{.56,0.,.63},
        {.72,.37,0.},{.85,0.,.68},{.96,.43,0.}});
    // 01:10.16: leave a snow gap ahead of the direction change.
    const bool turn=layout.pattern(32,{
        {.15,0.,.58},{.35,.61,0.},{.56,0.,.44},{.74,.40,.37},{.91,.62,0.}});
    // 01:12.48: three long cross strokes below the last gate, before the arch.
    const bool finish=layout.pattern(40,{
        {.13,0.,1.},{.33,1.,0.},{.54,0.,1.},{.77,.68,0.}});
    return landing&&crest&&pitch&&turn&&finish;
}
}
