#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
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
    if (!Cube) return;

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

    struct FCrowdMesh {
        FColor Color;
        TArray<FVector> Positions;
        TArray<FVector> Normals;
        TArray<FVector2D> UVs;
        TArray<FLinearColor> Colors;
        TArray<int32> Indices;
    };
    TArray<FCrowdMesh> CrowdMeshes;
    auto CrowdMesh = [&](FColor Color) -> FCrowdMesh& {
        for (FCrowdMesh& Mesh : CrowdMeshes) if (Mesh.Color == Color) return Mesh;
        CrowdMeshes.AddDefaulted_GetRef().Color = Color;
        return CrowdMeshes.Last();
    };
    auto CrowdVertex = [](FCrowdMesh& Mesh,const FVector& P,const FVector& N) {
        const int32 Index=Mesh.Positions.Add(P);
        Mesh.Normals.Add(N.GetSafeNormal());
        Mesh.UVs.Add(FVector2D::ZeroVector);
        Mesh.Colors.Add(FLinearColor::White);
        return Index;
    };
    auto CrowdTriangle = [&](FCrowdMesh& Mesh,int32 A,int32 B,int32 C) {
        Mesh.Indices.Append({A,B,C});
    };
    auto PersonPoint = [](double X,double D,double BaseZ,double Yaw,const FVector& Local) {
        const double Angle=FMath::DegreesToRadians(Yaw),C=std::cos(Angle),S=std::sin(Angle);
        return FVector((X+Local.X*C-Local.Y*S)*100.,(D+Local.X*S+Local.Y*C)*100.,(BaseZ+Local.Z)*100.);
    };
    auto AddPersonEllipsoid = [&](FColor Color,double X,double D,double BaseZ,double Yaw,
                                   const FVector& Center,const FVector& Radius,int32 Sides=6) {
        FCrowdMesh& Mesh=CrowdMesh(Color);
        constexpr int32 Latitudes=3;
        const int32 Top=CrowdVertex(Mesh,PersonPoint(X,D,BaseZ,Yaw,Center+FVector(0,0,Radius.Z)),FVector(0,0,1));
        TArray<TArray<int32>> Rings; Rings.SetNum(Latitudes);
        for(int32 Lat=0;Lat<Latitudes;++Lat){
            const double Phi=UE_DOUBLE_PI*(Lat+1.)/(Latitudes+1.);
            Rings[Lat].Reserve(Sides);
            for(int32 Side=0;Side<Sides;++Side){
                const double Theta=2.*UE_DOUBLE_PI*Side/Sides;
                const FVector Unit(std::sin(Phi)*std::cos(Theta),std::sin(Phi)*std::sin(Theta),std::cos(Phi));
                const FVector Normal(Unit.X/Radius.X,Unit.Y/Radius.Y,Unit.Z/Radius.Z);
                Rings[Lat].Add(CrowdVertex(Mesh,PersonPoint(X,D,BaseZ,Yaw,Center+Unit*Radius),Normal));
            }
        }
        const int32 Bottom=CrowdVertex(Mesh,PersonPoint(X,D,BaseZ,Yaw,Center-FVector(0,0,Radius.Z)),FVector(0,0,-1));
        for(int32 Side=0;Side<Sides;++Side) CrowdTriangle(Mesh,Top,Rings[0][Side],Rings[0][(Side+1)%Sides]);
        for(int32 Lat=0;Lat<Latitudes-1;++Lat) for(int32 Side=0;Side<Sides;++Side){
            const int32 A=Rings[Lat][Side],B=Rings[Lat][(Side+1)%Sides];
            const int32 C=Rings[Lat+1][(Side+1)%Sides],D0=Rings[Lat+1][Side];
            CrowdTriangle(Mesh,A,B,C); CrowdTriangle(Mesh,A,C,D0);
        }
        for(int32 Side=0;Side<Sides;++Side) CrowdTriangle(Mesh,Rings.Last()[(Side+1)%Sides],Rings.Last()[Side],Bottom);
    };
    auto AddPersonLimb = [&](FColor Color,double X,double D,double BaseZ,double Yaw,
                              const FVector& A,const FVector& B,double Radius,int32 Sides=6) {
        FCrowdMesh& Mesh=CrowdMesh(Color);
        const FVector Axis=(B-A).GetSafeNormal();
        FVector U,V; Axis.FindBestAxisVectors(U,V);
        const double Length=(B-A).Size();
        const double RingT[]={.04,.18,.50,.82,.96};
        const double RingR[]={.42,.84,1.,.84,.42};
        TArray<TArray<int32>> Rings; Rings.SetNum(UE_ARRAY_COUNT(RingT));
        for(int32 Ring=0;Ring<UE_ARRAY_COUNT(RingT);++Ring){
            Rings[Ring].Reserve(Sides);
            for(int32 Side=0;Side<Sides;++Side){
                const double Angle=2.*UE_DOUBLE_PI*Side/Sides;
                const FVector Radial=(U*std::cos(Angle)+V*std::sin(Angle)).GetSafeNormal();
                const FVector P=A+Axis*(Length*RingT[Ring])+Radial*(Radius*RingR[Ring]);
                const FVector Normal=(Radial-Axis*((RingR[Ring+1<UE_ARRAY_COUNT(RingR)?Ring+1:Ring-1]-RingR[Ring?Ring-1:0])/.16)).GetSafeNormal();
                Rings[Ring].Add(CrowdVertex(Mesh,PersonPoint(X,D,BaseZ,Yaw,P),Normal));
            }
        }
        for(int32 Ring=0;Ring<UE_ARRAY_COUNT(RingT)-1;++Ring) for(int32 Side=0;Side<Sides;++Side){
            const int32 A0=Rings[Ring][Side],B0=Rings[Ring][(Side+1)%Sides];
            const int32 C0=Rings[Ring+1][(Side+1)%Sides],D0=Rings[Ring+1][Side];
            CrowdTriangle(Mesh,A0,B0,C0); CrowdTriangle(Mesh,A0,C0,D0);
        }
    };
    auto AddPersonScarf = [&](FColor Color,double X,double D,double BaseZ,double Yaw,double Z,double MajorRadius,double TubeRadius) {
        FCrowdMesh& Mesh=CrowdMesh(Color); constexpr int32 Major=7,Minor=4;
        int32 Vtx[Major][Minor];
        for(int32 A=0;A<Major;++A) for(int32 B=0;B<Minor;++B){
            const double U=2.*UE_DOUBLE_PI*A/Major,V=2.*UE_DOUBLE_PI*B/Minor;
            const double Ring=MajorRadius+TubeRadius*std::cos(V);
            const FVector Local(Ring*std::cos(U),Ring*std::sin(U),Z+TubeRadius*std::sin(V));
            const FVector Normal(std::cos(V)*std::cos(U),std::cos(V)*std::sin(U),std::sin(V));
            Vtx[A][B]=CrowdVertex(Mesh,PersonPoint(X,D,BaseZ,Yaw,Local),Normal);
        }
        for(int32 A=0;A<Major;++A) for(int32 B=0;B<Minor;++B){
            const int32 A0=Vtx[A][B],B0=Vtx[(A+1)%Major][B],C0=Vtx[(A+1)%Major][(B+1)%Minor],D0=Vtx[A][(B+1)%Minor];
            CrowdTriangle(Mesh,A0,B0,C0); CrowdTriangle(Mesh,A0,C0,D0);
        }
    };
    auto AddSpectator = [&](double X,double D,double BaseZ,double Yaw,FColor Jacket,FColor Scarf,FColor Hat,
                            double Scale,int32 Pose,bool Seated) {
        D+=Centre(X); // Convert the lateral offset once for the whole spectator.
        constexpr double Body=0.;
        // Natural winter coat silhouette, tapering at the waist and shoulders.
        FCrowdMesh& Coat=CrowdMesh(Jacket); constexpr int32 Around=8;
        const double Zs[]={.70,.82,1.06,1.30,1.42};
        const double Rx[]={.12,.18,.23,.21,.17};
        const double Ry[]={.11,.15,.17,.15,.12};
        TArray<TArray<int32>> Rings; Rings.SetNum(UE_ARRAY_COUNT(Zs));
        for(int32 Ring=0;Ring<UE_ARRAY_COUNT(Zs);++Ring) for(int32 Side=0;Side<Around;++Side){
            const double Angle=2.*UE_DOUBLE_PI*Side/Around;
            const FVector P(Body+Rx[Ring]*Scale*std::cos(Angle),Ry[Ring]*Scale*std::sin(Angle),Zs[Ring]*Scale);
            const FVector Normal(std::cos(Angle),std::sin(Angle),.12);
            Rings[Ring].Add(CrowdVertex(Coat,PersonPoint(X,D,BaseZ,Yaw,P),Normal));
        }
        for(int32 Ring=0;Ring<UE_ARRAY_COUNT(Zs)-1;++Ring) for(int32 Side=0;Side<Around;++Side){
            const int32 A=Rings[Ring][Side],B=Rings[Ring][(Side+1)%Around],C=Rings[Ring+1][(Side+1)%Around],D0=Rings[Ring+1][Side];
            CrowdTriangle(Coat,A,B,C); CrowdTriangle(Coat,A,C,D0);
        }
        // Head, neck scarf, and a mix of hats and hoods.
        AddPersonEllipsoid(FColor(25,29,31),X,D,BaseZ,Yaw,FVector(Body,0.,1.57*Scale),FVector(.105,.105,.07)*Scale);
        AddPersonEllipsoid(FColor(205,158,119),X,D,BaseZ,Yaw,FVector(Body,0.,1.70*Scale),FVector(.105,.10,.135)*Scale);
        AddPersonScarf(Scarf,X,D,BaseZ,Yaw,1.46*Scale,.125*Scale,.035*Scale);
        if(Pose%3!=0) AddPersonEllipsoid(Hat,X,D,BaseZ,Yaw,FVector(Body,0.,1.79*Scale),FVector(.13,.12,.075)*Scale);
        // Legs bend at the knee for seated viewers and use rounded low-poly cuffs.
        for(int32 Side:{-1,1}){
            const double SX=Side*.105*Scale;
            if(Seated){
                const FVector Hip(Body+SX,0.,.78*Scale),Knee(Body+SX,.28*Scale,.43*Scale),Ankle(Body+SX,.37*Scale,.08*Scale);
                AddPersonLimb(FColor(25,29,34),X,D,BaseZ,Yaw,Hip,Knee,.072*Scale);
                AddPersonLimb(FColor(25,29,34),X,D,BaseZ,Yaw,Knee,Ankle,.06*Scale);
                AddPersonEllipsoid(FColor(25,29,34),X,D,BaseZ,Yaw,Ankle+FVector(0,.075*Scale,0),FVector(.085,.15,.045)*Scale);
            }else{
                const FVector Hip(Body+SX,0.,.78*Scale),Knee(Body+SX,0.,.43*Scale),Ankle(Body+SX,0.,.08*Scale);
                AddPersonLimb(FColor(25,29,34),X,D,BaseZ,Yaw,Hip,Knee,.074*Scale);
                AddPersonLimb(FColor(25,29,34),X,D,BaseZ,Yaw,Knee,Ankle,.058*Scale);
                AddPersonEllipsoid(FColor(25,29,34),X,D,BaseZ,Yaw,Ankle+FVector(0,.055*Scale,0),FVector(.085,.14,.045)*Scale);
            }
        }
        // Relaxed, crossed, clapping, and cheering arm silhouettes.
        const bool Cheer=Pose==1,ArmsUp=Pose==2;
        for(int32 Side:{-1,1}){
            const FVector Shoulder(Body+Side*.20*Scale,0.,1.31*Scale);
            FVector Elbow,Hand;
            if(ArmsUp){Elbow=FVector(Body+Side*.31*Scale,.01,1.55*Scale);Hand=FVector(Body+Side*.35*Scale,.01,1.82*Scale);}
            else if(Cheer){Elbow=FVector(Body+Side*.31*Scale,.02,1.45*Scale);Hand=FVector(Body+Side*.49*Scale,.02,1.64*Scale);}
            else if(Pose==3){Elbow=FVector(Body-Side*.04*Scale,.08,1.02*Scale);Hand=FVector(Body-Side*.11*Scale,.18,1.00*Scale);}
            else {Elbow=FVector(Body+Side*.31*Scale,.03,.98*Scale);Hand=FVector(Body+Side*.32*Scale,.07,.78*Scale);}
            AddPersonLimb(Jacket,X,D,BaseZ,Yaw,Shoulder,Elbow,.067*Scale);
            AddPersonLimb(Jacket,X,D,BaseZ,Yaw,Elbow,Hand,.055*Scale);
            AddPersonEllipsoid(FColor(21,27,31),X,D,BaseZ,Yaw,Hand,FVector(.065,.065,.07)*Scale,6);
        }
    };
    const FColor Steel(55,60,64), Snow(237,244,249), Red(178,35,28), Blue(25,62,132);
    const FColor Jackets[] = {FColor(242,152,29),FColor(212,43,32),FColor(38,133,168),Red,Blue,FColor(228,232,229)};
    const FColor Pants(26,30,34), Lens(47,94,121);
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
    // Repeat the venue name on the camera side of the arch, mirrored across Y
    // so it reads left-to-right when viewed from the opposite approach.
    double BackCursor=3.0;
    for(int I=0;I<6;++I){
        const int Glyph=I;
        const int W=Glyph==3?5:3;
        const double GlyphStart=BackCursor-W*.25;
        for(int R=0;R<5;++R)for(int C=0;C<W;++C)
            if(Letters[Glyph][R]&(1<<C))
                AddBox(Snow,ArchX+.605,GlyphStart-C*.25,Crown,.5-R*.25,.07,.224,.225);
        BackCursor-=(W+1)*.25;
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
                const double X = End - 15.0 + Seat * .84 + Random.FRandRange(-.09f,.09f);
                const double CrowdD = D + Side * 0.16;
                const double Z = StandBase + Elevation + .66;
                const FColor Jacket = Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
                const double Yaw = Side > 0 ? 180.0 : 0.0;
                const bool Seated = Random.FRand() < .58f;
                AddSpectator(X,CrowdD,Z,Yaw,Jacket,
                    Random.FRand()<.55f ? Jacket : Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Random.FRandRange(.88f,1.06f),Random.RandRange(0,3),Seated);
                ++Spectators;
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
        for (int Knot=0; Knot<27; ++Knot) {
            if (Random.FRand()<.2f) continue;
            const double KnotX=End-235.0+Knot*8.2+Random.FRandRange(-1.7f,1.7f);
            const int GroupSize=Random.RandRange(2,4);
            for(int Person=0;Person<GroupSize;++Person){
                const double X=KnotX+Random.FRandRange(-1.4f,1.4f);
                const double D=Side*(20.0+Random.FRandRange(0.0f,2.7f));
                const double Y=Centre(X)+D;
                const double Base=Terrain(X,Y);
                const FColor Jacket=Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
                ++Spectators;
                AddSpectator(X,D,Base,Side>0?180.0:0.0,Jacket,
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Random.FRandRange(.9f,1.05f),Random.RandRange(0,3),false);
            }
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
                AddSpectator(X,D,Base,Side>0?180.0:0.0,Jacket,
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Random.FRandRange(.9f,1.05f),Random.RandRange(0,3),Random.FRand()<.35f);
            }
        }
    }

    // Goal-side timing posts stay behind the finish plane. No cross-course bridge obscures the existing arch.
    for (int Side : {-1,1}) {
        const double X = End + 18.0;
        const double D = Side * 19.0;
        const double Base = Terrain(X,Centre(X)+D);
        AddBox(Steel,X,D,Base,.95,.09,.09,1.9);
        AddBox(Red,X,D+Side*.23,Base,1.6,.18,.46,.54);
        AddBox(Lens,X,D-Side*.06,Base,1.64,.15,.13,.14);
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
    for (FCrowdMesh& Mesh : CrowdMeshes) {
        if (Mesh.Indices.IsEmpty()) continue;
        UProceduralMeshComponent* Component = NewObject<UProceduralMeshComponent>(Owner);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCastShadow(true);
        Component->bUseAsyncCooking = false;
        Component->SetMaterial(0,Paint(Mesh.Color));
        Attach(Component);
        Component->CreateMeshSection_LinearColor(0,Mesh.Positions,Mesh.Indices,Mesh.Normals,
            Mesh.UVs,Mesh.Colors,TArray<FProcMeshTangent>(),false,false);
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_ARENA stands=2 spectators=%d crowd_batches=%d towers=2"),Spectators,CrowdMeshes.Num());
}
}
