#pragma once
#include "ModernCourse.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

// Redistribute the existing planting points. The positions, lift clearances
// and random sequences used for other objects are independent of this palette.
namespace AlpineForest {
inline void Plant(AActor* Owner,const TArray<FTransform>& Points,int32 Seed,bool Middle){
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
        TEXT("/Game/Alpine/FirTree01/StaticMeshes/fir_tree_01_c_LOD0.fir_tree_01_c_LOD0"),nullptr,LOAD_NoWarn))
        Groups.Add(FGroup{Fir,INDEX_NONE,{}});
    const int32 FirGroup=Groups.Num()>FirstFir?FirstFir:INDEX_NONE;
    if(!Groups.Num())return;
    FRandomStream Rand(Seed+(Middle?99:41));
    int32 Cleared=0,Remastered=0;
    for(const auto& P:Points){
        const FVector Base=P.GetLocation();
        const double X=Base.X*.01,Y=Base.Y*.01;
        const double D=std::abs(Y-alpin::center(X));
        const double Patch=FMath::PerlinNoise2D(FVector2D(X*.019,Y*.018));
        const double PineRatio=Middle?.63:(D<38.?.09:.31);
        const bool ChooseFir=FirGroup!=INDEX_NONE&&
            Rand.FRand()<(Middle?.22:(D>130.?.16:.035));
        const bool Remaster=!ChooseFir&&(FirstPine==0||(Groups.Num()>FirstPine&&Rand.FRand()<PineRatio));
        int32 I;
        if(ChooseFir){
            I=FirGroup;
        }else if(Remaster){
            I=Rand.RandRange(FirstPine,Groups.Num()-1);
            if(FirGroup!=INDEX_NONE&&I==FirGroup)I=FirstPine;
            ++Remastered;
        }else{
            // Use the higher-detail needles by the skier. Snow cover varies in
            // patches, with a higher chance of exposed branches lower down.
            I=Rand.RandRange(0,FirstPine-1);
            if(FirstPine==4){
                const double Thaw=.39+.28*FMath::Clamp(X/alpin::Finish,0.,1.)+.48*Patch;
                I=(Rand.FRand()<.73f?0:2)+(Rand.FRand()<Thaw?1:0);
            }
            if(Groups[I].ClearSlot!=INDEX_NONE)++Cleared;
        }
        auto& Group=Groups[I];
        const FBox Bounds=Group.Mesh->GetBoundingBox();
        const double Height=FMath::Max(1.,Bounds.GetSize().Z);
        const double Size=P.GetScale3D().Z;
        const double S=ChooseFir?Size*1450./Height:(Remaster?Size*1420./Height:Size);
        const double Width=S*Rand.FRandRange(.82f,1.08f);
        const FVector Root=Base-FVector(0,0,Bounds.Min.Z*S+(Middle?48.:0.));
        Group.Instances.Emplace(P.GetRotation(),Root,FVector(Width,Width,S));
    }
    int32 Used=0;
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
        ISM->AddInstances(Group.Instances,false,true,false);
        ++Used;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_FOREST band=%s trees=%d batches=%d remaster=%d clear=%d"),
        Middle?TEXT("middle"):TEXT("near"),Points.Num(),Used,Remastered,Cleared);
}
}
