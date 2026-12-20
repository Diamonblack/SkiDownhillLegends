#pragma once
#include "CoreMinimal.h"

// Local metres. ALP1 stores height in decimetres and two fractional cover values.
class FAlpineRegion {
    struct FCell { int16 Z; uint8 Woods, Town; };
    static constexpr int32 NX=931, NY=481;
    TArray<FCell> Grid;
    TArray<float> MassifHeights,MassifWeights;
    int32 MassifNX=0,MassifNY=0;
    float MassifX0=0.f,MassifY0=0.f,MassifStep=0.f,MassifMean=0.f;
    UMaterialInterface* Range=nullptr;
    UMaterialInterface* Timber=nullptr;
    FString Course;
    double End=0.;
    double RasterLength=0.;
    int32 Altitude=0;
    float Infill=0.f,Polish=0.f;
    float SunElevation=0.f, SunRayYaw=0.f;
    // Opposite valley escarpment, defined in local metres per venue.
    float WallX=0.f, WallY=0.f, WallRun=0.f, WallSkew=0.f, WallRise=0.f;
    double WallHeight(double X,double Y) const;
    float LodgeStation=0.f,LodgeOffset=0.f;
    bool HasLodge=false;
    bool DetailEnabled=false;
    int32 DetailSeed=0;
    struct FSample { double Z, Woods, Town; };
    FSample Sample(double X,double Y) const;
    bool MassifSample(double X,double Y,double& Z,double& Weight) const;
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
