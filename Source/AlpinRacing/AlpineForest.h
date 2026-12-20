#pragma once
#include "ModernCourse.h"
#include "Core/StelvioLifts.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Parse.h"

// Redistribute the existing planting points. The positions, lift clearances
// and random sequences used for other objects are independent of this palette.
namespace AlpineForest {
inline void Plant(AActor* Owner,const TArray<FTransform>& Points,int32 Seed,bool Middle,float Infill){
    struct FGroup {
        UStaticMesh* Mesh;
        int32 ClearSlot;
        TArray<FTransform> Instances;
    };
    TArray<FGroup> Groups;
    auto* Bare=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_ClearBranches.M_ClearBranches"),nullptr,LOAD_NoWarn);
    for(const TCHAR* Id:{TEXT("SM_spruce0"),TEXT("SM_pine0")}){
        const FString Name(Id);
        const FString Path=TEXT("/Game/Alpine/Winter/")+Name+TEXT("/")+Name+TEXT("/StaticMeshes/")+Name+TEXT(".")+Name;
        if(auto* Tree=LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn)){
            Groups.Add(FGroup{Tree,INDEX_NONE,{}});
            const int32 Slot=Tree->GetMaterialIndex(FName(TEXT("snow")));
            if(Bare&&Slot!=INDEX_NONE)Groups.Add(FGroup{Tree,Slot,{}});
        }
    }
    const int32 FirstPine=Groups.Num();
    for(const TCHAR* Path:ModernCourse::Pines2027)
        if(auto* Tree=LoadObject<UStaticMesh>(nullptr,Path,nullptr,LOAD_NoWarn))
            Groups.Add(FGroup{Tree,INDEX_NONE,{}});
    const int32 FirstFir=Groups.Num();
    if(auto* Fir=LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Alpine/ValleyFir/SM_ValleyFir.SM_ValleyFir"),nullptr,LOAD_NoWarn))
        Groups.Add(FGroup{Fir,INDEX_NONE,{}});
    const int32 FirGroup=Groups.Num()>FirstFir?FirstFir:INDEX_NONE;
    if(!Groups.Num())return;
    const bool StelvioPalette=alpin::isStelvio()&&Infill>0.f;
    FRandomStream Rand(Seed+(Middle?99:41));
    int32 Cleared=0,Remastered=0,Firs=0,Excluded=0;
    for(const auto& P:Points){
        const FVector Base=P.GetLocation();
        const double X=Base.X*.01,Y=Base.Y*.01;
        const double D=std::abs(Y-alpin::center(X));
        const double Patch=FMath::PerlinNoise2D(FVector2D(X*.019,Y*.018));
        // Favor natural, darker silhouettes while keeping some existing
        // species in every patch so the skyline does not repeat one crown.
        const double PineRatio=Middle?.24:(D<38.?.015:.055);
        const double FirRatio=Middle?.065:(D>130.?.075:.11);
        const bool ChooseFir=FirGroup!=INDEX_NONE&&(FirstFir==0||
            Rand.FRand()<FirRatio);
        const bool Remaster=!ChooseFir&&FirstFir>FirstPine&&(FirstPine==0||Rand.FRand()<PineRatio);
        int32 I;
        if(ChooseFir){
            I=FirGroup;
            ++Firs;
        }else if(Remaster){
            I=Rand.RandRange(FirstPine,FirstFir-1);
            ++Remastered;
        }else{
            // Use the higher-detail needles by the skier. Snow cover varies in
            // patches, with a higher chance of exposed branches lower down.
            I=Rand.RandRange(0,FirstPine-1);
            if(FirstPine==4){
                const double Thaw=StelvioPalette?
                    .96+.08*FMath::Clamp(X/alpin::Finish,0.,1.)+.45*Patch+.18*Infill:
                    .78+.15*FMath::Clamp(X/alpin::Finish,0.,1.)+.48*Patch+.14*Infill;
                I=(Rand.FRand()<.73f?0:2)+(Rand.FRand()<Thaw?1:0);
            }
            if(Groups[I].ClearSlot!=INDEX_NONE)++Cleared;
        }
        // Avoid isolated, sparse stems above the start skyline without
        // changing planting positions or consuming another random draw.
        const bool Crossing=StelvioPalette&&!Middle&&X>=665.&&X<990.;
        const bool DenseSpruce=StelvioPalette&&FirstPine==4&&(X<235.||Crossing)&&D<115.&&(ChooseFir||Remaster);
        if(DenseSpruce){
            I=1;
            if(ChooseFir)--Firs;else --Remastered;
            ++Cleared;
        }
        auto& Group=Groups[I];
        const FBox Bounds=Group.Mesh->GetBoundingBox();
        const double Height=FMath::Max(1.,Bounds.GetSize().Z);
        const double Size=P.GetScale3D().Z;
        const double S=DenseSpruce?FMath::Clamp(Size,.75,1.08)*1080./Height:ChooseFir?(StelvioPalette?FMath::Clamp(Size,.72,1.05)*1200.:Size*1450.)/Height:
            (Remaster?Size*1420./Height:Size);
        // Keep the narrow silhouettes along the nets and the gondola cut.
        const double Open=FMath::Clamp((D-24.)/13.,0.,1.)*
            FMath::Clamp((std::abs(Y-alpin::center(X)-37.5)-8.)/6.,0.,1.);
        const double Width=S*Rand.FRandRange(.82f,1.08f)*(1.+.21*Infill*Open);
        const FVector Root=Base-FVector(0,0,Bounds.Min.Z*S+(Middle?48.:0.));
        const FTransform Instance(P.GetRotation(),Root,FVector(Width,Width,S));
        if(StelvioPalette&&!Middle){
            // Some tree variants have off-centre pivots. Check the visible
            // envelope after assigning a species, preserving all random draws.
            const FBox Envelope=Bounds.TransformBy(Instance);
            const FVector Crown=Envelope.GetCenter()*.01;
            const FVector Extent=Envelope.GetExtent()*.01;
            const double Gap=FMath::Abs(Crown.Y-alpin::center(Crown.X));
            const bool Inside=Crossing&&Gap<19.+Extent.Y+Extent.X*.82;
            if(Inside||alpin::stelvio::liftCorridor(X,Y)||alpin::stelvio::liftCorridor(Crown.X,Crown.Y)){
                ++Excluded;
                continue;
            }
        }
        Group.Instances.Add(Instance);
    }
    int32 Used=0;
    const bool BatchForest=StelvioPalette&&!FParse::Param(FCommandLine::Get(),TEXT("StelvioForestBaseline"));
    for(auto& Group:Groups){
        if(!Group.Instances.Num())continue;
        auto* ISM=NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner);
        ISM->SetStaticMesh(Group.Mesh);
        if(Group.ClearSlot!=INDEX_NONE)ISM->SetMaterial(Group.ClearSlot,Bare);
        ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISM->SetCanEverAffectNavigation(false);
        ISM->SetCastShadow(!Middle);
        ISM->SetCullDistances(Middle?35000:74000,Middle?53000:92000);
        ISM->SetupAttachment(Owner->GetRootComponent());
        ISM->RegisterComponent();
        if(BatchForest){
            ISM->bAutoRebuildTreeOnInstanceChanges=false;
            ISM->PreAllocateInstancesMemory(Group.Instances.Num());
        }
        ISM->AddInstances(Group.Instances,false,true,false);
        if(BatchForest){
            ISM->BuildTreeIfOutdated(false,false);
            ISM->bAutoRebuildTreeOnInstanceChanges=true;
        }
        ++Used;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_FOREST band=%s trees=%d batches=%d remaster=%d clear=%d fir=%d"),
        Middle?TEXT("middle"):TEXT("near"),Points.Num()-Excluded,Used,Remastered,Cleared,Firs);
    if(Excluded>0)UE_LOG(LogTemp,Display,TEXT("ALPINE_FOREST corridor_excluded=%d"),Excluded);
}
}
