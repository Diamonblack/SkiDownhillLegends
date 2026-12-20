#pragma once
#include <algorithm>
namespace alpin::stelvio {
// Training estimates, not measured wind or Olympic timing-station coordinates.
// Scale only dissipative terms. No speed targets, extra thrust or clock changes.
struct Resistance { float drag,snow; };
inline Resistance resistance(double x){
    auto ramp=[](double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);};
    auto zone=[&](double from,double to){return ramp((x-from)/130.)*ramp((to-x)/130.);};
    const double race=zone(95.,3400.),traverse=zone(1210.,1710.);
    const double ciuk=zone(1680.,2310.),arena=zone(2390.,3100.);
    return {float(1.+.105*race+.24*traverse-.385*ciuk+.21*arena),
            float(1.+.12*race+.19*traverse-.22*ciuk)};
}
}
