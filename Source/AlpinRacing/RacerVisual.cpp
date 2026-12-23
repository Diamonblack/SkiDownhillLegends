#include "RacerVisual.h"
#include "RacingMode.h"
#include "Core/RacerExpression.h"
#include "Core/RiderMotion.h"
#include "Materials/MaterialInterface.h"

#include "Animation/AnimSequence.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectGlobals.h"
#include "Math/RotationMatrix.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace {
constexpr const TCHAR* ClipNames[] = {
    TEXT("Glide"),TEXT("RaceTuck"),TEXT("EdgeLeft"),TEXT("EdgeRight"),TEXT("Takeoff"),
    TEXT("Flight"),TEXT("Land"),TEXT("Compress"),TEXT("CarveCycle"),TEXT("TuckIn")
};
bool IsOriginalRig(const UPoseableMeshComponent* Mesh){
    static const FName LeftHeel(TEXT("frs_l"));
    return Mesh->GetBoneIndex(LeftHeel)!=INDEX_NONE;
}
FName HandAnchor(const UPoseableMeshComponent* Mesh,bool Right){
    if(IsOriginalRig(Mesh))return Right?TEXT("ctrl_stk_r"):TEXT("ctrl_stk_l");
    return Right?TEXT("finger3-1_R"):TEXT("finger3-1_L");
}
// The imported rider faces +Y, with the left arm on +X. Rotate each
// segment relative to its original component orientation. Compensate for
// the parent so opening the shoulders does not also tilt the head or skis.
void ApplyBrakePose(UPoseableMeshComponent* Mesh,double Weight){
    auto Bend=[&](FName Name,FQuat ParentDelta,FQuat Delta){
        const int32 Index=Mesh->GetBoneIndex(Name);
        if(Index==INDEX_NONE)return;
        const FName Parent=Mesh->GetParentBone(Name);
        const FQuat Basis=Parent.IsNone()?FQuat::Identity:Mesh->GetSocketTransform(Parent,RTS_Component).GetRotation();
        auto& Bone=Mesh->BoneSpaceTransforms[Index];
        Bone.SetRotation((Basis.Inverse()*ParentDelta.Inverse()*Delta*Basis*Bone.GetRotation()).GetNormalized());
    };
    auto Pitch=[&](double Degrees){return FQuat(FVector::ForwardVector,FMath::DegreesToRadians(Degrees*Weight));};
    const FQuat Hip=Pitch(19.),Spine=Pitch(28.),Chest=Pitch(36.);
    Bend(TEXT("bkn_c"),FQuat::Identity,Hip);
    Bend(TEXT("rkn_c"),Hip,Spine);
    Bend(TEXT("brs_c"),Spine,Chest);
    Bend(TEXT("hls_1_c"),Chest,Pitch(2.));
    for(bool Left:{true,false}){
        const double Side=Left?1.:-1.;
        auto Open=[&](double Yaw,double Roll,double Lift){
            return FQuat(FVector::UpVector,FMath::DegreesToRadians(Side*Yaw*Weight))
                *FQuat(FVector::RightVector,FMath::DegreesToRadians(Side*Roll*Weight))*Pitch(Lift);
        };
        const FQuat Thigh=Pitch(-23.);
        Bend(Left?TEXT("hft_l"):TEXT("hft_r"),Hip,Thigh);
        Bend(Left?TEXT("kni_l"):TEXT("kni_r"),Thigh,FQuat::Identity);
        const FQuat Arm=Open(-25.,-10.,-2.),Forearm=Open(-37.,-7.,-10.);
        Bend(Left?TEXT("slt_2_l"):TEXT("slt_2_r"),Chest,Arm);
        Bend(Left?TEXT("elb_1_l"):TEXT("elb_1_r"),Arm,Forearm);
    }
    Mesh->MarkRefreshTransformDirty();
    Mesh->RefreshBoneTransforms();
}
// Solve in the imported +Y forward, +X left coordinate system. The bend
// direction selects the anatomical side of the joint. Keep segment lengths
// and wrist twist from the sampled pose, also at the limit of reach.
void Reach(UPoseableMeshComponent* Mesh,FName Root,FName Hinge,FName Tip,
           const FVector& Target,const FVector& Bend,bool LockBoot){
    const int32 A=Mesh->GetBoneIndex(Root),B=Mesh->GetBoneIndex(Hinge),C=Mesh->GetBoneIndex(Tip);
    if(A==INDEX_NONE||B==INDEX_NONE||C==INDEX_NONE)return;
    const auto Start=Mesh->GetSocketTransform(Root,RTS_Component);
    const auto Mid=Mesh->GetSocketTransform(Hinge,RTS_Component);
    const FVector Upper=Mid.GetLocation()-Start.GetLocation();
    const FVector Lower=Mesh->GetSocketTransform(Tip,RTS_Component).GetLocation()-Mid.GetLocation();
    const FVector Arm=Target-Start.GetLocation();
    const double L1=Upper.Size(),L2=Lower.Size();
    if(L1<1.||L2<1.||Arm.IsNearlyZero())return;
    const FVector Axis=Arm.GetSafeNormal();
    const FVector Pole=FVector::VectorPlaneProject(Bend,Axis).GetSafeNormal();
    if(Pole.IsNearlyZero())return;
    const double D=FMath::Clamp(Arm.Size(),FMath::Abs(L1-L2)+.1,L1+L2-.1);
    const double Along=(L1*L1-L2*L2+D*D)/(2.*D);
    const FVector NewUpper=Axis*Along+Pole*FMath::Sqrt(FMath::Max(0.,L1*L1-Along*Along));
    const FQuat Swing=FQuat::FindBetweenVectors(Upper,NewUpper);
    const FQuat Fold=FQuat::FindBetweenVectors(Lower,Axis*D-NewUpper);
    auto& Bones=Mesh->BoneSpaceTransforms;
    const FQuat Parent=Start.GetRotation()*Bones[A].GetRotation().Inverse();
    Bones[A].SetRotation((Parent.Inverse()*Swing*Start.GetRotation()).GetNormalized());
    Bones[B].SetRotation(((Swing*Start.GetRotation()).Inverse()*Fold*Mid.GetRotation()).GetNormalized());
    if(LockBoot){
        const auto Boot=Mesh->GetSocketTransform(Tip,RTS_Component).GetRotation();
        Bones[C].SetRotation(((Fold*Mid.GetRotation()).Inverse()*Boot).GetNormalized());
    }
}

// Let the legs finish the previous arc while the hands close. The
// longer, signed balance history is continuous over a change of edges.
double CarveBank(const alpin::RiderMotion& M){
    const double Carry=M.carry*(1.-FMath::Abs(M.edge));
    return M.edge+.60*Carry;
}

void Ride(UPoseableMeshComponent* Mesh,const alpin::State& S,const alpin::RiderMotion& M){
    using alpin::rider::ease;
    const double Flight=M.airborne();
    const double Contact=1.-Flight;
    const double Edge=CarveBank(M)*Contact,Angle=FMath::Abs(Edge);
    const double Drive=ease((Angle-.19)/.63)*ease((S.measuredSpeed()-8.)/15.)*(1.-S.brake);
    const double Across=FMath::Sign(Edge)*Drive;
    // Arms follow the filtered balance channel. Multiplying it by the
    // faster edge a second time snapped the hands shut on a reversal.
    const double Open=FMath::Abs(M.reach)*Contact;
    const double Tuck=M.tuck(S.tuck)*(1.-S.brake)*Contact;
    const double Breath=std::sin(S.tick*alpin::Dt*3.8)*(.75-.45*Angle);
    const double Flex=Contact*M.support*3.4;
    // Keep knee travel visible through takeoff. Unfold before touchdown
    // so the separate landing response has room to absorb the impact.
    const double FoldLegs=M.retract*(1.-M.prepare);
    // The feet come up under the body first. Extend for contact, then
    // let the knees take the impulse before the upper body follows it.
    const double Gather=Flight*ease((M.flight-.04)/.28)*(1.-M.prepare);
    const double Brace=Flight*M.prepare;
    const double Follow=M.absorb*ease((M.landing-.04)/.28);
    // The pelvis moves across the skis. Retarget both ankles by the inverse
    // shift: the common boot-centering pass then puts the feet back on snow.
    const FVector Shift(-5.5*Edge-10.5*Across,5.*M.push-4.*Follow+2.*Drive-3.*FoldLegs,
        -Flex-12.*FoldLegs-3.5*Drive-12.5*M.absorb-3.5*M.push+5.*Brace-5.*Gather);
    const double Lift=16.*Open+6.*Drive*(1.-Tuck*(1.-Open))+5.*Tuck-32.*M.push+Breath
                      +6.*M.rise-7.*FoldLegs
                      +8.*Flight+5.*Brace-14.*Follow;
    auto Turn=[](const FVector& Axis,double Degrees){
        return FQuat(Axis,FMath::DegreesToRadians(Degrees));
    };
    // Counter-angulation keeps the shoulders above the loaded outside leg.
    const FQuat Chest=Turn(FVector::UpVector,-8.*Edge-5.*Across+8.*M.stride)*
        Turn(FVector::RightVector,12.*Edge+6.*Across-6.*M.stride)*Turn(FVector::ForwardVector,Lift);
    const FQuat Back=FQuat::Slerp(FQuat::Identity,Chest,.44);
    const FQuat Head=Turn(FVector::UpVector,M.look)*Turn(FVector::RightVector,18.*Edge+5.*Across)*
        Turn(FVector::ForwardVector,7.*Tuck+5.*Open+4.*Flight+4.*Follow-2.*M.push);
    auto Rotate=[&](FName Name,const FQuat& Inherited,const FQuat& Delta){
        const int32 Index=Mesh->GetBoneIndex(Name);
        if(Index==INDEX_NONE)return;
        const auto Parent=Mesh->GetSocketTransform(Mesh->GetParentBone(Name),RTS_Component).GetRotation();
        auto& Bone=Mesh->BoneSpaceTransforms[Index];
        Bone.SetRotation((Parent.Inverse()*Inherited.Inverse()*Delta*Parent*Bone.GetRotation()).GetNormalized());
    };
    Rotate(TEXT("rkn_c"),FQuat::Identity,Back);
    Rotate(TEXT("brs_c"),Back,Chest);
    Rotate(TEXT("hls_1_c"),Chest,Head);

    for(bool Right:{false,true}){
        const double Side=Right?1.:-1.;
        const FName Hip=Right?TEXT("hft_r"):TEXT("hft_l"),Knee=Right?TEXT("kni_r"):TEXT("kni_l");
        const FName Foot=RacerAnkle(Mesh,Right);
        auto At=[&](FName Joint){return Mesh->GetSocketTransform(Joint,RTS_Component).GetLocation();};
        // +X is the left of the imported rig. The shared boot-centering
        // pass moves the hips over the supporting ski as the other trails.
        const double Kick=FMath::Max(0.,M.stride*Side);
        // The outside leg reaches down the hill while the inside boot
        // leads. The knee follows the edge instead of rotating the trunk.
        const double Loaded=FMath::Max(0.,-Side*Across);
        const double Short=FMath::Max(0.,Side*Across);
        const FVector Step(-Side*(31.*Kick+4.*Loaded+5.*Short),-18.*Kick+6.*Short-2.*Loaded,0.);
        const FVector ShinGuide=At(Knee)-At(Hip)+FVector(-Side*8.*Kick-6.*Across,7.*Short,0.);
        if(!Shift.IsNearlyZero(.01)||!Step.IsNearlyZero(.01))
            Reach(Mesh,Hip,Knee,Foot,At(Foot)-Shift+Step,ShinGuide,true);

        const FName Shoulder=Right?TEXT("slt_2_r"):TEXT("slt_2_l");
        const FName Elbow=Right?TEXT("elb_1_r"):TEXT("elb_1_l"),Grip=HandAnchor(Mesh,Right);
        const FVector Start=At(Shoulder);
        // Reach in the rotated chest frame, then solve on the still-cached
        // sampled pose. One hierarchy refresh propagates all corrections.
        FVector Hand=Chest.RotateVector(At(Grip)-Start);
        const double Inside=M.inside(Side)*Contact,Outside=M.outside(Side)*Contact;
        Hand=FMath::Lerp(Hand,FVector(Side*11.,34.,-4.),Tuck*.88);
        Hand=FMath::Lerp(Hand,FVector(-Side*18.,17.,-43.),Inside);
        Hand=FMath::Lerp(Hand,FVector(-Side*10.,38.,-13.),Outside);
        // Keep both wrists in front through the crest. Open from the
        // narrow flight position while the legs reach for the slope.
        const FVector AirHand(Side*(8.-21.*M.prepare),39.+3.*M.prepare,-13.-6.*M.prepare);
        Hand=FMath::Lerp(Hand,AirHand,Flight);
        Hand=FMath::Lerp(Hand,FVector(Side*9.,40.,-2.),FoldLegs*.85);
        Hand=FMath::Lerp(Hand,FVector(-Side*15.,43.,-8.),M.absorb*.85);
        FVector Guide(-Side*(.64+.50*Inside),-.72,-1.);
        const double PushBlend=ease(M.push*2.35);
        if(PushBlend>0.){
            const double Sweep=3.21*M.push;
            const FVector Stroke(-Side*(17.+9.*M.push),47.*std::cos(Sweep)-Side*5.*M.stride,
                                 -43.*std::sin(Sweep)-6.+Side*4.*M.stride);
            Hand=FMath::Lerp(Hand,Stroke,PushBlend);
            // Rotate the bend plane with the stroke. A fixed pole vector
            // becomes parallel to the forearm on the backswing and flips.
            const FVector SwingGuide(-Side*.68,Stroke.Z/46.,-Stroke.Y/46.);
            Guide=FMath::Lerp(Guide,SwingGuide,PushBlend);
        }
        const double Controlled=FMath::Max3(Open,Tuck,FMath::Max(Flight,FoldLegs));
        const double Blend=FMath::Max3(Controlled,M.absorb,PushBlend);
        if(Blend>0.){
            const FVector Bend=FMath::Lerp((At(Elbow)-Start).GetSafeNormal(),Chest.UnrotateVector(Guide),Blend);
            Reach(Mesh,Shoulder,Elbow,Grip,Start+Chest.UnrotateVector(Hand),Bend,false);
        }
    }
    Mesh->MarkRefreshTransformDirty();
    Mesh->RefreshBoneTransforms();
}

// The remaster's jaw and lip joints are direct children of the head. Convert
// anatomical directions from the bind pose, independent of animated head roll.
FVector ApplyExpression(UPoseableMeshComponent* Mesh,const alpin::Expression& Pose){
    static const FName HeadName(TEXT("hls_1_c")),JawName(TEXT("kfr_c"));
    static const FName LeftName(TEXT("mnd_l")),RightName(TEXT("mnd_r"));
    const int32 Head=Mesh->GetBoneIndex(HeadName),Jaw=Mesh->GetBoneIndex(JawName);
    const int32 Left=Mesh->GetBoneIndex(LeftName),Right=Mesh->GetBoneIndex(RightName);
    if(Head==INDEX_NONE||Jaw==INDEX_NONE||Left==INDEX_NONE||Right==INDEX_NONE)return FVector::ZeroVector;
    const auto& Ref=Mesh->GetSkinnedAsset()->GetRefSkeleton();
    FQuat Rest=FQuat::Identity;
    for(int32 I=Head;I!=INDEX_NONE;I=Ref.GetParentIndex(I))
        Rest=Ref.GetRefBonePose()[I].GetRotation()*Rest;
    const FVector Across=Rest.UnrotateVector(FVector::ForwardVector);
    const FVector Up=Rest.UnrotateVector(FVector::UpVector);
    auto& Bones=Mesh->BoneSpaceTransforms;
    auto& Chin=Bones[Jaw];
    // The exported jaw weights overlap along the lip seam. Keep the joint's
    // motion small and distribute the remaining excursion with a continuous
    // rest-space mask on the skin material, including the reduced LODs.
    const double Angle=FMath::DegreesToRadians(Pose.jawDegrees);
    const FQuat Hinge(Across,-FMath::Min(Angle*.12,.008));
    Chin.SetRotation((Hinge*Chin.GetRotation()).GetNormalized());
    Bones[Left].AddToTranslation(Up*Pose.lift+Across*Pose.width);
    Bones[Right].AddToTranslation(Up*Pose.lift-Across*Pose.width);
    return Rest.UnrotateVector(FVector(0.,-2.6,-9.6))*std::sin(Angle);
}

void SetRaceSkin(UPoseableMeshComponent* Mesh){
    for(int32 Slot=0;Slot<Mesh->GetNumMaterials();++Slot){
        const auto* Original=Mesh->GetMaterial(Slot);
        if(!Original)continue;
        FString Variant=Original->GetName();
        if(!Variant.RemoveFromStart(TEXT("M_2027_Face_")))continue;
        const FString Name=TEXT("M_RaceSkin_")+Variant;
        const FString Path=TEXT("/Game/SC16Rider/Remaster2027/Materials/")+Name+TEXT(".")+Name;
        if(auto* Skin=LoadObject<UMaterialInterface>(nullptr,*Path,nullptr,LOAD_NoWarn)){
            Mesh->SetMaterial(Slot,Skin);
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SKIN slot=%d material=%s"),Slot,*Name);
        }else UE_LOG(LogTemp,Warning,TEXT("Missing %s, keeping original face"),*Path);
    }
}

struct FVisualSet {
    USkeletalMesh* Asset=nullptr;
    UAnimSequence* Animations[UE_ARRAY_COUNT(ClipNames)]{};
    bool Load(const FString& Name){
        const FString Folder=Name==TEXT("AlpinRacer")?TEXT("/Game/AlpinKit/Athlete/AlpinRacer/SkeletalMeshes/"):
            (RacingMode::Legacy()?FString(TEXT("/Game/LegacySC16/SC16Rider/")):FString(TEXT("/Game/SC16Rider/")))+Name+TEXT("/SkeletalMeshes/");
        auto Path=[&](const FString& Item){return Folder+Item+TEXT(".")+Item;};
        Asset=LoadObject<USkeletalMesh>(nullptr,*Path(Name));
        if(!Asset)return false;
        for(int32 I=0;I<UE_ARRAY_COUNT(ClipNames);++I){
            UAnimSequence* A=LoadObject<UAnimSequence>(nullptr,*Path(Name+ClipNames[I]));
            if(!A||A->GetSkeleton()!=Asset->GetSkeleton()||A->GetPlayLength()<=0.f)return false;
            Animations[I]=A;
        }
        return true;
    }
};
}

FName RacerAnkle(const UPoseableMeshComponent* Mesh,bool Right){
    if(IsOriginalRig(Mesh))return Right?TEXT("frs_r"):TEXT("frs_l");
    return Right?TEXT("foot_R"):TEXT("foot_L");
}

UPoseableMeshComponent* CreateRacerVisual(AActor* Owner,FAlpinMotionBank& Clips,const TCHAR* OverrideRider){
    FString Rider;
    FParse::Value(FCommandLine::Get(),TEXT("Rider="),Rider);
    if(OverrideRider)Rider=OverrideRider;
    if(RacingMode::Legacy()&&Rider.Equals(TEXT("Alpin"),ESearchCase::IgnoreCase))Rider=TEXT("Classic");
    const TCHAR* Name=Rider.Equals(TEXT("Sport"),ESearchCase::IgnoreCase)?TEXT("SC16Sport"):
        Rider.Equals(TEXT("Woman"),ESearchCase::IgnoreCase)?TEXT("SC16Woman"):
        Rider.Equals(TEXT("Alpin"),ESearchCase::IgnoreCase)?TEXT("AlpinRacer"):TEXT("SC16Rider");
    FVisualSet Set;
    if(!Set.Load(Name)){
        if(OverrideRider||RacingMode::Remaster()||RacingMode::Legacy()||Rider.Equals(TEXT("Alpin"),ESearchCase::IgnoreCase)||!Set.Load(TEXT("AlpinRacer")))return nullptr;
    }
    USkeletalMesh* Asset=Set.Asset;
    UE_LOG(LogTemp,Display,TEXT("ALPIN_RIDER_MESH name=%s lods=%d"),*Asset->GetName(),Asset->GetLODNum());
    Clips.Reset();
    // Sample the ten authored clips once. Each pose contains parent-relative
    // joint transforms so blending preserves the lengths of the limbs.
    auto* Sampler=NewObject<USkeletalMeshComponent>(Owner);
    Sampler->SetSkeletalMesh(Asset);
    Sampler->SetVisibility(false);
    Sampler->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sampler->SetCanEverAffectNavigation(false);
    Sampler->RegisterComponent();
    Sampler->SetComponentTickEnabled(false);
    Sampler->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    auto* Mesh=NewObject<UPoseableMeshComponent>(Owner,OverrideRider?NAME_None:FName(TEXT("AlpinRacerVisual")));
    Mesh->SetSkinnedAssetAndUpdate(Asset);
    if(!RacingMode::Legacy())SetRaceSkin(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetupAttachment(Owner->GetRootComponent());
    Mesh->RegisterComponent();
    for(UAnimSequence* A:Set.Animations){
        Sampler->PlayAnimation(A,false);
        Sampler->SetPlayRate(0.f);
        const int32 Count=FMath::Max(1,FMath::RoundToInt(A->GetPlayLength()*30.f));
        auto& Clip=Clips.AddDefaulted_GetRef();
        for(int32 I=0;I<=Count;++I){
            Sampler->SetPosition(A->GetPlayLength()*I/Count,false);
            Sampler->TickAnimation(0.f,false);
            Sampler->RefreshBoneTransforms();
            Clip.Add(Sampler->GetBoneSpaceTransforms());
            if(Clip.Last().Num()!=Mesh->GetNumBones()){
                Clips.Reset();break;
            }
        }
        if(!Clips.Num())break;
    }
    Sampler->DestroyComponent();
    const bool Anchors=Mesh->GetBoneIndex(RacerAnkle(Mesh,false))!=INDEX_NONE && Mesh->GetBoneIndex(RacerAnkle(Mesh,true))!=INDEX_NONE
        && Mesh->GetBoneIndex(HandAnchor(Mesh,false))!=INDEX_NONE && Mesh->GetBoneIndex(HandAnchor(Mesh,true))!=INDEX_NONE;
    UE_LOG(LogTemp,Display,TEXT("ALPIN_ATHLETE clips=%d bones=%d anchors=%d model=%s slots=%d"),Clips.Num(),Mesh->GetNumBones(),
        int32(Anchors),*Asset->GetName(),Mesh->GetNumMaterials());
    if(!Anchors||Clips.Num()!=UE_ARRAY_COUNT(ClipNames)){Mesh->DestroyComponent();return nullptr;}
    return Mesh;
}

bool UpdateRacerVisual(UPoseableMeshComponent* Mesh,const FAlpinMotionBank& Clips,const alpin::State& S,
                       const alpin::Expression& Face,double ResultSeconds,const alpin::RiderMotion* Motion){
    if(!IsValid(Mesh) || Clips.Num()!=UE_ARRAY_COUNT(ClipNames))return false;
    auto& Bones=Mesh->BoneSpaceTransforms;
    if(Bones.Num()!=Clips[0][0].Num())return false;
    auto Layer=[&](int32 Index,double Phase,double Weight=1.){
        if(Weight<=0.)return;
        const auto& Clip=Clips[Index];
        const int32 End=Clip.Num()-1;
        double Frame=Phase<0.?std::fmod(S.tick*30./alpin::Hz,double(End)):alpin::clamp(Phase,0.,1.)*End;
        const int32 A=FMath::Min(int32(Frame),End-1);
        for(int32 B=0;B<Bones.Num();++B){
            FTransform Sample;
            Sample.Blend(Clip[A][B],Clip[A+1][B],Frame-A);
            if(Weight>=1.)Bones[B]=Sample;
            else Bones[B].BlendWith(Sample,Weight);
        }
    };
    // All weights and phases derive from the current replay frame. Starting,
    // scrubbing and pausing never depend on the previous render frame.
    if(Motion)Layer(9,Motion->tuck(S.tuck));
    else if(S.tuck<.02)Layer(0,-1.);
    else if(S.tuck>.98)Layer(1,-1.);
    else Layer(9,S.tuck);
    const double Turn=alpin::clamp(std::abs(S.steer)/.88,0.,1.);
    const double SignedBank=Motion?CarveBank(*Motion):S.steer;
    const double BankWeight=Motion?FMath::Abs(SignedBank):Turn*Turn*(3.-2.*Turn);
    Layer(SignedBank<0?2:3,Motion?.5:-1.,BankWeight);
    // Leg extension can precede the torso. Blend only the lower chains
    // into the measured tuck phase, leaving the upper-body clip intact.
    if(S.modern.initialized&&S.grounded){
        const double KneeTuck=alpin::clamp(1.-S.modern.legExtension+.18*S.modern.flexion,0.,1.);
        // The physical leg actuator initializes over the first 17 ticks.
        const double Blend=alpin::clamp(3.*FMath::Abs(KneeTuck-S.tuck),0.,1.)*(1.-.55*Turn)*
            (Motion?1.-Motion->rise:1.)*
            alpin::rider::ease((S.tick-8.)/16.);
        if(Blend>.001){
            const auto& TuckClip=Clips[9];
            const double Frame=KneeTuck*(TuckClip.Num()-1);
            const int32 Lo=FMath::Min(int32(Frame),TuckClip.Num()-2);
            for(bool Right:{false,true}){
                FName Joint=RacerAnkle(Mesh,Right);
                for(int32 Link=0;Link<3&&!Joint.IsNone();++Link){
                    const int32 Index=Mesh->GetBoneIndex(Joint);
                    if(!Bones.IsValidIndex(Index))break;
                    FTransform Sample;
                    Sample.Blend(TuckClip[Lo][Index],TuckClip[Lo+1][Index],Frame-Lo);
                    Bones[Index].BlendWith(Sample,Blend);
                    Joint=Mesh->GetParentBone(Joint);
                }
            }
        }
    }
    if(Motion){
        using alpin::rider::ease;
        const double Air=Motion->flight;
        if(Air>0.){
            // Preserve the launch pose across first contact. The landing clip
            // follows the measured touchdown time even on a short hop.
            // The first takeoff key is a full tuck, even on an upright
            // approach. Carry the actual posture over the lip and phase
            // the flight in as the athlete pulls the skis up.
            const double Mix=ease(Air/.24)*(1.-ease((Motion->landing-.14)/.86));
            Layer(4,Air/.26,Mix*.38);
            Layer(5,-1.,Mix*.88*ease((Air-.05)/.25));
            Layer(6,.12*Motion->prepare+.88*ease(Motion->landing),
                  Mix*.92*FMath::Max(Motion->prepare,ease(Motion->landing/.25)));
        }
    }else if(!S.grounded){
        Layer(4,S.air/.17,alpin::clamp(S.air/.06,0.,1.));
        Layer(5,-1.,alpin::clamp((S.air-.12)/.08,0.,1.));
        if(S.modern.initialized)Layer(7,.5,.5*S.modern.flexion);
    }else if(S.impact>.005){
        if(S.impact>.22)Layer(6,.5-.4*S.impact,alpin::clamp((S.impact-.22)*4.,0.,1.));
        Layer(7,1.-alpin::clamp(S.impact*2.,0.,.55),alpin::clamp(S.impact*4.,0.,1.)*alpin::clamp((.47-S.impact)*4.,0.,1.));
    }
    // Ease out of the tuck on the result screen. The hands would otherwise
    // cover the mouth. The recorded finish pose and replay stay untouched.
    if(!RacingMode::Legacy() && S.done && ResultSeconds>0.)
        Layer(0,-1.,alpin::face::smooth(ResultSeconds/.42));
    const FVector JawDelta=RacingMode::Legacy()?FVector::ZeroVector:
        ApplyExpression(Mesh,Face);
    Mesh->MarkRefreshTransformDirty();
    Mesh->RefreshBoneTransforms();

    const bool RaceRig=IsOriginalRig(Mesh);
    if(RaceRig){
        const double Brake=S.grounded&&!S.crashed?S.brake*(1.-.6*Turn)*(1.-S.impact):0.;
        if(Brake>0.)ApplyBrakePose(Mesh,Brake);
    }
    if(Motion&&RaceRig){
        Ride(Mesh,S,*Motion);
    }else if(RaceRig){
        auto ApplyComponentDelta=[&](const FName BoneName,const FQuat& DeltaCS){
            const int32 Idx=Mesh->GetBoneIndex(BoneName);
            if(Idx==INDEX_NONE)return;
            const FName ParentName=Mesh->GetParentBone(BoneName);
            const FQuat ParentCS=ParentName!=NAME_None
                ?Mesh->GetSocketTransform(ParentName,RTS_Component).GetRotation()
                :FQuat::Identity;
            const FQuat CurCS=Mesh->GetSocketTransform(BoneName,RTS_Component).GetRotation();
            Bones[Idx].SetRotation((ParentCS.Inverse()*(DeltaCS*CurCS)).GetNormalized());
        };

        // 1. High-speed icy-piste suspension chatter on lower/upper spine (rkn_c, slt_c)
        const double Speed=S.measuredSpeed();
        if(S.grounded && Speed>16.){
            const double ChatterAmp=alpin::clamp((Speed-16.)/24.,0.,1.)*(0.65+0.35*Turn);
            const double WaveP=std::sin(S.x*2.45)*0.65+std::sin(S.x*5.90)*0.35;
            const double WaveR=std::cos(S.x*3.15)*0.60+std::sin(S.x*7.10)*0.40;
            const FQuat SpineChatter=FQuat(FVector::ForwardVector,FMath::DegreesToRadians(WaveP*1.25*ChatterAmp))
                *FQuat(FVector::RightVector,FMath::DegreesToRadians(WaveR*0.85*ChatterAmp));
            ApplyComponentDelta(TEXT("rkn_c"),SpineChatter);
            Mesh->MarkRefreshTransformDirty();
            Mesh->RefreshBoneTransforms();
        }

        // 2. Gate Apex Look-At + Carving Horizon Stabilization + Aero Tuck Chin Lift on head (hls_1_c)
        double LookYawDeg=S.steer*12.5;
        if(S.next>=0 && S.next<alpin::GateCount){
            const auto G=alpin::gate(S.next);
            const double DX=G.x-S.x,DY=G.y-S.y;
            const double Dist=std::hypot(DX,DY);
            const double Ahead=alpin::Original?DX*std::cos(S.yaw)+DY*std::sin(S.yaw):DX;
            if(Ahead>2. && Dist<110.){
                double RelYaw=std::atan2(DY,DX)-S.yaw;
                while(RelYaw>alpin::Pi)RelYaw-=2.*alpin::Pi;
                while(RelYaw<-alpin::Pi)RelYaw+=2.*alpin::Pi;
                const double GateWeight=alpin::clamp(1.-(Dist-18.)/92.,0.,1.);
                LookYawDeg=FMath::Lerp(LookYawDeg,FMath::RadiansToDegrees(RelYaw)*0.72,GateWeight*0.75);
            }
        }
        LookYawDeg=alpin::clamp(LookYawDeg,-20.,20.);
        // Counter-roll head slightly toward level horizon while carving hard (steer > 0 leans right -> +Y rolls left)
        const double CounterRollDeg=S.grounded?alpin::clamp(S.steer*13.5,-14.,14.):0.;
        // Lift chin gently in deep aero tuck so racer sights downhill through upper goggle visor
        const double ChinLiftDeg=alpin::clamp(S.tuck,0.,1.)*6.5+(S.grounded?0.:-4.0);
        const FQuat HeadDelta=
            FQuat(FVector::UpVector,FMath::DegreesToRadians(LookYawDeg))
            *FQuat(FVector::RightVector,FMath::DegreesToRadians(CounterRollDeg))
            *FQuat(FVector::ForwardVector,FMath::DegreesToRadians(ChinLiftDeg));
        ApplyComponentDelta(TEXT("hls_1_c"),HeadDelta);
        Mesh->MarkRefreshTransformDirty();
        Mesh->RefreshBoneTransforms();
    }

    // The UE import faces +Y, with the left foot on +X. Use both ski
    // contact points for banking and the ski direction for airborne pitch.
    const auto P=alpin::pose(S);
    auto Vec=[](alpin::V V){return FVector(V.x,V.y,V.z);};
    const FVector Along=Vec(P.tips[0]+P.tips[1]-P.tails[0]-P.tails[1])-FVector(0,0,.11);
    const FVector Across=Vec(P.feet[1]-P.feet[0]);
    const FQuat Base=FRotationMatrix::MakeFromXY(Along,Across).ToQuat();
    const FQuat Rotation=Base*FRotator(0,-90,0).Quaternion();
    const FVector Boots=(Mesh->GetBoneLocation(RacerAnkle(Mesh,false),EBoneSpaces::ComponentSpace)
        +Mesh->GetBoneLocation(RacerAnkle(Mesh,true),EBoneSpaces::ComponentSpace))*.5;
    // The supplied boots measure 11 cm in a tuck and about 9.5 cm on edge.
    // The sole rolls over its outer rim partway through the edge transition.
    const FVector Contact=Vec(P.feet[0]+P.feet[1])*50.;
    const double Bank=S.grounded?BankWeight:0.;
    const double Ankle=3.7+(RaceRig?11.+4.4*Bank-6.*Bank*Bank:10.+std::abs(S.steer));
    const FVector Origin=Contact+Base.GetUpVector()*Ankle-Rotation.RotateVector(Boots);
    Mesh->SetWorldLocationAndRotation(Origin,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
    if(!JawDelta.IsZero()){
        const FTransform Head=Mesh->GetSocketTransform(TEXT("hls_1_c"));
        Mesh->SetCustomPrimitiveDataVector3(0,Head.TransformVectorNoScale(JawDelta));
    }
    return true;
}

bool GetRacerHandPositions(const UPoseableMeshComponent* Mesh,FVector& Left,FVector& Right){
    if(!IsValid(Mesh))return false;
    Left=Mesh->GetBoneLocation(HandAnchor(Mesh,false),EBoneSpaces::WorldSpace);
    Right=Mesh->GetBoneLocation(HandAnchor(Mesh,true),EBoneSpaces::WorldSpace);
    return true;
}
