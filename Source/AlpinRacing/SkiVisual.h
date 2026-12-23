#pragma once

#include "CoreMinimal.h"
#include "Core/RaceSim.h"

class UPoseableMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UStaticMesh* LoadRaceSki();
UStaticMesh* LoadRacePole();
void FitRaceSkis(UPoseableMeshComponent* Athlete,const alpin::State& State,
    const alpin::Pose& Pose,UStaticMeshComponent* Left,UStaticMeshComponent* Right,double Stride);

struct FSkiChecks {
    int32 Samples=0;
    double MaxBindingCM=0.,MaxRotationDeg=0.,MinSpacingCM=1000.,MaxContactCM=0.,MinClearanceCM=1000.,MaxEdgeDeg=0.;
    void Sample(const UPoseableMeshComponent* Athlete,const alpin::State& State,
        const UStaticMeshComponent* Left,const UStaticMeshComponent* Right);
    bool Valid() const;
};

