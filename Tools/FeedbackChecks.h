#pragma once
#include "../Source/AlpinRacing/Core/SkiFeedback.h"
#include <cassert>

namespace alpin::test {
inline void checkFeedback(){
    const auto drift=measureSkiFeedback(.9f,.7f,.8f,.1f,.2f,0.f,true,false);
    assert(drift.edge>0.f);
    const auto release=measureSkiFeedback(.3f,.2f,0.f,.8f,.9f,0.f,true,false);
    assert(release.release>0.f);
    const auto landing=measureSkiFeedback(.5f,.5f,0.f,0.f,0.f,6.f,true,true);
    assert(landing.landing==.75f);
    assert(measureSkiFeedback(1.f,0.f,1.f,1.f,1.f,8.f,false,true).edge==0.f);
    assert(measureSkiFeedback(1.f,0.f,1.f,1.f,1.f,8.f,false,true).release==0.f);
    assert(measureSkiFeedback(1.f,0.f,1.f,1.f,1.f,8.f,false,true).landing==0.f);
    // F10-off, pause, result, replay, focus loss and absent controller all gate output.
    assert(!feedbackAllowed(false,true,true,true,true));
    assert(!feedbackAllowed(true,false,true,true,true));
    assert(!feedbackAllowed(true,true,false,true,true));
    assert(!feedbackAllowed(true,true,true,false,true));
    assert(!feedbackAllowed(true,true,true,true,false));
    assert(feedbackAllowed(true,true,true,true,true));
}
}
