#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace StelvioStart {
inline void Build(AActor* Owner,const TFunction<double(double,double)>& Terrain,
                  const TFunction<double(double)>& Centre,
                  const TFunction<void(USceneComponent*)>& Attach,
                  const TFunction<UMaterialInterface*(FColor)>& Paint){
    if(!Owner)return;
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if(!Cube)return;
    const FColor Steel(49,58,65),Dark(30,39,44),Pad(49,56,60),Red(190,32,28),Snow(218,228,232);
    TArray<FColor> Colors; TArray<UInstancedStaticMeshComponent*> Batches;
    auto add=[&](FColor Color,const FVector& Location,const FVector& Scale,const FRotator& Rotation=FRotator::ZeroRotator){
        int32 Index=Colors.IndexOfByKey(Color);
        if(Index==INDEX_NONE){
            Index=Colors.Add(Color);auto* Mesh=NewObject<UInstancedStaticMeshComponent>(Owner);
            Mesh->SetStaticMesh(Cube);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(true);Mesh->SetMaterial(0,Paint(Color));
            Attach(Mesh);Batches.Add(Mesh);
        }
        Batches[Index]->AddInstance(FTransform(Rotation,Location,Scale));
    };
    auto post=[&](FColor Color,double X,double D,double Base,double Height,double Width){
        add(Color,FVector(X*100,(Centre(X)+D)*100,(Base+Height*.5)*100),FVector(Width,Width,Height));
    };
    // Timing posts sit on the start plane. Both sides of the holding area remain clear.
    const double X=0.,Y=Centre(X),Floor=Terrain(X,Y);
    for(int Side:{-1,1}){
        const double D=Side*1.14;
        post(Dark,X,D,Floor,.18,.30);post(Steel,X,D,Floor+.18,1.42,.14);
        add(Red,FVector(0.,(Y+D)*100,(Floor+1.25)*100),FVector(.18,.18,.08));
        // Low red/steel guide arm points out of the racing corridor.
        add(Steel,FVector(-.04,(Y+Side*1.43)*100,(Floor+1.38)*100),FVector(.10,.64,.10),FRotator(0,0,Side*4));
    }
    // Two low, grippy pole pads, behind the timing plane and outside the ski lane.
    for(int Side:{-1,1}){
        const double D=Side*.76, Z=Terrain(-.74,Centre(-.74)+D)+.025;
        add(Dark,FVector(-74.,(Centre(-.74)+D)*100,Z*100),FVector(.64,.36,.05));
        add(Pad,FVector(-74.,(Centre(-.74)+D)*100,(Z+.028)*100),FVector(.58,.30,.012));
    }
    // Snow scuffs stay outside the clear central ski corridor.
    for(int I=0;I<8;++I){
        const double SX=-.55-I*.52;
        for(int Side:{-1,1}){
            const double D=Side*(.28+.055*std::sin(I*2.31+Side));
            add(Snow,FVector(SX*100,(Centre(SX)+D)*100,(Terrain(SX,Centre(SX)+D)+.012)*100),
                FVector(.42+.13*std::cos(I+Side),.036,.005),FRotator(0,Side*3,0));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_START_BOX x=-5..0 posts=2 rests=2 scuffs=16 collision=none"));
}
}
