#pragma once
#include "Components/StaticMeshComponent.h"
#include "Math/RotationMatrix.h"

namespace SCScene {
// Equipment is ordered ski L/R, pole L/R. Each position is in UE cm and
// each rotation uses the world basis (z,x,y), before asset-local correction.
inline void PlaceFallEquipment(const TArray<TObjectPtr<UStaticMeshComponent>>& Skis,
                               const TArray<TObjectPtr<UStaticMeshComponent>>& Poles,
                               const FTransform* Equipment){
    const FQuat Import=FRotator(0,-90,0).Quaternion();
    for(int32 Side=0;Side<2;++Side){
        if(Skis.IsValidIndex(Side)&&Skis[Side]){
            const auto& Ski=Equipment[Side];
            Skis[Side]->SetWorldLocationAndRotation(Ski.GetLocation(),
                (Ski.GetRotation()*Import).GetNormalized(),false,nullptr,ETeleportType::TeleportPhysics);
        }
        // The serialized pole extends from -1.2391939 to +0.0709111 m
        // on its local Unity Z axis (raw UE X). Keep the existing separate
        // shaft and basket meshes, even when the grip leaves the hand.
        const auto& Pole=Equipment[2+Side];
        const FQuat Rotation=FRotationMatrix::MakeFromZ(Pole.GetUnitAxis(EAxis::X)).ToQuat();
        auto Place=[&](int32 Part,double CenterCM,const FVector& Scale){
            if(!Poles.IsValidIndex(Part)||!Poles[Part])return;
            const auto Center=Pole.TransformPosition(FVector(CenterCM,0,0));
            Poles[Part]->SetWorldTransform(FTransform(Rotation,Center,Scale),false,nullptr,ETeleportType::TeleportPhysics);
        };
        Place(2*Side,-58.41415,FVector(.014,.014,1.310105));
        Place(2*Side+1,-117.2245,FVector(.0523,.0523,.0449));
    }
}
} // namespace SCScene
