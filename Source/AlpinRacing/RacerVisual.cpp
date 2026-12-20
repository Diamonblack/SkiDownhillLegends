#include "RacerVisual.h"
#include "RacingMode.h"
#include "Core/RacerExpression.h"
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
                       const alpin::Expression& Face,double ResultSeconds){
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
    if(S.tuck<.02)Layer(0,-1.);
    else if(S.tuck>.98)Layer(1,-1.);
    else Layer(9,S.tuck);
    const double Turn=alpin::clamp(std::abs(S.steer)/.88,0.,1.);
    Layer(S.steer<0?2:3,-1.,Turn*Turn*(3.-2.*Turn));
    // Leg extension can precede the torso. Blend only the lower chains
    // into the measured tuck phase, leaving the upper-body clip intact.
    if(S.modern.initialized&&S.grounded){
        const double KneeTuck=alpin::clamp(1.-S.modern.legExtension+.18*S.modern.flexion,0.,1.);
        const double Blend=alpin::clamp(3.*FMath::Abs(KneeTuck-S.tuck),0.,1.)*(1.-.55*Turn);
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
    if(!S.grounded){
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

    // Phase 2 Procedural Athlete Micro-Dynamics (100% deterministic & replay-safe;
    // operates strictly above pelvis bkn_c so ankle/ski binding anchors frs_l/r remain exact).
    if(IsOriginalRig(Mesh)){
        // Ease the extension away during hard edging and landing compression.
        const double Brake=S.grounded&&!S.crashed?S.brake*(1.-.6*Turn)*(1.-S.impact):0.;
        if(Brake>0.)ApplyBrakePose(Mesh,Brake);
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
    const double Bank=S.grounded?Turn*Turn*(3.-2.*Turn):0.;
    const double Ankle=3.7+(IsOriginalRig(Mesh)?11.+4.4*Bank-6.*Bank*Bank:10.+std::abs(S.steer));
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
