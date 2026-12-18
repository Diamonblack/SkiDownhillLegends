#pragma once
#include "CoreMinimal.h"
#include "Core/RaceSim.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;

namespace ModernCourse {
inline constexpr const TCHAR* Pines2027[]={
        TEXT("/Game/SC16World2027/Forest/Pine01/578428458_lp_tree_01/StaticMeshes/578428458_lp_tree_01.578428458_lp_tree_01"),
        TEXT("/Game/SC16World2027/Forest/Pine04/2040170080_lp_tree_04/StaticMeshes/2040170080_lp_tree_04.2040170080_lp_tree_04"),
        TEXT("/Game/SC16World2027/Forest/Pine08/-594496955_lp_tree_08/StaticMeshes/-594496955_lp_tree_08.-594496955_lp_tree_08"),
        TEXT("/Game/SC16World2027/Forest/Pine10/-1188631495_lp_tree_10/StaticMeshes/-1188631495_lp_tree_10.-1188631495_lp_tree_10"),
        TEXT("/Game/SC16World2027/Forest/Pine15/1709894722_lp_tree_15/StaticMeshes/1709894722_lp_tree_15.1709894722_lp_tree_15"),
        TEXT("/Game/SC16World2027/Forest/Pine16/-1946200883_lp_tree_16/StaticMeshes/-1946200883_lp_tree_16.-1946200883_lp_tree_16")
    };

bool Enabled();
UInstancedStaticMeshComponent* Instances(AActor* Owner,const TCHAR* Folder,const TCHAR* Name,int32 Cull);

struct Snow {
    UMaterialInstanceDynamic* Race=nullptr;
    UMaterialInterface* Rough=nullptr;
    UMaterialInterface* Side=nullptr;
    void Load(AActor* Owner,int32 Weather);
    static void Adjust(UMaterialInstanceDynamic* Material,int32 Weather);
};

// A downhill can double back in world X. Project onto its sampled centreline
// in 3D so overlapping hairpins keep separate coordinates in metres.
struct Projection {
    struct Frame { FVector Point,Right; };
    TArray<Frame> Samples;
    TMap<FIntPoint,TArray<int32>> Cells;
    static FIntPoint Cell(const FVector& M){
        return {int32(FMath::FloorToInt(M.X/32.)),int32(FMath::FloorToInt(M.Y/32.))};
    }
    void Init(const alpin::tracks::Track& Track);
    FVector2D UV(const FVector& Cm,FVector& Tangent) const;
};
}
