#pragma once
#include "SkiPhysics.h"

#if defined(_MSC_VER)
#pragma float_control(precise,on,push)
#endif
namespace alpin::sc {
// Modern (SC8). The rigid board in SkiPhysics.h remains available to the
// SC4 comparison tools. All memory of this solver travels with the replay state.
struct ModernSki {
    static constexpr float Gravity=9.81f, RideHeight=.10f;
    static constexpr float AirDensity=1.08f,RaceMass=85.f,MaxStroke=.18f;
    static constexpr int PressStart=70,PressEnd=100;
    float yawRate=0,pressure=1,landingSpeed=0;
    float dragArea=0,airDrag=0,edgeUse=0,flexion=0,legExtension=0,aeroLift=0;
    float edgeLoad=0,glideDecel=0,travel=0,compressionSpeed=0;
    float courseDragFactor=1.f,courseSnowFactor=1.f;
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
    // Effective Cd*A in m². Shins, helmet and equipment remain exposed.
    // A compact tuck shelters the arms and torso until lean or sideslip
    // opens the silhouette. Use actual motion, never the requested steer.
    static float frontalArea(float posture,float lean,float crossFlow){
        const float tuck=std::max(0.f,1.f-2.f*posture);
        const float brake=std::max(0.f,2.f*posture-1.f);
        const float tight=tuck*(2.f-tuck);
        const float open=std::clamp(.24f*lean*lean+2.f*crossFlow*crossFlow,0.f,1.f);
        return .105f+.395f-.265f*tight*(1.f-open)+.155f*brake+.08f*crossFlow*crossFlow;
    }
    Vec airResistance(const Skier& b,Vec v){
        // Still air, downhill racing mass including kit. The shared Skier
        // stores momentum in legacy units; apply the SI acceleration here.
        const float speed=v.length();
        const float crossFlow=v.dot(b.rotation.axes.right)/std::max(1.f,speed);
        // Legs lead the torso on a release: a brief extension improves
        // balance while the compact torso keeps its aerodynamic silhouette.
        const float upright=std::min(1.f,b.posture*2.f);
        dragArea=frontalArea(b.posture,b.lean,crossFlow)+.025f*(legExtension-upright);
        // In flight the skis retain their launch attitude. As the trajectory
        // steepens the flow sees the undersides of the skis and more of the
        // body. A flatter trajectory preserves the tucked silhouette.
        if(b.flying){
            const float incidence=std::abs(v.dot(b.rotation.axes.up))/std::max(1.f,speed);
            // Extended legs and balancing arms are exposed on take-off.
            // Flexion is earned by absorbing actual outward motion below.
            dragArea+=.48f*incidence+.13f*(1.f-flexion)+.08f*legExtension;
        }
        airDrag=.5f*AirDensity*dragArea*courseDragFactor*speed*speed;
        // Exact solution of dv/dt = -k v² for this tick's posture.
        return v*(1.f/(1.f+.5f*AirDensity*dragArea*courseDragFactor*speed*Step/RaceMass));
    }
    // Lift redirects the relative wind without doing positive work. Project
    // the ski normal perpendicular to velocity and rotate at constant speed.
    Vec lift(const Skier& b,Vec v){
        aeroLift=0;
        const float speed=v.length();
        if(speed<.01f)return v;
        const Vec flow=v*(1.f/speed);
        const Vec normal=b.rotation.axes.up;
        Vec axis=normal.alongSurface(flow);
        if(axis.normalize()<.001f)return v;
        const float incidence=std::clamp(-flow.dot(normal),0.f,.55f);
        const float liftArea=(.035f+.32f*incidence+.025f*legExtension)*(1.f-.35f*flexion);
        aeroLift=std::min(.28f*Gravity*RaceMass,.5f*AirDensity*speed*speed*liftArea);
        const Vec deflected=v+axis*(aeroLift*Step/RaceMass);
        return deflected*(speed/deflected.length());
    }
    void controls(Skier& b,Control input){
        holdTicks=input.press?holdTicks+1:0;
        b.pressTime=holdTicks*Step;
        b.pressing=false;
        const float target=std::clamp(.5f-.5f*input.throttle,0.f,1.f);
        // Legs extend promptly when the skier eases off W; the torso follows
        // at a slower rate so partial analog releases can shape a short tuck.
        const float legTarget=std::min(1.f,2.f*target);
        const float legRate=legTarget>legExtension?6.f:3.5f;
        legExtension+=std::clamp(legTarget-legExtension,-legRate*Step,legRate*Step);
        const float torsoRate=target<b.posture?1.55f:target>.5f?1.4f:.88f;
        b.posture+=std::clamp(target-b.posture,-torsoRate*Step,torsoRate*Step);
        b.stance=b.posture<.25f?0:b.posture<.75f?1:2;
    }
    float edgePosture(const Skier& b)const{
        // Extension provides leverage while the torso can still stay low.
        return .5f*legExtension+std::max(0.f,b.posture-.5f);
    }
    static float glideLoss(float speed,float glide,float load){
        // Effective ski/snow coefficient: preparation and snow condition
        // set the baseline, speed increases deformation and water drag.
        // Fade smoothly at standstill. All constants are game calibration.
        const float mu=.018f+.048f*std::sqrt(std::max(0.f,glide)/.006f);
        return Gravity*load*mu*(1.f+.00058f*speed*speed)*speed/(speed+3.f);
    }
    // Rotate the skis first. Their new cross-ski velocity determines how much
    // impulse the snow must supply. Never remove more than the entire slip.
    Vec carve(Skier& b,Vec v,float steer,const Tuning& ski){
        const float speed=v.length();
        const float stance=edgePosture(b);
        const float turn=blend(ski.turn,stance)*PiF/180.f;
        const float grip=blend(ski.grip,stance);
        const float slide=blend(ski.lateral,stance);
        const float brake=std::max(0.f,2.f*b.posture-1.f);
        const float load=std::clamp(pressure,0.f,1.45f);
        // A fast skier needs a wider arc. At low speed turn tuning dominates.
        // On release align the skis with the actual direction of travel.
        auto& axes=b.rotation.axes;
        const float drift=std::atan2(v.dot(axes.right),std::max(1.f,v.dot(axes.front)));
        const float rate=std::min(.62f*turn,(11.f+6.f*turn)/std::max(speed,5.f));
        const float target=steer*rate+drift*(4.f-2.f*std::abs(steer));
        yawRate+=(target-yawRate)*Step*(steer*yawRate<=0.f?12.f:7.f);
        axes=tangent(axes.front+axes.right*(yawRate*Step),b.normal);
        const float lateral=v.dot(axes.right);
        // The outside ski takes load progressively. During a direction change
        // the old edge must unload before the opposite one gets full support.
        const float demand=std::clamp(-lateral/(Gravity*Step),-1.f,1.f);
        edgeLoad+=(demand-edgeLoad)*(demand*edgeLoad<0.f?.24f:.105f);
        const float support=.85f+.15f*std::abs(edgeLoad)-.30f*std::max(0.f,-edgeLoad*demand);
        const float edge=Gravity*(.24f+1.92f*grip)*load*support;
        // The edge holds until the requested impulse exceeds available
        // support. In drift, loose snow resists motion across the ski but
        // cannot supply unlimited grip or steer an unloaded skier.
        const float skid=std::abs(lateral)*slide;
        const float capacity=edge+load*(8.f*skid/(8.f+skid));
        const float force=std::clamp(-lateral/Step,-capacity,capacity);
        v=v+axes.right*(force*Step);
        b.slip=lateral+force*Step;
        b.gripForce=force;
        edgeUse=std::abs(force)/std::max(.001f,capacity);
        // Sliding dissipates energy through the lateral impulse. Running
        // friction and the snowplough act along the remaining velocity.
        // Ski deformation costs energy even in a clean carve. For the same
        // change of direction, a smooth arc costs less than repeated spikes.
        const float lateralG=std::min(2.5f,std::abs(force)/Gravity);
        const float carving=(.14f+.19f*edgeUse*edgeUse)*lateralG*lateralG;
        const float plough=brake*(3.25f+2.f*grip)*load;
        glideDecel=glideLoss(speed,ski.glide,load)*courseSnowFactor;
        const float resistance=glideDecel+carving+plough;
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
        v=airResistance(b,v);
        Vec acceleration=Up*(-Gravity);
        aeroLift=0.f;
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
            b.slip=b.gripForce=edgeUse=glideDecel=0;
            edgeLoad*=.9f;
            v=lift(b,v);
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
        if(!b.flying&&holdTicks>=PressStart&&holdTicks<PressEnd&&gap>0.f&&closing<0.f){
            const float window=std::min({1.f,(holdTicks-PressStart+1)*.1f,(PressEnd-holdTicks)*.1f});
            // Reserve enough stroke to arrest the knee motion over ~0.2 s.
            const float available=std::max(0.f,(MaxStroke-travel)/.2f-compressionSpeed);
            const float absorbed=std::min({-closing,8.f*Step*window,available});
            v=v-b.normal*absorbed;
            compressionSpeed+=absorbed;
            b.pressing=absorbed>0;
        }
        const bool contact=gap<=.001f&&closing>=0.f;
        landingSpeed=0;
        if(contact){
            compressionSpeed=0;
            travel=std::max(0.f,travel-.42f*Step);
            flexion=travel/MaxStroke;
            b.position.y=floor.height+RideHeight;
            v=v+b.normal*closing;
            if(b.flying){
                // Landing has a tangential friction impulse as well as a
                // normal one. Only the excess over steady support is impact.
                landingSpeed=closing;
                const float impact=std::max(0.f,closing-Gravity*b.normal.y*Step);
                const float scrub=(.055f+2.f*ski.glide)*impact;
                v=v*std::max(0.f,1.f-scrub/std::max(.001f,v.length()));
            }
            axes=tangent(axes.front,b.normal);
            const float support=std::clamp(closing/(Gravity*Step),0.f,2.f);
            // Support responds to the landing pulse, then recovers smoothly;
            // this carries load through linked turns without an artificial boost.
            pressure+=(support-pressure)*.24f;
        }else{
            travel=std::min(MaxStroke,travel+compressionSpeed*Step);
            compressionSpeed=std::min(compressionSpeed,(MaxStroke-travel)/.2f);
            flexion=std::clamp((travel+.2f*compressionSpeed)/MaxStroke,0.f,1.f);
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
