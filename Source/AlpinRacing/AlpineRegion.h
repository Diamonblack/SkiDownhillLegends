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
    int32 Altitude=0;
    struct FSample { double Z, Woods, Town; };
    FSample Sample(double X,double Y) const;
public:
    int32 StartAltitude() const { return Altitude; }
    bool Load(const FString& Key,double Runout);
    bool Ready() const { return Grid.Num()!=0; }
    double Height(double X,double Y) const;
    double Density(double X,double Y) const;
    FVector Seam(double X,int Side) const;
    void Build(AActor* Owner,const TArray<double>& Offsets) const;
    void Cabins(AActor* Owner,const TArray<FTransform>& Supports) const;
};
