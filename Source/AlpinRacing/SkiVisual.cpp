#include "SkiVisual.h"
#include "RacingMode.h"
#include "RacerVisual.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Math/RotationMatrix.h"

namespace {
FVector CM(alpin::V P){return FVector(P.x*100.,P.y*100.,P.z*100.);}

// Local ski coordinates in cm. +Y points towards the shovel, +Z through the boot.
// The two ski_positionFix transforms are expressed in the imported frs bone frames.
const FTransform& Attachment(int32 Side){
    static const FTransform Attachments[]={
        FTransform(FQuat(.54767625486,.54840051088,.44695671546,.44669597494),
                   FVector(-10.59334427,.05838889,1.26687009)),
        FTransform(FQuat(.54815643071,.54791932343,.44640048561,.44725333865),
                   FVector(-10.59070453,-.00029754,1.27513465))
    };
    return Attachments[Side];
}

bool HasBootSockets(const UPoseableMeshComponent* Mesh){
    static const FName Left(TEXT("frs_l"));
    return Mesh && Mesh->GetBoneIndex(Left)!=INDEX_NONE;
}
FTransform Binding(const UPoseableMeshComponent* Mesh,int32 Side){
    return Attachment(Side)*Mesh->GetSocketTransform(RacerAnkle(Mesh,Side!=0),RTS_World);
}

// Low points of mesh 212 at each cross section. Test the running surface and both edges.
// A turned-up tip is already part of the mesh, so it gets no artificial pitch offset.
double SnowGap(const FTransform& T){
    struct FCrossSection {double Y,Depth,Width;};
    constexpr FCrossSection Sections[]={
        {-69,3.26,4.48},{-61,3.27,4.32},{-44,3.30,3.84},{-19,3.34,3.37},
        {11,3.38,3.22},{39,3.42,3.35},{60,3.46,3.69},{77,3.48,4.14},
        {93,3.51,4.59},{106,3.48,4.92},{111,3.34,5.04}};
    double Gap=1.e12;
    auto Probe=[&](double X,double Y,double Z){
        const auto P=T.TransformPosition(FVector(X,Y,Z));
        Gap=FMath::Min(Gap,P.Z-100.*alpin::height(P.X*.01,P.Y*.01));
    };
    for(const auto& Slice:Sections){
        Probe(0.,Slice.Y,-Slice.Depth);
        for(double Sign:{-1.,1.}){
            Probe(Sign*.75*Slice.Width,Slice.Y,.26-Slice.Depth);
            Probe(Sign*Slice.Width,Slice.Y,1.-Slice.Depth);
        }
    }
    return Gap;
}
}

UStaticMesh* LoadRaceSki(){
    if(RacingMode::Legacy())return LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/LegacySC16/SC16Equipment/Skis/SM_SkiSC16/StaticMeshes/SM_SkiSC16.SM_SkiSC16"));
    return LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/SC16Equipment/Skis/SM_SkiSC16/StaticMeshes/SM_SkiSC16.SM_SkiSC16"),nullptr,LOAD_NoWarn);
}

UStaticMesh* LoadRacePole(){
    return LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/SC16Equipment/Poles/SM_PoleSC16/StaticMeshes/SM_PoleSC16.SM_PoleSC16"),nullptr,LOAD_NoWarn);
}

void FitRaceSkis(UPoseableMeshComponent* Athlete,const alpin::State& S,const alpin::Pose& Pose,
                 UStaticMeshComponent* Left,UStaticMeshComponent* Right,double Stride){
    const bool Anchored=HasBootSockets(Athlete);
    const FVector Along=(CM(Pose.tips[0]+Pose.tips[1]-Pose.tails[0]-Pose.tails[1])-FVector(0,0,11)).GetSafeNormal();
    const FQuat Ground=FRotationMatrix::MakeFromXY(Along,CM(Pose.feet[1]-Pose.feet[0])).ToQuat();
    const FVector Up=Ground.GetUpVector(),Across=Ground.GetRightVector();
    FTransform Skis[2];double Lift[2]{};
    for(int32 I=0;I<2;++I){
        if(Anchored){
            Skis[I]=Binding(Athlete,I);
        }else{
            FVector Anchor=CM(Pose.feet[I])+Up*3.65;
            if(Athlete)Anchor=Athlete->GetBoneLocation(RacerAnkle(Athlete,I!=0),EBoneSpaces::WorldSpace)-Up*10.;
            const FVector Normal=(Up+Across*(S.steer*(S.grounded?.84:.08))).GetSafeNormal();
            Skis[I]=FTransform(FRotationMatrix::MakeFromYZ(Along,Normal).ToQuat(),Anchor);
        }
    }
    // Preserve the stance and inside-foot lead from the animation. Limit the
    // braking wedge so the two shovels cannot pass through one another.
    const double Span=FVector::DotProduct(Skis[1].GetLocation()-Skis[0].GetLocation(),Across);
    const double Convergence=FMath::Clamp((Span-13.)/240.,0.,.115)*S.brake;
    for(int32 I=0;I<2;++I){
        const double Sign=I?1.:-1.;
        auto& T=Skis[I];
        if(S.grounded){
            // Only the pushing ski turns outward. Limit toe-out by the
            // available space between the tails, even on a narrow stance.
            const double Skate=FMath::Min(.235*FMath::Max(0.,Sign*Stride),FMath::Max(0.,(Span-14.)/86.));
            FVector Dir=(Along+Across*(Sign*(Skate-Convergence))).GetSafeNormal();
            const auto P=T.GetLocation();
            const FVector A=P-Dir*68.,B=P+Dir*98.;
            Dir.Z=100.*(alpin::height(B.X*.01,B.Y*.01)-alpin::height(A.X*.01,A.Y*.01))/166.;
            T.SetRotation(FRotationMatrix::MakeFromYZ(Dir.GetSafeNormal(),T.GetUnitAxis(EAxis::Z)).ToQuat());
        }
        // Each side contacts its own patch of snow. In the air only prevent
        // penetration at the takeoff lip and at first contact on landing.
        Lift[I]=.32-SnowGap(T);
        if(!S.grounded)Lift[I]=FMath::Max(0.,Lift[I]);
        T.AddToTranslation(FVector(0,0,Lift[I]));
    }
    if(Anchored){
        Athlete->AddWorldOffset(FVector(0,0,.5*(Lift[0]+Lift[1])),false,nullptr,ETeleportType::TeleportPhysics);
        for(int32 I=0;I<2;++I){
            const FName Ankle=RacerAnkle(Athlete,I!=0);
            const auto Knee=Athlete->GetSocketTransform(Athlete->GetParentBone(Ankle),RTS_World);
            const FTransform Boot=Attachment(I).Inverse()*Skis[I];
            Athlete->BoneSpaceTransforms[Athlete->GetBoneIndex(Ankle)]=Boot.GetRelativeTransform(Knee);
        }
        Athlete->MarkRefreshTransformDirty();
        Athlete->RefreshBoneTransforms();
    }
    Left->SetWorldTransform(Skis[0],false,nullptr,ETeleportType::TeleportPhysics);
    Right->SetWorldTransform(Skis[1],false,nullptr,ETeleportType::TeleportPhysics);
}

void FSkiChecks::Sample(const UPoseableMeshComponent* Athlete,const alpin::State& S,
                        const UStaticMeshComponent* Left,const UStaticMeshComponent* Right){
    const FTransform Pair[]={Left->GetComponentTransform(),Right->GetComponentTransform()};
    const FVector Across(-std::sin(S.yaw),std::cos(S.yaw),0);
    for(double Y:{-74.,0.,117.}){
        const auto P=FVector(0,Y,0);
        const auto Span=Pair[1].TransformPosition(P)-Pair[0].TransformPosition(P);
        MinSpacingCM=FMath::Min(MinSpacingCM,Span.Dot(Across));
    }
    for(int32 I=0;I<2;++I){
        const auto& T=Pair[I];
        if(HasBootSockets(Athlete)){
            const auto A=Binding(Athlete,I);
            MaxBindingCM=FMath::Max(MaxBindingCM,FVector::Distance(T.GetLocation(),A.GetLocation()));
            MaxRotationDeg=FMath::Max(MaxRotationDeg,FMath::RadiansToDegrees(T.GetRotation().AngularDistance(A.GetRotation())));
        }
        const double Gap=SnowGap(T);
        MinClearanceCM=FMath::Min(MinClearanceCM,Gap);
        if(S.grounded){
            MaxContactCM=FMath::Max(MaxContactCM,FMath::Abs(Gap));
            MaxEdgeDeg=FMath::Max(MaxEdgeDeg,FMath::RadiansToDegrees(FMath::Asin(FMath::Abs(T.GetUnitAxis(EAxis::Z).Dot(Across)))));
        }
    }
    ++Samples;
}

bool FSkiChecks::Valid() const {
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SKI_CHECK samples=%d binding_cm=%.5f rotation_deg=%.5f min_span_cm=%.2f min_gap_cm=%.3f contact_cm=%.3f edge_deg=%.1f"),
        Samples,MaxBindingCM,MaxRotationDeg,MinSpacingCM,MinClearanceCM,MaxContactCM,MaxEdgeDeg);
    return Samples>0 && MaxBindingCM<.05 && MaxRotationDeg<.05 && MinSpacingCM>9. && MinClearanceCM>=-.02 && MaxContactCM<.6;
}

