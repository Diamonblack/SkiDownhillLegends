#pragma once
#include "CoreMinimal.h"
#include "Core/StelvioVenue.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/TextRenderComponent.h"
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

    // Each batch covers one side of the finish. Vertex colour keeps every coat,
    // glove and scarf in the same draw without a material per colour.
    struct FCrowdMesh {
        TArray<FVector> Positions,Normals;
        TArray<FLinearColor> Colors;
        TArray<int32> Indices;
    };
    FCrowdMesh CrowdMeshes[5];
    FRandomStream Wardrobe(33811);
    auto AddSpectator = [&](double X,double D,double BaseZ,double Yaw,FColor Jacket,FColor Scarf,FColor Hat,
                            double Scale,int32 Pose,bool Seated,int32 Zone=-1) {
        FCrowdMesh& Mesh=CrowdMeshes[Zone>=0?Zone:(D>0.?1:0)];
        const FQuat Facing=FRotator(0.,Yaw+(Pose==4?0.:Wardrobe.FRandRange(-23.f,23.f)),0.).Quaternion();
        const FVector Origin(X,Centre(X)+D,BaseZ);
        const double Width=Wardrobe.FRandRange(.88f,1.15f);
        const double Light=Wardrobe.FRandRange(.79f,1.05f);
        // All pieces share the same pose and use overlapping rings at joint centres.
        auto Vertex=[&](FVector P,FVector N,FColor Tint,double Shade=1.){
            Mesh.Positions.Add((Origin+Facing.RotateVector(P)*Scale)*100.);
            Mesh.Normals.Add(Facing.RotateVector(N.GetSafeNormal()));
            auto Color=FLinearColor::FromSRGBColor(Tint)*float(Shade*Light);
            Color.A=1.f;Mesh.Colors.Add(Color);
        };
        auto Join=[&](int32 A,int32 Count){
            for(int32 I=0;I<Count;++I){
                const int32 P=A+I,Q=A+(I+1)%Count;
                Mesh.Indices.Append({P,P+Count,Q,Q,P+Count,Q+Count});
            }
        };
        // Closed profiles, from the sole or lower hem towards the top.
        struct FRing {double Level,Radius,Depth,Shade;};
        auto Profile=[&](FVector CentrePoint,FColor Color,std::initializer_list<FRing> Rings,int32 Sides=8){
            const int32 Start=Mesh.Positions.Num();
            int32 Prev=-1;
            for(const auto& Ring:Rings){
                const int32 Here=Mesh.Positions.Num();
                for(int32 I=0;I<Sides;++I){
                    const double A=2.*UE_DOUBLE_PI*I/Sides,U=std::cos(A),V=std::sin(A);
                    const double NZ=Prev==-1?-.55:(&Ring==Rings.end()-1?.68:0.);
                    Vertex(CentrePoint+FVector(Ring.Radius*U,Ring.Depth*V,Ring.Level),FVector(U,V,NZ),Color,Ring.Shade);
                }
                if(Prev>=0)Join(Prev,Sides);
                Prev=Here;
            }
            for(int32 I=1;I<Sides-1;++I)Mesh.Indices.Append({Start,Start+I,Start+I+1,Prev,Prev+I+1,Prev+I});
        };
        auto Sleeve=[&](FVector A,FVector B,double R,double EndR,FColor Tint){
            const FVector Z=(B-A).GetSafeNormal();
            const FVector U=FVector::CrossProduct(Z,FMath::Abs(Z.Z)>.85?FVector::ForwardVector:FVector::UpVector).GetSafeNormal();
            const FVector V=FVector::CrossProduct(Z,U);
            const int32 Start=Mesh.Positions.Num();
            for(int32 J=0;J<4;++J){
                const FVector Pivot=J==0?A-Z*(R*.60):J==1?A:J==2?B:B+Z*(EndR*.65);
                const double Radius=J==0?R*.72:J==1?R:J==2?EndR:EndR*.72;
                for(int32 K=0;K<6;++K){
                    const double T=K*UE_DOUBLE_PI/3.;
                    const FVector N=U*std::cos(T)+V*std::sin(T);
                    Vertex(Pivot+N*Radius,N+Z*(J==0?-.44:J==3?.44:0.),Tint,J==0||J==3?.7:1.);
                }
                if(J>0)Join(Start+(J-1)*6,6);
            }
            for(int32 I=1;I<5;++I)Mesh.Indices.Append({Start,Start+I,Start+I+1,Start+18,Start+19+I,Start+18+I});
        };
        const FColor Glove(35,39,45),PantsTint=Wardrobe.FRand()<.34?FColor(56,65,83):FColor(39,44,51);
        const FColor Skin[]={FColor(208,149,111),FColor(239,185,143),FColor(175,117,86),FColor(219,166,137)};
        const double Shift=Seated?-.36:0.,Lean=Seated?.085:Wardrobe.FRandRange(-.03f,.06f);
        const FVector Body(0.,Lean,Shift);
        Profile(Body,Jacket,{{.70,.20*Width,.155,.60},{.75,.245*Width,.18,.91},{.94,.235*Width,.17,1.},
            {.966,.23*Width,.16,.75},{.99,.242*Width,.177,1.},{1.19,.25*Width,.18,.96},
            {1.32,.246*Width,.16,1.},{1.40,.17*Width,.135,.84},{1.44,.125,.11,.73}});
        Profile(Body+FVector(0.,-.07,0.),Jacket,{{1.29,.135,.10,.55},{1.435,.189,.155,.88},{1.53,.145,.116,1.}});
        Profile(Body,Scarf,{{1.38,.171,.16,.74},{1.46,.163,.158,1.},{1.50,.138,.14,.82}});
        const FVector Head=Body+FVector(0,.035,0.);
        Profile(Head,Skin[Wardrobe.RandRange(0,3)],{{1.455,.066,.087,.58},{1.53,.101,.117,.92},{1.63,.105,.106,1.},{1.69,.081,.072,.85}});
        const FColor Beanie=Wardrobe.FRand()<.28?Glove:Hat;
        Profile(Head,Beanie,{{1.61,.12,.128,.61},{1.67,.124,.125,1.},{1.73,.107,.113,.84},{1.79,.059,.058,1.}});
        if(Wardrobe.FRand()<.27)Profile(Head,Scarf,{{1.77,.029,.03,.87},{1.81,.048,.048,1.},{1.85,.022,.021,1.}},6);
        if(Wardrobe.FRand()<.64)Profile(Head+FVector(0,.083,0.),FColor(46,66,79),{{1.551,.108,.042,.65},{1.605,.115,.045,1.}},6);
        for(int Side:{-1,1}){
            const double SX=.112*Side;
            const FVector Hip(SX,0.,.795+Shift),Knee(SX,Seated?.38:.032,.44);
            const FVector Ankle(SX*1.14,Seated?.345:Side*.046,.115);
            Sleeve(Hip,Knee,.108,.091,PantsTint);
            Sleeve(Knee,Ankle,.093,.083,PantsTint);
            Profile(Ankle+FVector(0.,.053,0.),Glove,{{-.122,.102,.164,.55},{-.045,.103,.155,.9},{.044,.086,.093,1.}},6);
            const FVector Shoulder=Body+FVector(Side*.201*Width,0.,1.292);
            FVector Elbow,Hand;
            const double Lift=Wardrobe.FRandRange(-.065f,.065f);
            if(Pose==4){
                Elbow=FVector(Side*.26,.16,1.14);Hand=FVector(Side*.18,.42,1.44);
            }else if(Pose==2||(Pose==1&&Side==1)){
                Elbow=FVector(Side*.34,.075,1.535+Lift);Hand=FVector(Side*(.32+Lift),.18,1.83+Lift);
            }else if(Pose==3){
                Elbow=FVector(Side*.28,.14,1.07);Hand=FVector(Side*.055,.335,1.24+Lift);
            }else{
                Elbow=FVector(Side*.285,.044,1.025);Hand=FVector(Side*.213,.167,.82+Lift);
            }
            Elbow+=Body;Hand+=Body;
            Sleeve(Shoulder,Elbow,.101,.087,Jacket);
            Sleeve(Elbow,Hand,.088,.071,Jacket);
            const FVector Fingers=(Hand-Elbow).GetSafeNormal();
            Sleeve(Hand,Hand+Fingers*.098,.077,.064,Glove);
        }
    };
    const FColor Steel(55,60,64), Snow(237,244,249), Red(178,35,28), Blue(25,62,132);
    const FColor Jackets[] = {FColor(210,133,31),FColor(158,44,52),FColor(38,115,143),Red,Blue,FColor(210,214,220),
        FColor(63,77,80),FColor(46,57,79),FColor(52,55,59),FColor(70,87,122),FColor(108,69,85),FColor(65,84,76)};
    const FColor Pants(26,30,34), Lens(47,94,121);
    FRandomStream Random(28122026);

    // Keep both feet beyond the playable corridor and align the lintel with timing.
    using alpin::stelvio::ArchFoot;
    using alpin::stelvio::ArchRise;
    const double ArchX=End;
    const double LeftBase=Terrain(ArchX,Centre(ArchX)-ArchFoot);
    const double RightBase=Terrain(ArchX,Centre(ArchX)+ArchFoot);
    const double Crown=FMath::Max(LeftBase,RightBase)+ArchRise;
    auto ArchPoint=[&](double D,double Z){return FVector(ArchX*100,(Centre(ArchX)+D)*100,Z*100);};
    for(int Side:{-1,1}){
        AddBeam(Red,ArchPoint(ArchFoot*Side,(Side<0?LeftBase:RightBase)-.35),
            ArchPoint(20.3*Side,Crown),1.0,1.18);
    }
    AddBox(Red,ArchX,0,Crown,0.,1.16,41.65,1.95);
    constexpr int Letters[][5]={{6,5,6,5,6},{7,5,5,5,7},{6,5,6,5,5},{17,27,21,17,17},{7,2,2,2,7},{7,5,5,5,7}};
    for(int Side:{-1,1}){
        auto* Label=NewObject<UTextRenderComponent>(Owner);
        Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Label->SetCanEverAffectNavigation(false);
        Label->SetCastShadow(false);
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(164.f);
        Label->SetXScale(1.30f);
        Label->SetText(FText::FromString(TEXT("BORMIO")));
        Label->SetTextRenderColor(Snow);
        Label->SetRelativeLocationAndRotation(ArchPoint(0.,Crown)+FVector(Side*59.7,0.,0.),FRotator(0.,Side>0?0.:180.,0.));
        Attach(Label);
    }
    int32 Spectators=0;
    // Separate grandstands occupy narrow side terraces, with fixed terrain anchors.
    for (int Side : {-1,1}) {
        const double StandX = End + 36.0;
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
                const double X = StandX - 20.0 + Seat * .84 + Random.FRandRange(-.09f,.09f);
                const double CrowdD = D + Side * Random.FRandRange(-.08f,.18f);
                const double Z = StandBase + Elevation + .65;
                const FColor Jacket = Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
                const double Yaw = Side > 0 ? 180.0 : 0.0;
                const bool Seated = Random.FRand() < .26f;
                AddSpectator(X,CrowdD,Z,Yaw,Jacket,
                    Random.FRand()<.55f ? Jacket : Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                    Random.FRandRange(.86f,1.075f),Random.FRand()<.56f?0:Random.RandRange(1,3),Seated);
                ++Spectators;
            }
        }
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
                if(Side>0 && alpin::stelvio::nearFinishSign(End-X))continue;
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
            const double RowX=End+30.0+Row*1.35;
            for (int Seat=0; Seat<9; ++Seat) {
                const double X=RowX+Random.FRandRange(-.48f,.48f);
                const double D=Side*(20.85+Seat*.72+Random.FRandRange(-.25f,.25f));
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

    // Operators share the tripod positions and deck elevation with the fixtures.
    for(const auto& Site:alpin::stelvio::CameraDecks){
        const double X=End+Site.station,Side=Site.offset>0.?1.:-1.;
        const double Base=Terrain(X,Centre(X)+Site.offset);
        const double D=Centre(X)+Site.offset+.60*Side-Centre(X+.80);
        AddSpectator(X+.80,D,Base+6.12,Side>0.?126.87:53.13,Steel,Blue,Pants,1.03,4,false);
    }
    // Place small groups on the banks, separate from the two finish crowd meshes
    // so distant course workers can be culled without drawing the grandstands.
    auto Bank=[&](int Zone,double X0,double Offset,int Count){
        for(int J=0;J<Count;++J){
            const double X=X0+.91*J+Random.FRandRange(-.13f,.13f);
            const double D=Offset+Random.FRandRange(-.38f,.38f);
            const FColor Coat=J%5==0?FColor(218,179,35):Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
            AddSpectator(X,D,Terrain(X,Centre(X)+D),D>0.?180.:0.,Coat,Steel,Jackets[J%UE_ARRAY_COUNT(Jackets)],
                Random.FRandRange(.92f,1.06f),J%4,false,Zone);
            ++Spectators;
        }
    };
    Bank(2,702.,-23.,7); Bank(2,731.,-22.,6);
    Bank(3,1919.,-21.8,8); Bank(3,1945.,-22.,5);
    Bank(4,2732.,22.,8); Bank(4,2748.,22.,6);
    for(double Gap:{115.,83.,55.,27.,14.})Bank(0,End-Gap,-24.4,8);
    Bank(1,End-58.,23.5,12); Bank(1,End-22.,23.3,11);
    Bank(0,End+1.,-23.7,12); Bank(1,End+3.,23.7,12);
    // Curving blue finish guides fan out to either side of the open apron.
    for(int Side:{-1,1})for(int I=0;I<16;++I){
        auto Mark=[&](int Sample){
            const double T=Sample/16.,X=End+3.*Sample;
            const double Y=Centre(X)+Side*(8.4+4.4*T*T*(3.-2.*T));
            return FVector(X,Y,Terrain(X,Y)+.018)*100.;
        };
        AddBeam(FColor(56,126,164),Mark(I),Mark(I+1),.18,.012);
    }
    // Low contrast transverse bands make the long stopping zone legible from the rider camera.
    for(int Band=0;Band<7;++Band){
        const double X=End+18.0+Band*9.0;
        const double HalfWidth=FMath::Max(5.2,12.0-Band*.83);
        const double Base=Terrain(X,Centre(X));
        const double SideShift=Band%2?7.:-7.;
        AddBox(FColor(205,219,229),X,SideShift,Base+.015,
            0.,.09,HalfWidth*.69,.012,Band%2?5.:-4.);
    }
    // Widely spaced spectators continue on both banks, behind the new corridor rails.
    for(int Side:{-1,1})for(int GroupIndex=0;GroupIndex<7;++GroupIndex){
        const double X=End+12.0+GroupIndex*11.0+Random.FRandRange(-1.5f,1.5f);
        for(int Person=0;Person<3;++Person){
            const double D=Side*(22.0+Person*1.35+Random.FRandRange(-.3f,.3f));
            const double Y=Centre(X)+D,Base=Terrain(X,Y);
            const FColor Jacket=Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)];
            AddSpectator(X+Person*.55,D,Base,Side>0?180.0:0.0,Jacket,
                Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                Jackets[Random.RandRange(0,UE_ARRAY_COUNT(Jackets)-1)],
                Random.FRandRange(.88f,1.03f),Random.RandRange(0,3),false);
            ++Spectators;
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
    const double BoardD = -42.0;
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
    auto* Fabric=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_Lodge.M_Lodge"),nullptr,LOAD_NoWarn);
    for (FCrowdMesh& Mesh : CrowdMeshes) {
        if (Mesh.Indices.IsEmpty()) continue;
        UProceduralMeshComponent* Component = NewObject<UProceduralMeshComponent>(Owner);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCastShadow(true);
        Component->bUseAsyncCooking = false;
        Component->SetMaterial(0,Fabric?Fabric:Paint(Blue));
        Component->SetCullDistance(58000.f);
        Attach(Component);
        Component->CreateMeshSection_LinearColor(0,Mesh.Positions,Mesh.Indices,Mesh.Normals,
            TArray<FVector2D>(),Mesh.Colors,TArray<FProcMeshTangent>(),false,false);
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_ARENA stands=2 spectators=%d crowd_batches=%d towers=2"),Spectators,int32(UE_ARRAY_COUNT(CrowdMeshes)));
}
}
