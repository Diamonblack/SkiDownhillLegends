#pragma once
#include "SkiPhysics.h"

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin::sc {
// Modern (SC6). The rigid board in SkiPhysics.h remains available to the
// SC4 comparison tools. All memory of this solver travels with the replay state.
struct ModernSki {
    static constexpr float Gravity=9.81f, RideHeight=.10f;
    float yawRate=0,pressure=1,landingSpeed=0;
    bool initialized=false;
    int holdTicks=0;

    static Basis tangent(Vec direction,Vec n){
        Vec right=n.cross(direction);right.normalize();
        return {right,n,right.cross(n)};
    }
    static float blend(const float (&values)[3],float posture){
        const int i=posture<.5f?0:1;
        return values[i]+(values[i+1]-values[i])*(2.f*posture-i);
    }
    void controls(Skier& b,Control input){
        holdTicks=input.press?holdTicks+1:0;
        b.pressTime=holdTicks*Step;
        b.pressing=false;
        const float target=std::clamp(.5f-.5f*input.throttle,0.f,1.f);
        b.posture+=std::clamp(target-b.posture,-1.35f*Step,1.35f*Step);
        b.stance=b.posture<.25f?0:b.posture<.75f?1:2;
    }
    // Rotate the skis first. Their new cross-ski velocity determines how much
    // impulse the snow must supply. Never remove more than the entire slip.
    Vec carve(Skier& b,Vec v,float steer,const Tuning& ski){
        const float speed=v.length();
        const float turn=blend(ski.turn,b.posture)*PiF/180.f;
        const float grip=blend(ski.grip,b.posture);
        const float slide=blend(ski.lateral,b.posture);
        const float brake=std::max(0.f,2.f*b.posture-1.f);
        const float load=std::clamp(pressure,.4f,1.45f);
        const float edge=Gravity*(.24f+1.85f*grip)*load;
        // A fast skier needs a wider arc. At low speed turn tuning dominates.
        // On release align the skis with the actual direction of travel.
        auto& axes=b.rotation.axes;
        const float drift=std::atan2(v.dot(axes.right),std::max(1.f,v.dot(axes.front)));
        const float rate=std::min(.62f*turn,(11.f+6.f*turn)/std::max(speed,5.f));
        const float target=steer*rate+drift*(4.f-2.f*std::abs(steer));
        yawRate+=(target-yawRate)*Step*(steer*yawRate<=0.f?12.f:7.f);
        axes=tangent(axes.front+axes.right*(yawRate*Step),b.normal);
        const float lateral=v.dot(axes.right);
        const float capacity=edge+std::min(8.f,std::abs(lateral)*slide);
        const float force=std::clamp(-lateral/Step,-capacity,capacity);
        v=v+axes.right*(force*Step);
        b.slip=lateral+force*Step;
        b.gripForce=force;
        // Sliding dissipates energy through the lateral impulse. Running
        // friction and the snowplough act along the remaining velocity.
        // Ski deformation costs energy even in a clean carve. For the same
        // change of direction, a smooth arc costs less than repeated spikes.
        const float lateralG=std::min(2.5f,std::abs(force)/Gravity);
        const float carving=.08f*lateralG*lateralG;
        const float resistance=2.f*ski.glide*speed+carving+brake*(2.5f+2.f*grip)*load;
        return v*std::max(0.f,1.f-resistance*Step/std::max(.001f,v.length()));
    }
    template<class Terrain> bool tick(Skier& b,Control input,const Tuning& ski,const Terrain& sample){
        auto& axes=b.rotation.axes;
        Vec v=b.velocity();
        if(!initialized){
            const auto floor=sample(b.position);
            if(floor.material||floor.normal.y<=0.f)return false;
            b.normal=floor.normal;
            axes=tangent(axes.front,b.normal);
            v=axes.front*v.length();
            b.position.y=floor.height+RideHeight;
            initialized=true;
        }
        controls(b,input);
        const Vec last=b.position;
        const float steer=std::clamp(input.digital==0?input.analog:input.digital,-1.f,1.f);
        const float drag=.0015f+.0045f*b.posture+.0020f*b.posture*b.posture;
        v=v*(1.f-drag*v.length()*Step);
        Vec acceleration=Up*(-Gravity);
        if(!b.flying){
            // Legs extend through small undulations without pulling the mass
            // onto the snow. Preserve the free normal velocity until touchdown.
            const float outward=v.dot(b.normal);
            axes=tangent(axes.front,b.normal);
            v=v.alongSurface(b.normal);
            // Apply the component down the slope before resolving side slip.
            v=v+acceleration.alongSurface(b.normal)*Step;
            v=carve(b,v,steer,ski)+b.normal*outward;
            acceleration=b.normal*(-Gravity*b.normal.y);
        }else{
            yawRate*=.96f;
            b.slip=b.gripForce=0;
        }
        // Free trajectory until the terrain intercepts the skis. A convex
        // crest cannot pull the skier down. A compression can push them up.
        b.position=last+v*Step+acceleration*(.5f*Step*Step);
        v=v+acceleration*Step;
        const Ground floor=sample(b.position);
        if(floor.material||floor.normal.y<=0.f||std::abs(floor.height-b.position.y)>1000.f)return false;
        b.groundPoint={b.position.x,floor.height,b.position.z};
        b.normal=floor.normal;
        const float gap=b.position.y-floor.height-RideHeight;
        const float closing=-v.dot(b.normal);
        // Flexion absorbs separation at a crest. Only reduce existing outward
        // speed, never add a normal impulse to the load used by the edges.
        if(!b.flying&&holdTicks>=70&&holdTicks<100&&gap>0.f&&closing<0.f){
            const float window=std::min({1.f,(holdTicks-69)*.1f,(100-holdTicks)*.1f});
            v=v-b.normal*std::min(-closing,7.f*Step*window);
            b.pressing=true;
        }
        const bool contact=gap<=.001f&&closing>=0.f;
        landingSpeed=0;
        if(contact){
            if(b.flying)landingSpeed=closing;
            b.position.y=floor.height+RideHeight;
            v=v+b.normal*closing;
            axes=tangent(axes.front,b.normal);
            const float support=std::clamp(closing/(Gravity*Step),0.f,2.f);
            pressure+=(support-pressure)*.16f;
        }else{
            // Six centimetres of leg extension before the skis lose contact.
            pressure*=.94f;
            if(!b.flying&&gap>.06f){b.takeoff=last;b.flying=true;}
        }
        if(b.flying)b.flightLength=(b.position-b.takeoff).length();
        else b.flightLength=0;
        if(contact)b.flying=false;
        b.landingPredicted=b.flying&&closing>.001f;
        b.landingTime=b.landingPredicted?gap*b.normal.y/closing:0.f;
        b.shallow=b.landingPredicted&&closing<3.f;
        b.rotation.inverse=axes.transpose();
        b.rotation.worldInv=InvMoment;
        b.spin=axes.up*(yawRate*Inertia);
        b.momentum=v*Mass;
        b.motion=v;
        const float lean=-std::atan2(b.gripForce,Gravity*std::max(.5f,pressure))/(PiF*.35f);
        b.lean+=(std::clamp(lean,-1.f,1.f)-b.lean)*.10f;
        return true;
    }
};
}
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
