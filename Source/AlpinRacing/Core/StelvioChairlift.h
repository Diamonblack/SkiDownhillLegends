#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "StelvioChairlift.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

// Runtime only: lightweight, non-colliding chair instances moving on the
// reconstructed Stelvio lift cable. Positions are driven by race simulation
// time, so pauses and deterministic review launches keep a stable phase.
UCLASS(ClassGroup=(Alpine), meta=(BlueprintSpawnableComponent))
class ALPINRACING_API UStelvioChairliftComponent final : public UActorComponent {
    GENERATED_BODY()
public:
    UStelvioChairliftComponent();
    void Configure(const TArray<FVector>& LaneA,const TArray<FVector>& LaneB,
        UStaticMesh* Empty,UStaticMesh* Blue,UStaticMesh* Red);
    void SetSimulationSeconds(double Seconds);
private:
    struct FChair {
        uint8 Lane=0,Mesh=0;
        int32 Instance=-1;
        double StartDistance=0.;
    };
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
    TArray<FVector> Routes[2];
    TArray<double> Lengths[2];
    TArray<FChair> Chairs;
    double LastSimulationSeconds=0.;
    bool bHasSimulationTime=false;
    static constexpr double SpeedCmPerSecond=220.;
    static constexpr double SpacingCm=2850.;
    FVector At(uint8 Lane,double Distance,double& Yaw) const;
};
