#include "ModernCourse.h"
#include "AlpinMode.h"
#include "RacingMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace ModernCourse {
static FVector Metres(alpin::sc::Vec V){return {V.z,V.x,V.y};}

bool Enabled(){
    return alpin::Original&&!RacingMode::Legacy()&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinBasicWorld"))
        &&!FParse::Param(FCommandLine::Get(),TEXT("SC16Native"))&&!FParse::Param(FCommandLine::Get(),TEXT("SC16ImpactTest"));
}

void Projection::Init(const alpin::tracks::Track& Track){
    Samples.Reserve(int32(Track.curve.size()));
    for(const auto& Sample:Track.curve){
        const int32 I=Samples.Num();
        const FVector P=Metres(Sample.point);
        Samples.Add({P,Metres(Track.orientation(float(I)).right)});
        Cells.FindOrAdd(Cell(P)).Add(I);
    }
}
FVector2D Projection::UV(const FVector& Cm,FVector& Tangent) const{
    const FVector P=Cm*.01;
    const auto Key=Cell(P);
    double Best=DBL_MAX;
    int32 Nearest=-1;
    auto Consider=[&](int32 I){
        const double D=FVector::DistSquared(P,Samples[I].Point);
        if(D<Best){Best=D;Nearest=I;}
    };
    for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y)
        if(const auto* Indices=Cells.Find(Key+FIntPoint(X,Y)))for(int32 I:*Indices)Consider(I);
    if(Nearest<0)for(int32 I=0;I<Samples.Num();I+=8)Consider(I);
    const int32 A=FMath::Max(Nearest-1,0),B=FMath::Min(Nearest+1,Samples.Num()-1);
    Tangent=(Samples[B].Point-Samples[A].Point).GetSafeNormal();
    const auto& Frame=Samples[Nearest];
    return {Nearest+FVector::DotProduct(P-Frame.Point,Tangent),FVector::DotProduct(P-Frame.Point,Frame.Right)};
}
void Snow::Load(AActor* Owner,int32 Weather){
    auto LoadSurface=[](const TCHAR* Name){
        const FString Path=FString::Printf(TEXT("/Game/SC16World2027/Piste/%s.%s"),Name,Name);
        return LoadObject<UMaterialInterface>(nullptr,*Path,nullptr,LOAD_NoWarn);
    };
    auto* Base=LoadSurface(TEXT("M_Piste2027_Race_SC16"));
    Rough=LoadSurface(TEXT("M_Piste2027_Rough_SC16"));
    Side=LoadSurface(TEXT("M_Piste2027_Side"));
    if(!Base||!Rough||!Side){Rough=Side=nullptr;return;}
    Race=UMaterialInstanceDynamic::Create(Base,Owner);
    // Keep the actual course markings. The training shader draws fixed-width lines.
    Race->SetScalarParameterValue(TEXT("BlueDyeIntensity"),0.f);
    Adjust(Race,Weather);
}
void Snow::Adjust(UMaterialInstanceDynamic* Material,int32 Weather){
    if(!Material)return;
    const bool Ice=Weather==1||Weather==3;
    Material->SetScalarParameterValue(TEXT("IceIntensity"),Ice?1.32f:Weather==2?.48f:1.f);
    Material->SetScalarParameterValue(TEXT("CorduroyStrength"),Ice?.85f:Weather==2?1.15f:1.f);
    Material->SetVectorParameterValue(TEXT("RegionTint"),Ice?FLinearColor(.89f,.96f,1.05f):FLinearColor::White);
}
UInstancedStaticMeshComponent* Instances(AActor* Owner,const TCHAR* Folder,const TCHAR* Name,int32 Cull){
    const FString Path=FString::Printf(TEXT("/Game/SC16World2027/%s/%s/%s/StaticMeshes/%s.%s"),Folder,Name,Name,Name,Name);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn);
    if(!Mesh)return nullptr;
    auto* Component=NewObject<UInstancedStaticMeshComponent>(Owner);
    Component->SetupAttachment(Owner->GetRootComponent());
    Component->SetStaticMesh(Mesh);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCullDistances(Cull*4/5,Cull);
    Component->RegisterComponent();
    return Component;
}
}

void AAlpinRacer::UploadGates(UInstancedStaticMeshComponent* GateRedISM,UInstancedStaticMeshComponent* GateBlueISM,
                              const TArray<FTransform>& GateRedXforms,const TArray<FTransform>& GateBlueXforms){
    if(!GateRedISM&&!GateBlueISM)return;
    auto* GateHardware=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16World2027/Materials/M_Gate2027_Hardware.M_Gate2027_Hardware"));
    for(auto* Gates:{GateRedISM,GateBlueISM}){
        if(!Gates)continue;
        Gates->SetNumCustomDataFloats(11);
        for(int32 Slot=0;Slot<Gates->GetNumMaterials();++Slot){
            auto* Material=Gates->GetMaterial(Slot);
            if(GateHardware && Material && Material->GetName().Contains(TEXT("Hardware")))
                Gates->SetMaterial(Slot,GateHardware);
        }
    }
    if(GateRedISM)GateRedISM->AddInstances(GateRedXforms,false,true,false);
    if(GateBlueISM)GateBlueISM->AddInstances(GateBlueXforms,false,true,false);
    for(const auto& Wing:GateWings){
        const FVector B=Wing.Rest.GetTranslation(),D=Wing.Span,U=Wing.Rest.GetRotation().GetUpVector();
        const float Frame[]={float(B.X),float(B.Y),float(B.Z),float(D.X),float(D.Y),float(D.Z),
            float(U.X),float(U.Y),float(U.Z),0.f,0.f};
        Wing.Mesh->SetCustomData(Wing.Index,MakeArrayView(Frame),false);
    }
    if(GateRedISM)GateRedISM->MarkRenderStateDirty();
    if(GateBlueISM)GateBlueISM->MarkRenderStateDirty();

}

bool AAlpinRacer::BuildOriginalGates(){
    using namespace ModernCourse;
    if(!Enabled())return false;
    auto* Red=Instances(this,TEXT("Course"),TEXT("SM_RaceGate_Red_2027"),120000);
    auto* Blue=Instances(this,TEXT("Course"),TEXT("SM_RaceGate_Blue_2027"),120000);
    if(!Red||!Blue)return false;
    auto* Twigs=Instances(this,TEXT("Course"),TEXT("SM_SpruceBough_2027"),72000);
    TArray<FTransform> R,B,Green;
    GateWings.Reset();
    FRandomStream Random(202709);
    for(int32 I=0;I<alpin::GateCount;++I){
        const auto& Pair=alpin::Original->flags[I];
        auto* Mesh=I%2?Blue:Red;
        auto& Dest=I%2?B:R;
        const double Axis=Mesh->GetStaticMesh()->GetBounds().Origin.Y<0.?-1.:1.;
        for(int32 Sign:{-1,1}){
            const auto Inner=Sign<0?Pair.left:Pair.right;
            // The timing endpoints sit near the lower hem, about 80 cm above
            // the piste. Project both feet separately, preserving their XY.
            FVector Base=Metres(Inner);
            const auto Foot=alpin::Original->piste.ground(Inner,6.f);
            Base.Z=Foot.material<0?Base.Z-.8:Foot.height;
            const FVector Out=(Metres(Pair.right)-Metres(Pair.left)).GetSafeNormal2D()*Sign;
            const FVector End=Base+Out*1.48;
            const auto Ground=alpin::Original->piste.ground({float(End.Y),float(End.Z),float(End.X)},4.f);
            const double Rise=Ground.material<0?0.:Ground.height-Base.Z;
            const FVector Span(Out.X*148.,Out.Y*148.,Rise*100.);
            const FQuat Rotation=FRotationMatrix::MakeFromYZ(Span*Axis,FVector::UpVector).ToQuat();
            Dest.Emplace(Rotation,Base*100.,FVector(1.,Span.Size()/148.,1.));
            GateWings.Add(FGateWing{Mesh,Dest.Num()-1,Dest.Last(),Span});
            if(Twigs&&Ground.material>=0){
                const FVector Root=Base*100.+Span+Out*17.-FVector(0,0,6);
                Green.Emplace(FRotator(20.,Random.FRandRange(0,360),0),Root,FVector(.76));
            }
        }
    }
    UploadGates(Red,Blue,R,B);
    if(Twigs)Twigs->AddInstances(Green,false,true,false);
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_GATES2027 wings=%d boughs=%d"),GateWings.Num(),Green.Num());
    return true;
}
