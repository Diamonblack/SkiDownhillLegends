#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace StelvioArena {
using FTerrain = TFunction<double(double,double)>;
using FCentre = TFunction<double(double)>;
using FAttach = TFunction<void(USceneComponent*)>;
using FPaint = TFunction<UMaterialInterface*(FColor)>;
inline void Build(AActor* Owner,double End,const FTerrain& Terrain,const FCentre& Centre,const FAttach& Attach,const FPaint& Paint) {
    if (!Owner) return;
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Cube || !Sphere) return;

    struct FBatch { FColor Color; UStaticMesh* Shape; UInstancedStaticMeshComponent* Component; };
    TArray<FBatch> Groups;
    auto Group = [&](FColor Color,UStaticMesh* Shape) -> UInstancedStaticMeshComponent* {
        for (FBatch& Existing : Groups) {
            if (Existing.Color == Color && Existing.Shape == Shape) return Existing.Component;
        }
        auto* Component = NewObject<UInstancedStaticMeshComponent>(Owner);
        Component->SetStaticMesh(Shape);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCastShadow(true);
        Component->SetMaterial(0,Paint(Color));
        Attach(Component);
        Groups.Add({Color,Shape,Component});
        return Component;
    };
    // BasicShape Cube is 100 cm wide. Instance scale is supplied in metres.
    auto AddBox = [&](FColor Color,double X,double D,double BaseZ,double Height,double SX,double SY,double SZ,double Yaw=0.) {
        const FVector Position(X*100,(Centre(X)+D)*100,(BaseZ+Height)*100);
        Group(Color,Cube)->AddInstance(FTransform(FRotator(0,Yaw,0),Position,FVector(SX,SY,SZ)));
    };
    auto AddBeam = [&](FColor Color,const FVector& A,const FVector& B,double Width,double Depth) {
        const FVector Delta=B-A;
        const FVector Mid=(A+B)*.5;
        const FRotator Rotation=FRotationMatrix::MakeFromX(Delta).Rotator();
        Group(Color,Cube)->AddInstance(FTransform(Rotation,Mid,FVector(Delta.Size()/100.,Width,Depth)));
    };
    const FColor Steel(55,60,64), Snow(237,244,249), Red(178,35,28), Blue(25,62,132);
    const FColor Jackets[] = {FColor(242,152,29),FColor(212,43,32),FColor(38,133,168),Red,Blue,FColor(228,232,229)};
    const FColor Skin(210,160,119), Pants(26,30,34), Lens(47,94,121);
    FRandomStream Random(28122026);

    // Keep both feet beyond the playable corridor and align the lintel with timing.
    const double ArchX=End;
    const double LeftBase=Terrain(ArchX,Centre(ArchX)-17.65);
    const double RightBase=Terrain(ArchX,Centre(ArchX)+17.65);
    const double Crown=FMath::Max(LeftBase,RightBase)+7.4;
    auto ArchPoint=[&](double D,double Z){return FVector(ArchX*100,(Centre(ArchX)+D)*100,Z*100);};
    for(int Side:{-1,1}){
        AddBeam(Red,ArchPoint(17.65*Side,(Side<0?LeftBase:RightBase)-.35),
            ArchPoint(20.3*Side,Crown),1.0,1.18);
        for(double H:{.86,1.12})
            AddBox(Snow,ArchX-.54,Side*(17.65+(H+.35)*.34),Side<0?LeftBase:RightBase,H,.11,1.02,.105);
    }
    AddBox(Red,ArchX,0,Crown,0.,1.16,41.45,1.65);
    constexpr int Letters[][5]={{6,5,6,5,6},{7,5,5,5,7},{6,5,6,5,5},{17,27,21,17,17},{7,2,2,2,7},{7,5,5,5,7}};
    double LetterD=-3.0;
    for(int I=0;I<6;++I){
        const int W=I==3?5:3;
        for(int R=0;R<5;++R)for(int C=0;C<W;++C)
            if(Letters[I][R]&(1<<(W-C-1)))AddBox(Snow,ArchX-.605,LetterD+C*.25,Crown,.5-R*.25,.07,.224,.225);
        LetterD+=(W+1)*.25;
    }
    int32 Spectators=0;
    // Separate grandstands occupy narrow side terraces, with fixed terrain anchors.
    for (int Side : {-1,1}) {
        const double StandX = End + 5.0;
        const double StandD = Side * 28.0;
        const double StandY = Centre(StandX) + StandD;
        const double StandBase = Terrain(StandX,StandY);
        for (int Tier=0; Tier<6; ++Tier) {
            const double D = StandD + Side * Tier * 1.05;
            const double Elevation = 0.35 + Tier * 0.78;
            AddBox(Steel,StandX,D,StandBase,(Elevation-2.7)*.5,42.0,1.08,Elevation+3.35);
            AddBox(Tier%2 ? Blue : Red,StandX,D,StandBase,Elevation+0.52,40.5,0.62,0.28);
            // Crowd rows face the finish. Feet, legs, torso, and head share each tread's base.
            for (int Seat=0; Seat<48; ++Seat) {
                if(Seat%16==0||Random.FRand()<.09f)continue;
                ++Spectators;
                const double X = End - 15.0 + Seat * .84 + Random.FRandRange(-.09f,.09f);
                const double CrowdD = D + Side * 0.16;
                const double Z = StandBase + Elevation + .66;
                const FColor Jacket = Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
                const double Yaw = Side > 0 ? 180.0 : 0.0;
                const double Tall=Random.FRandRange(.88f,1.07f);
                for(int Arm:{-1,1}){
                    AddBox(Pants,X+Arm*.11,CrowdD,Z,.39*Tall,.17,.22,.78*Tall,Yaw);
                    const bool Cheer=Random.FRand()<.2f;
                    AddBox(Jacket,X+Arm*.26,CrowdD,Z,(Cheer?1.54:1.04)*Tall,.14,.21,.6*Tall,Yaw);
                }
                AddBox(Jacket,X,CrowdD,Z,1.08*Tall,.43,.32,.72*Tall,Yaw);
                const FVector HeadPosition(X*100,(Centre(X)+CrowdD)*100,(Z+1.555*Tall)*100);
                Group(Skin,Sphere)->AddInstance(FTransform(FRotator(0,Yaw,0),HeadPosition,FVector(.21,.22,.25)));
                AddBox(Jackets[Random.RandRange(0,5)],X,CrowdD,Z,1.65*Tall,.23,.23,.11);
            }
        }
        // Independent camera tower on its own level pad beside each stand.
        const double TowerX = End - 20.0;
        const double TowerD = Side * 36.0;
        const double TowerBase = Terrain(TowerX,Centre(TowerX)+TowerD);
        for(int A:{-1,1})for(int B:{-1,1})
            AddBox(Steel,TowerX+A*1.05,TowerD+B*1.05,TowerBase,3.8,.14,.14,10.6);
        for(int Level=1;Level<=4;++Level){
            for(int S:{-1,1}){
                AddBox(Steel,TowerX+S*1.05,TowerD,TowerBase,Level*2.,.09,2.2,.11);
                AddBox(Steel,TowerX,TowerD+S*1.05,TowerBase,Level*2.,2.2,.09,.11);
            }
        }
        AddBox(Steel,TowerX,TowerD,TowerBase,9.1,3.1,3.1,.3);
        AddBox(Blue,TowerX,TowerD,TowerBase,9.7,2.75,2.75,.9);
        AddBox(Pants,TowerX,TowerD,TowerBase,10.5,1.5,.9,.8);
        AddBox(Lens,TowerX-.9,TowerD,TowerBase,10.5,.46,.54,.52);
    }

    // Sparse spectator knots follow the safety net beyond the finish approaches.
    // They remain outside the 17 m race corridor and are deliberately spaced out.
    for (int Side : {-1,1}) {
        for (int Knot=0; Knot<15; ++Knot) {
            if (Random.FRand()<.28f) continue;
            const double X=End-235.0+Knot*15.0+Random.FRandRange(-2.0f,2.0f);
            const double D=Side*(20.0+Random.FRandRange(0.0f,2.0f));
            const double Y=Centre(X)+D;
            const double Base=Terrain(X,Y);
            const FColor Jacket=Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
            ++Spectators;
            AddBox(Jacket,X,D,Base,.95,.42,.3,.78);
            AddBox(Pants,X-.12,D,Base,.28,.15,.21,.56);
            AddBox(Pants,X+.12,D,Base,.28,.15,.21,.56);
            Group(Skin,Sphere)->AddInstance(FTransform(FRotator::ZeroRotator,
                FVector(X*100,Y*100,(Base+1.44)*100),FVector(.2,.2,.24)));
        }
    }

    // A compact group occupies the runout beyond the finish, leaving the central chute open.
    for (int Side : {-1,1}) {
        for (int Row=0; Row<3; ++Row) {
            const double X=End+31.0+Row*3.0;
            for (int Seat=0; Seat<9; ++Seat) {
                const double D=Side*(20.0+Seat*1.35);
                const double Y=Centre(X)+D;
                const double Base=Terrain(X,Y);
                const FColor Jacket=Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
                ++Spectators;
                AddBox(Jacket,X,D,Base,.96,.46,.34,.8);
                AddBox(Pants,X-.13,D,Base,.28,.15,.22,.56);
                AddBox(Pants,X+.13,D,Base,.28,.15,.22,.56);
                Group(Skin,Sphere)->AddInstance(FTransform(FRotator::ZeroRotator,
                    FVector(X*100,Y*100,(Base+1.46)*100),FVector(.2,.2,.24)));
            }
        }
    }

    // Goal-side timing posts stay behind the finish plane. No cross-course bridge obscures the existing arch.
    for (int Side : {-1,1}) {
        const double X = End + 18.0;
        const double D = Side * 19.0;
        const double Base = Terrain(X,Centre(X)+D);
        AddBox(Steel,X,D,Base,3.45,.16,.16,6.9);
        AddBox(Red,X,D+Side*.56,Base,5.0,.13,1.1,3.8);
        AddBox(Snow,X-.1,D+Side*.56,Base,5.2,.07,1.1,.32);
    }
    // Scoreboard sits beyond the finish and to one side, outside the race sightline.
    const double BoardX = End + 50.0;
    const double BoardD = -34.0;
    const double BoardBase = Terrain(BoardX,Centre(BoardX)+BoardD);
    for(int S:{-1,1})AddBox(Steel,BoardX,BoardD+S*3.2,BoardBase,2.5,.36,.36,7.);
    AddBox(Pants,BoardX,BoardD,BoardBase,6.,.7,12.,5.6);
    AddBox(Red,BoardX-.4,BoardD,BoardBase,8.25,.12,11.8,.68);
    // Five-row dot matrix, visible from the uphill approach.
    double Start=-5.15;
    for(int I=0;I<6;++I){
        const int W=I==3?5:3;
        for(int R=0;R<5;++R)for(int C=0;C<W;++C)
            if(Letters[I][R]&(1<<(W-C-1)))AddBox(Snow,BoardX-.41,BoardD+Start+C*.42,BoardBase,6.75-R*.49,.14,.37,.45);
        Start+=(W+1)*.42;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_ARENA stands=2 spectators=%d towers=2"),Spectators);
}
}
