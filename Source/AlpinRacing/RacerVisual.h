#pragma once

#include "CoreMinimal.h"
#include "Core/RaceSim.h"

namespace alpin { struct Expression; struct RiderMotion; }
class AActor;
class UPoseableMeshComponent;
using FAlpinMotionBank=TArray<TArray<TArray<FTransform>>>;

// Prefer the revised rider, then the previous AlpinKit athlete if available. The
// caller should keep its existing procedural racer visible in that case.
UPoseableMeshComponent* CreateRacerVisual(AActor* Owner,FAlpinMotionBank& Clips,const TCHAR* OverrideRider=nullptr);
bool UpdateRacerVisual(UPoseableMeshComponent* Mesh,const FAlpinMotionBank& Clips,const alpin::State& State,
                       const alpin::Expression& Face,double ResultSeconds,const alpin::RiderMotion* Motion);

FName RacerAnkle(const UPoseableMeshComponent* Mesh, bool Right);

// World-space hand anchors for the simulation's poles. Returns false when the
// imported skeleton does not expose a recognized hand bone.
bool GetRacerHandPositions(const UPoseableMeshComponent* Mesh, FVector& Left, FVector& Right);
