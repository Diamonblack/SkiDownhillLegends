#pragma once
#include "CoreMinimal.h"

// Local metres. ALP1 stores height in decimetres and two fractional cover values.
class FAlpineRegion {
    struct FCell { int16 Z; uint8 Woods, Town; };
    static constexpr int32 NX=931, NY=481;
    TArray<FCell> Grid;
    UMaterialInterface* Range=nullptr;
    UMaterialInterface* Timber=nullptr;
    FString Course;
    double End=0.;
    double RasterLength=0.;
    int32 Altitude=0;
    float Infill=0.f,Polish=0.f;
    float SunElevation=0.f, SunRayYaw=0.f;
    float LodgeStation=0.f,LodgeOffset=0.f;
    bool HasLodge=false;
    bool DetailEnabled=false;
    int32 DetailSeed=0;
    struct FSample { double Z, Woods, Town; };
    FSample Sample(double X,double Y) const;
public:
    int32 StartAltitude() const { return Altitude; }
    bool Load(const FString& Key,double Runout);
    bool Ready() const { return Grid.Num()!=0; }
    bool HasWinterSun() const { return Ready()&&SunElevation>0.f; }
    FRotator SunDirection() const { return FRotator(-SunElevation,SunRayYaw,0.); }
    bool Detailed() const { return DetailEnabled&&Ready(); }
    float ForestInfill() const { return Infill; }
    float IcePolish() const { return Detailed()?Polish:0.f; }
    void FillForest(TArray<FTransform>& Instances) const;
    int32 ForestSeed() const { return DetailSeed; }
    double Height(double X,double Y) const;
    double Density(double X,double Y) const;
    FVector Seam(double X,int Side) const;
    void Build(AActor* Owner,const TArray<double>& Offsets) const;
    void Cabins(AActor* Owner,const TArray<FTransform>& Supports) const;
};
