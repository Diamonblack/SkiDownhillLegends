#include "AlpinMode.h"
#include "RacerVisual.h"
#include "SkiVisual.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace {
using alpin::V;
FVector Cm(V P){return FVector(P.x*100.,P.y*100.,P.z*100.);}
struct FAlpinBatch {
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    void Project(double Tile){
        UV.Reserve(P.Num());
        for(int32 K=0;K<P.Num();++K){
            const auto& Vtx=P[K];
            const FVector Axis=N[K].GetAbs();
            UV.Add((Axis.Z>Axis.X && Axis.Z>Axis.Y ? FVector2D(Vtx.X,Vtx.Y) :
                FVector2D(Axis.X>Axis.Y ? Vtx.Y : Vtx.X,-Vtx.Z))/Tile);
        }
    }
    void Net(FVector A,FVector B,FVector C,FVector D,double U0,double U1){
        Tri(A,B,C);Tri(A,C,D);
        UV.Append({FVector2D(U0,1),FVector2D(U1,1),FVector2D(U1,0),
                   FVector2D(U0,1),FVector2D(U1,0),FVector2D(U0,0)});
    }
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> I;
    void Tri(FVector A,FVector B,FVector C){
        int32 Base=P.Num();
        P.Add(A);P.Add(B);P.Add(C);
        FVector Normal=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        N.Add(Normal);N.Add(Normal);N.Add(Normal);
        I.Add(Base);I.Add(Base+2);I.Add(Base+1);
    }
    void Quad(FVector A,FVector B,FVector C,FVector D){
        Tri(A,B,C);Tri(A,C,D);Tri(A,C,B);Tri(A,D,C);
    }
    void Segment(FVector A,FVector B,double Radius,int Sides=6){
        FVector Axis=(B-A).GetSafeNormal(),U,W;Axis.FindBestAxisVectors(U,W);
        if(FVector::DotProduct(FVector::CrossProduct(U,W),Axis)<0.)W=-W;
        for(int i=0;i<Sides;++i){
            const double T=2.*alpin::Pi*i/Sides,Next=T+2.*alpin::Pi/Sides;
            FVector D=(U*std::cos(T)+W*std::sin(T))*Radius;
            FVector E=(U*std::cos(Next)+W*std::sin(Next))*Radius;
            Tri(A+D,A+E,B+E);Tri(A+D,B+E,B+D);Tri(B,B+D,B+E);
        }
    }
};
double Terrain(double X,double Y){
    const double D=std::abs(Y-alpin::center(X));
    if(D<18.)return alpin::height(X,Y);
    const double R=D-18.;
    // Keep detail close to the track. Short wavelengths at large distances
    // turn the coarsely sampled horizon into a row of triangular spikes.
    const double Detail=FMath::PerlinNoise2D(FVector2D(X*.041,Y*.035))*2.7+
        FMath::PerlinNoise2D(FVector2D(X*.014,Y*.015))*8.;
    const double Hills=FMath::PerlinNoise2D(FVector2D(X*.004,Y*.005))*34.;
    const double Ridge=FMath::PerlinNoise2D(FVector2D(X*.0016,Y*.0018))*.46;
    return alpin::height(X,Y)+alpin::clamp(R/42.,0.,1.)*
        (Detail+alpin::clamp(R/160.,0.,1.)*Hills+R*(.14+Ridge));
}
}

void AAlpinRacer::BuildMountain(){
    auto Add=[this](USceneComponent* Part){
        Part->SetupAttachment(GetRootComponent());
        Part->RegisterComponent();
    };
    auto* Atmos=NewObject<USkyAtmosphereComponent>(this);
    Add(Atmos);
    auto* Sun=NewObject<UDirectionalLightComponent>(this);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(FRotator(-46.,-68.,0.));
    Sun->SetLightColor(FLinearColor(1.f,.96f,.9f));
    Sun->SetIntensity(3.9f);
    Sun->SetAtmosphereSunLight(true);
    Sun->DynamicShadowDistanceMovableLight=22000.f;
    Add(Sun);
    auto* Sky=NewObject<USkyLightComponent>(this);
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetIntensity(1.52f);Add(Sky);
    auto* Fog=NewObject<UExponentialHeightFogComponent>(this);
    Fog->SetRelativeLocation(FVector(0,0,-26000));
    Fog->SetFogDensity(.009f);
    Fog->SetFogHeightFalloff(.12f);
    Fog->SetStartDistance(6800.f);
    Fog->SetFogInscatteringColor(FLinearColor(.46f,.65f,.91f));
    Add(Fog);
    auto Upload=[this,&Add](FAlpinBatch& Data,FColor Color,UMaterialInterface* Material=nullptr){
        if(!Data.I.Num())return;
        auto* Mesh=NewObject<UProceduralMeshComponent>(this);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Add(Mesh);
        Mesh->CreateMeshSection_LinearColor(0,Data.P,Data.I,Data.N,Data.UV,
            TArray<FLinearColor>(),Data.Tangents,false,false);
        Mesh->SetMaterial(0,Material?Material:ColorMaterial(Color));
    };
    auto* Race=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowRace.M_SnowRace"));
    auto* Rough=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowRough.M_SnowRough"));
    auto* SideSnow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowSide.M_SnowSide"));
    // Reference the supplied assets only when present. The original procedural world
    // remains selectable for a visual comparison and as fallback on partial builds.
    const bool Winter=!FParse::Param(FCommandLine::Get(),TEXT("AlpinBasicWorld"));
    auto Surface=[Winter](const FString& Suffix)->UMaterialInterface* {
        if(!Winter)return nullptr;
        const FString Id=TEXT("MI_")+Suffix;
        const FString Path=TEXT("/Game/SC16/Live/")+Id+TEXT(".")+Id;
        return LoadObject<UMaterialInterface>(nullptr,*Path,nullptr,LOAD_NoWarn);
    };
    const FString Trail=alpin::Practice?UTF8_TO_TCHAR(alpin::Practice->key):TEXT("Sonnenjoch");
    const FString Region=Trail.StartsWith(TEXT("Saslong"))?TEXT("Gro"):
        Trail.StartsWith(TEXT("Stelvio"))?TEXT("Bor"):Trail.StartsWith(TEXT("Beaver"))?TEXT("Bcr"):
        Trail.StartsWith(TEXT("Lauberhorn"))?TEXT("Wen"):TEXT("Kiz");
    auto* Piste=Surface(TEXT("Piste_")+Region);
    auto* Net=Surface(TEXT("Net"));
    auto* Stone=Surface(TEXT("Rock"));
    auto* Bark=Surface(TEXT("Trunk"));
    if(Piste)Race=Piste;
    constexpr const TCHAR* Pines2027[]={
        TEXT("/Game/SC16World2027/Forest/Pine01/578428458_lp_tree_01/StaticMeshes/578428458_lp_tree_01.578428458_lp_tree_01"),
        TEXT("/Game/SC16World2027/Forest/Pine04/2040170080_lp_tree_04/StaticMeshes/2040170080_lp_tree_04.2040170080_lp_tree_04"),
        TEXT("/Game/SC16World2027/Forest/Pine08/-594496955_lp_tree_08/StaticMeshes/-594496955_lp_tree_08.-594496955_lp_tree_08"),
        TEXT("/Game/SC16World2027/Forest/Pine10/-1188631495_lp_tree_10/StaticMeshes/-1188631495_lp_tree_10.-1188631495_lp_tree_10"),
        TEXT("/Game/SC16World2027/Forest/Pine15/1709894722_lp_tree_15/StaticMeshes/1709894722_lp_tree_15.1709894722_lp_tree_15"),
        TEXT("/Game/SC16World2027/Forest/Pine16/-1946200883_lp_tree_16/StaticMeshes/-1946200883_lp_tree_16.-1946200883_lp_tree_16")
    };
    constexpr const TCHAR* PinesLegacy[]={
        TEXT("/Game/SC16/Forest/Pine01/578428458_lp_tree_01/StaticMeshes/578428458_lp_tree_01.578428458_lp_tree_01"),
        TEXT("/Game/SC16/Forest/Pine04/2040170080_lp_tree_04/StaticMeshes/2040170080_lp_tree_04.2040170080_lp_tree_04"),
        TEXT("/Game/SC16/Forest/Pine08/-594496955_lp_tree_08/StaticMeshes/-594496955_lp_tree_08.-594496955_lp_tree_08"),
        TEXT("/Game/SC16/Forest/Pine10/-1188631495_lp_tree_10/StaticMeshes/-1188631495_lp_tree_10.-1188631495_lp_tree_10"),
        TEXT("/Game/SC16/Forest/Pine15/1709894722_lp_tree_15/StaticMeshes/1709894722_lp_tree_15.1709894722_lp_tree_15"),
        TEXT("/Game/SC16/Forest/Pine16/-1946200883_lp_tree_16/StaticMeshes/-1946200883_lp_tree_16.-1946200883_lp_tree_16")
    };
    auto MakeISM=[this,&Add,Winter](const TCHAR* Path,int32 StartCull,int32 EndCull)->UInstancedStaticMeshComponent* {
        if(!Winter)return nullptr;
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path,nullptr,LOAD_NoWarn);
        if(!Mesh)return nullptr;
        auto* ISM=NewObject<UInstancedStaticMeshComponent>(this);
        ISM->SetStaticMesh(Mesh);
        ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISM->SetCanEverAffectNavigation(false);
        ISM->SetCullDistances(StartCull,EndCull);
        Add(ISM);
        return ISM;
    };
    TArray<UInstancedStaticMeshComponent*> Forest;
    if(Winter)for(int32 P=0;P<UE_ARRAY_COUNT(Pines2027);++P){
        auto* TreeMesh=LoadObject<UStaticMesh>(nullptr,Pines2027[P],nullptr,LOAD_NoWarn);
        if(!TreeMesh)TreeMesh=LoadObject<UStaticMesh>(nullptr,PinesLegacy[P],nullptr,LOAD_NoWarn);
        if(!TreeMesh)continue;
        auto* Instances=NewObject<UInstancedStaticMeshComponent>(this);
        Instances->SetStaticMesh(TreeMesh);
        Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Instances->SetCanEverAffectNavigation(false);
        Instances->SetCullDistances(145000,180000);
        Add(Instances);
        Forest.Add(Instances);
    }
    TArray<TArray<FTransform>> Transforms;
    Transforms.SetNum(Forest.Num());
    FRandomStream Grove(671306);

    // 2027 AAA World Meshes (Course Props, Sculpted Dolomite Rocks, Resort Atmosphere)
    auto* FencePostISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_FencePost_2027/SM_FencePost_2027/StaticMeshes/SM_FencePost_2027.SM_FencePost_2027"),65000,82000);
    auto* GateRedISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_RaceGate_Red_2027/SM_RaceGate_Red_2027/StaticMeshes/SM_RaceGate_Red_2027.SM_RaceGate_Red_2027"),95000,120000);
    auto* GateBlueISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_RaceGate_Blue_2027/SM_RaceGate_Blue_2027/StaticMeshes/SM_RaceGate_Blue_2027.SM_RaceGate_Blue_2027"),95000,120000);
    constexpr const TCHAR* RockPaths2027[]={
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_01/SM_AlpineRock_01/StaticMeshes/SM_AlpineRock_01.SM_AlpineRock_01"),
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_02/SM_AlpineRock_02/StaticMeshes/SM_AlpineRock_02.SM_AlpineRock_02"),
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_03/SM_AlpineRock_03/StaticMeshes/SM_AlpineRock_03.SM_AlpineRock_03")
    };
    TArray<UInstancedStaticMeshComponent*> RockISMs;
    for(auto* Path:RockPaths2027)if(auto* RISM=MakeISM(Path,110000,145000))RockISMs.Add(RISM);
    TArray<TArray<FTransform>> RockTransforms;
    RockTransforms.SetNum(RockISMs.Num());
    TArray<FTransform> FencePostXforms,GateRedXforms,GateBlueXforms;
    FRandomStream RockRNG(202703);

    UE_LOG(LogTemp,Display,TEXT("ALPIN_WORLD region=%s piste=%d net=%d rock=%d wood=%d pines=%d"),
        *Region,int32(Piste!=nullptr),int32(Net!=nullptr),int32(Stone!=nullptr),int32(Bark!=nullptr),Forest.Num());
    SnowReady=Race && Rough && SideSnow;
    if(Race && !Piste){
        auto* Packed=UMaterialInstanceDynamic::Create(Race,this);
        Packed->SetScalarParameterValue(TEXT("Tile_cm"),210.f);
        Packed->SetScalarParameterValue(TEXT("NormalStrength"),.27f);
        Race=Packed;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SNOW ready=%d"),int32(SnowReady));
    FRandomStream RNG(1940367);
    const int32 ChunkEnd=FMath::CeilToInt(alpin::Finish/120.)+1;
    for(int Chunk=-1;Chunk<ChunkEnd;++Chunk){
        const double Start=Chunk*120.;
        FAlpinBatch Ice,Wood,Fir,Caps,Rock,Flags,Nets;
        // A 50 cm racing surface follows the same height function as the ski contacts.
        // Farther out, increasingly wide strips form ridges on both valley walls.
        TArray<double> Offsets;
        for(double D:{-1450.,-1220.,-1050.,-880.,-760.,-640.,-560.,-500.,-440.,-380.,-325.,-275.,-235.,-195.,-160.,-132.,-106.,-86.,-70.,-57.,-47.,-38.,-31.,-26.,-22.,-19.})Offsets.Add(D);
        const int32 Outer=Offsets.Num();
        for(int J=-36;J<=36;++J)Offsets.Add(J*.5);
        for(int J=Outer-1;J>=0;--J)Offsets.Add(-Offsets[J]);
        // Share seam positions and world-space normals between the five strips.
        const int32 Edges[]={0,Offsets.Find(-19.),Offsets.Find(-12.5),Offsets.Find(12.5),Offsets.Find(19.),Offsets.Num()-1};
        UMaterialInterface* Materials[]={SideSnow,Rough,Race,Rough,SideSnow};
        for(int32 Band=0;Band<5;++Band){
            FAlpinBatch Powder;
            const int32 Stride=Edges[Band+1]-Edges[Band]+1;
            Powder.P.Reserve(241*Stride);Powder.N.Reserve(241*Stride);
            if(Piste && Band==2)Powder.UV.Reserve(241*Stride);
            Powder.Tangents.Reserve(241*Stride);Powder.I.Reserve(240*(Stride-1)*6);
            for(int I=0;I<=240;++I){
                const double X=Start+I*.5;
                for(int32 J=0;J<Stride;++J){
                    const double D=Offsets[Edges[Band]+J],Y=alpin::center(X)+D,H=Terrain(X,Y);
                    FVector Normal(Terrain(X-.2,Y)-Terrain(X+.2,Y),Terrain(X,Y-.2)-Terrain(X,Y+.2),.4);
                    if(std::abs(D)<17.){
                        Normal.Y+=.016*std::sin(12.27*Y+.031*X);
                        Normal.X+=.008*std::sin(6.7*X+Y);
                    }
                    Normal.Normalize();
                    Powder.P.Add(Cm({X,Y,H}));Powder.N.Add(Normal);
                    if(Piste && Band==2)Powder.UV.Emplace(X,D);
                    Powder.Tangents.Emplace(FVector::VectorPlaneProject(FVector::ForwardVector,Normal).GetSafeNormal(),false);
                    if(I<240&&J+1<Stride){
                        const int32 K=I*Stride+J;
                        Powder.I.Append({K,K+1,K+Stride,K+1,K+Stride+1,K+Stride});
                    }
                }
            }
            Upload(Powder,FColor(224,238,249),Materials[Band]);
        }
        for(int Side:{-1,1}){
            auto At=[Side](double X,double D,double H=0.){
                const double Y=alpin::center(X)+D*Side;
                return Cm({X,Y,Terrain(X,Y)+H});
            };
            for(int J=0;J<120;++J){
                const double X=Start+J;
                Ice.Quad(At(X,12.4,.035),At(X+1,12.4,.035),At(X+1,12.61,.035),At(X,12.61,.035));
                if(J%4==0){
                    if(FencePostISM)FencePostXforms.Emplace(FRotator(0.,Side>0?0.:180.,0.),At(X,17.4,0.),FVector::OneVector);
                    else Flags.Segment(At(X,17.4,-.17),At(X,17.4,1.35),3.7);
                }
                if(Net){
                    const double U=(J%8)/8.;
                    Nets.Net(At(X,17.4,.035),At(X+1,17.4,.035),At(X+1,17.4,1.33),At(X,17.4,1.33),U,U+.125);
                }else for(double H:{.24,.62,1.0})Nets.Quad(At(X,17.4,H),At(X+1,17.4,H),At(X+1,17.4,H+.086),At(X,17.4,H+.086));
            }
            for(int Tree=0;Tree<60;++Tree){
                const double X=Start+RNG.FRandRange(0.f,120.f),D=RNG.FRandRange(20.f,83.f);
                const FVector Base=At(X,D,-.6);
                const double Size=RNG.FRandRange(.56f,1.33f);
                if(Forest.Num()){
                    // Sample the original RNG stream once for every skipped branch.
                    for(int32 N=0;N<7*(1+9*2);++N)RNG.FRand();
                    const int32 Species=Grove.RandRange(0,Forest.Num()-1);
                    const double Scale=Size*Grove.FRandRange(.398f,.552f);
                    Transforms[Species].Emplace(FRotator(0,Grove.FRandRange(0.f,360.f),0),Base,FVector(Scale));
                    // Fill the distant valley sides without adding physics objects.
                    if(Tree%2==0){
                        const double Far=Grove.FRandRange(87.f,224.f);
                        const FVector Distant=At(X,Far,-1.05);
                        Transforms[Species].Emplace(FRotator(0,Grove.FRandRange(0.f,360.f),0),Distant,FVector(Scale*1.14));
                    }
                    continue;
                }
                const FVector Up(0,0,100.*Size);
                Wood.Segment(Base-Up,Base+Up*6.8,14.*Size);
                for(int Tier=0;Tier<7;++Tier){
                    const FVector Hub=Base+Up*(1.9+Tier*.97);
                    const double Radius=(2.18-.242*Tier)*100*Size;
                    const double StartAngle=RNG.FRandRange(-3.f,3.f);
                    for(int J=0;J<9;++J){
                        const double T=StartAngle+J*2.*alpin::Pi/9.;
                        auto Branch=[&](double A,double R){return Hub+FVector(std::cos(A),std::sin(A),0.)*(Radius*R);};
                        const FVector A=Branch(T-.36,.52),B=Branch(T,.84+.22*RNG.FRand())-Up*(.23+.24*RNG.FRand()),C=Branch(T+.36,.52);
                        const FVector Tip=Hub+Up*(Tier==6?1.37:1.04);
                        Fir.Tri(A,B,Tip);Fir.Tri(B,C,Tip);Fir.Tri(A,C,B);
                        // Leave the lower needles and some branches exposed.
                        // Keep the random stream for the tree positions unchanged.
                        if((J+3*Tier+Tree)%5!=0){
                            const FVector Cap=FMath::Lerp(B,Tip,.16+.06*std::sin(T*7+Tree))+Up*.065;
                            const FVector Top=Tip+Up*.085;
                            Caps.Tri(FMath::Lerp(A,Tip,.12)+Up*.07,Cap,Top);
                            Caps.Tri(Cap,FMath::Lerp(C,Tip,.12)+Up*.07,Top);
                        }
                    }
                }
            }
            for(int J=0;J<14;++J){
                const double RX=Start+RNG.FRandRange(0.f,120.f);
                const double RD=RNG.FRandRange(19.f,62.f);
                const double R=RNG.FRandRange(65.f,260.f);
                if(RockISMs.Num()){
                    const double SafeD=FMath::Max(RD,19.0+R*0.012);
                    const double S=R*0.01;
                    const int32 Kind=RockRNG.RandRange(0,RockISMs.Num()-1);
                    const FVector Scale(S*RockRNG.FRandRange(.90f,1.25f),S*RockRNG.FRandRange(.90f,1.25f),S*RockRNG.FRandRange(.85f,1.35f));
                    const FRotator Rot(RockRNG.FRandRange(-7.f,7.f),RockRNG.FRandRange(0.f,360.f),RockRNG.FRandRange(-7.f,7.f));
                    RockTransforms[Kind].Emplace(Rot,At(RX,SafeD,-0.32*S),Scale);
                    continue;
                }
                const FVector B=At(RX,RD,-.7);
                const FVector Peak=B+FVector(.17*R,-.1*R,1.22*R);
                for(int T=0;T<7;++T){
                    const double A=2.*alpin::Pi*T/7.,L=A+2.*alpin::Pi/7.;
                    const FVector U=B+FVector(std::cos(A)*R,std::sin(A)*R,0),W=B+FVector(std::cos(L)*R,std::sin(L)*R,0);
                    Rock.Tri(U,W,Peak);
                    Caps.Tri((U+Peak)*.5+FVector(0,0,4),(W+Peak)*.5+FVector(0,0,4),Peak+FVector(0,0,12));
                }
            }
        }
        if(Stone)Rock.Project(226.);
        if(Bark)Wood.Project(98.);
        Upload(Ice,FColor(36,139,205));Upload(Wood,FColor(86,65,56),Bark);
        Upload(Fir,FColor(24,74,63));Upload(Caps,FColor(249,251,253));Upload(Rock,FColor(87,99,119),Stone);
        Upload(Flags,FColor(215,51,27));Upload(Nets,FColor(241,86,38),Net);
    }
    for(int32 K=0;K<Forest.Num();++K)Forest[K]->AddInstances(Transforms[K],false,true,false);
    for(int32 K=0;K<RockISMs.Num();++K)RockISMs[K]->AddInstances(RockTransforms[K],false,true,false);
    if(FencePostISM)FencePostISM->AddInstances(FencePostXforms,false,true,false);

    FAlpinBatch Red,Blue,White,Finish,Cable;
    for(int I=0;I<alpin::GateCount;++I){
        const auto G=alpin::gate(I);
        if(GateRedISM && GateBlueISM){
            auto& Dest=I%2?GateBlueXforms:GateRedXforms;
            for(int Sign:{-1,1}){
                const double GY=G.y+Sign*G.half;
                // UE5 SM_RaceGate extends along -Y from inner turning pole at origin:
                // Sign=-1 (left) -> Yaw 0 (-Y outward), Sign=+1 (right) -> Yaw 180 (+Y outward).
                Dest.Emplace(FRotator(0.,Sign<0?0.:180.,0.),Cm({G.x,GY,alpin::height(G.x,GY)}),FVector::OneVector);
            }
            continue;
        }
        auto& Cloth=I%2?Blue:Red;
        for(int Sign:{-1,1}){
            const double Y=G.y+Sign*G.half;
            auto Flag=[&](double D,double Z){return Cm({G.x+.12*std::sin(D*4),Y+Sign*D,alpin::height(G.x,Y)+Z});};
            Cloth.Segment(Flag(0,-.18),Flag(0,2.1),3.6);
            White.Segment(Flag(1.48,-.18),Flag(1.48,2.1),3.2);
            for(int J=0;J<6;++J){
                double A=J*1.48/6.,B=(J+1)*1.48/6.;
                Cloth.Quad(Flag(A,.82),Flag(B,.82),Flag(B,1.94),Flag(A,1.94));
                White.Quad(Flag(A,1.6)+FVector(-1,0,0),Flag(B,1.6)+FVector(-1,0,0),Flag(B,1.72)+FVector(-1,0,0),Flag(A,1.72)+FVector(-1,0,0));
            }
        }
    }
    if(GateRedISM)GateRedISM->AddInstances(GateRedXforms,false,true,false);
    if(GateBlueISM)GateBlueISM->AddInstances(GateBlueXforms,false,true,false);

    const double F=alpin::Finish,Y=alpin::center(F),Z=alpin::height(F,Y);
    auto* FinishArchMesh=Winter?LoadObject<UStaticMesh>(nullptr,TEXT("/Game/SC16World2027/Course/SM_FinishArch_2027/SM_FinishArch_2027/StaticMeshes/SM_FinishArch_2027.SM_FinishArch_2027"),nullptr,LOAD_NoWarn):nullptr;
    if(FinishArchMesh){
        const double ZL=alpin::height(F,Y-17.),ZR=alpin::height(F,Y+17.);
        auto* Arch=NewObject<UStaticMeshComponent>(this);
        Arch->SetStaticMesh(FinishArchMesh);
        Arch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Arch->SetCanEverAffectNavigation(false);
        Arch->SetRelativeLocationAndRotation(Cm({F,Y,(ZL+ZR)*.5-.12}),
            FRotationMatrix::MakeFromXY(FVector::ForwardVector,FVector(0.,3400.,(ZR-ZL)*100.)).ToQuat());
        Add(Arch);
    }else{
        for(double Side:{-1.,1.})Red.Segment(Cm({F,Y+17*Side,Z-2.}),Cm({F,Y+17*Side,Z+6.}),30.);
        for(int I=0;I<34;++I)for(int J=0;J<2;++J){
            const FVector A=Cm({F,Y-17+I,Z+4.+J});
            auto& Batch=(I+J)%2?White:Finish;
            Batch.Quad(A,A+FVector(0,100,0),A+FVector(0,100,100),A+FVector(0,0,100));
        }
    }

    // World Cup 2027 Start Pavilion beside the start straightaway (clear of Frame 0 camera & B-net)
    auto* StartHouseMesh=Winter?LoadObject<UStaticMesh>(nullptr,TEXT("/Game/SC16World2027/Course/SM_StartHouse_2027/SM_StartHouse_2027/StaticMeshes/SM_StartHouse_2027.SM_StartHouse_2027"),nullptr,LOAD_NoWarn):nullptr;
    if(StartHouseMesh){
        const double SX=26.5,SY=alpin::center(SX)+21.6;
        const double SZ=FMath::Min(Terrain(SX,SY),Terrain(SX+2.2,SY-2.0))-0.08;
        auto* StartHouse=NewObject<UStaticMeshComponent>(this);
        StartHouse->SetStaticMesh(StartHouseMesh);
        StartHouse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        StartHouse->SetCanEverAffectNavigation(false);
        StartHouse->SetRelativeLocationAndRotation(Cm({SX,SY,SZ}),FRotator(0.,-148.,0.));
        Add(StartHouse);
    }

    // 2027 Piste-Side Resort Atmosphere (Snow Cannons, Alpine Cableway + Haul Cables, Snow Groomers)
    int32 CannonCount=0,TowerCount=0,GroomerCount=0;
    if(Winter){
        FRandomStream ResortRNG(202701);
        auto SurfNormal=[](double PX,double PY){
            FVector N(Terrain(PX-.4,PY)-Terrain(PX+.4,PY),Terrain(PX,PY-.4)-Terrain(PX,PY+.4),.8);
            return N.GetSafeNormal();
        };
        auto* CannonISM=MakeISM(TEXT("/Game/SC16World2027/Resort/SM_SnowCannon_2027/SM_SnowCannon_2027/StaticMeshes/SM_SnowCannon_2027.SM_SnowCannon_2027"),85000,115000);
        if(CannonISM){
            TArray<FTransform> CannonXforms;
            int32 Idx=0;
            for(double CX=75.;CX<alpin::Finish-65.;CX+=150.,++Idx){
                const int Side=(Idx%2)?1:-1;
                const double CD=20.0+ResortRNG.FRandRange(0.f,2.0f);
                const double CY=alpin::center(CX)+CD*Side;
                const double Yaw=(Side>0?-112.:112.)+ResortRNG.FRandRange(-16.f,16.f);
                const FVector Fwd(std::cos(FMath::DegreesToRadians(Yaw)),std::sin(FMath::DegreesToRadians(Yaw)),0.);
                const FQuat Rot=FRotationMatrix::MakeFromZX(FMath::Lerp(FVector::UpVector,SurfNormal(CX,CY),.45f).GetSafeNormal(),Fwd).ToQuat();
                CannonXforms.Emplace(Rot,Cm({CX,CY,Terrain(CX,CY)-.14}),FVector::OneVector);
            }
            CannonCount=CannonXforms.Num();
            CannonISM->AddInstances(CannonXforms,false,true,false);
        }
        auto* TowerISM=MakeISM(TEXT("/Game/SC16World2027/Resort/SM_LiftTower_2027/SM_LiftTower_2027/StaticMeshes/SM_LiftTower_2027.SM_LiftTower_2027"),145000,190000);
        if(TowerISM){
            TArray<FTransform> TowerXforms;
            for(double TX=55.;TX<alpin::Finish-50.;TX+=185.){
                const double TY=alpin::center(TX)+37.5;
                const double TYPrev=alpin::center(TX-20.)+37.5,TYNext=alpin::center(TX+20.)+37.5;
                const double Yaw=FMath::RadiansToDegrees(std::atan2(TYNext-TYPrev,40.));
                TowerXforms.Emplace(FRotator(0.,Yaw,0.),Cm({TX,TY,Terrain(TX,TY)-.25}),FVector::OneVector);
            }
            TowerCount=TowerXforms.Num();
            TowerISM->AddInstances(TowerXforms,false,true,false);
            // String twin haul cables across the 8-wheel sheave grooves (local Y=+-322 cm, Z=1410 cm)
            for(int32 T=0;T+1<TowerXforms.Num();++T){
                for(double SideY:{-322.,322.}){
                    const FVector P0=TowerXforms[T].TransformPosition(FVector(0.,SideY,1410.));
                    const FVector P1=TowerXforms[T+1].TransformPosition(FVector(0.,SideY,1410.));
                    constexpr int32 Segs=6;
                    for(int32 S=0;S<Segs;++S){
                        const double U0=double(S)/Segs,U1=double(S+1)/Segs;
                        const FVector A=FMath::Lerp(P0,P1,U0)-FVector(0.,0.,210.*4.*U0*(1.-U0));
                        const FVector B=FMath::Lerp(P0,P1,U1)-FVector(0.,0.,210.*4.*U1*(1.-U1));
                        Cable.Segment(A,B,3.8,5);
                    }
                }
            }
        }
        auto* GroomerISM=MakeISM(TEXT("/Game/SC16World2027/Resort/SM_Groomer_2027/SM_Groomer_2027/StaticMeshes/SM_Groomer_2027.SM_Groomer_2027"),95000,130000);
        if(GroomerISM){
            TArray<FTransform> GroomerXforms;
            const double Spots[][4]={
                {240.,-1.,23.2,142.},
                {alpin::Finish*0.48,1.,23.4,-148.},
                {alpin::Finish-28.,-1.,23.8,34.}
            };
            for(const auto& Sp:Spots){
                if(Sp[0]<40. || Sp[0]>alpin::Finish-10.)continue;
                const double GX=Sp[0],GY=alpin::center(GX)+Sp[2]*Sp[1];
                const double Yaw=Sp[3];
                const FVector Fwd(std::cos(FMath::DegreesToRadians(Yaw)),std::sin(FMath::DegreesToRadians(Yaw)),0.);
                const FQuat Rot=FRotationMatrix::MakeFromZX(SurfNormal(GX,GY),Fwd).ToQuat();
                GroomerXforms.Emplace(Rot,Cm({GX,GY,Terrain(GX,GY)-.12}),FVector::OneVector);
            }
            GroomerCount=GroomerXforms.Num();
            GroomerISM->AddInstances(GroomerXforms,false,true,false);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_WORLD2027 gates=%d/%d fence=%d rocks=%d arch=%d start=%d cannons=%d towers=%d groomers=%d"),
        GateRedXforms.Num(),GateBlueXforms.Num(),FencePostXforms.Num(),RockISMs.Num(),
        int32(FinishArchMesh!=nullptr),int32(StartHouseMesh!=nullptr),CannonCount,TowerCount,GroomerCount);

    Upload(Red,FColor(235,47,37));Upload(Blue,FColor(20,86,230));Upload(White,FColor::White);
    Upload(Finish,FColor(17,26,38));Upload(Cable,FColor(28,34,42));
    Sky->RecaptureSky();
}

void AAlpinRacer::BuildRacers(){
    Athlete=CreateRacerVisual(this,Motions);
    auto* Equipment=LoadRaceSki();
    auto* PoleMesh=LoadRacePole();
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SKIS mesh=%s slots=%d"),*GetNameSafe(Equipment),
        Equipment?Equipment->GetStaticMaterials().Num():0);
    if(PoleMesh)for(int32 Side=0;Side<2;++Side){
        auto* P=NewObject<UStaticMeshComponent>(this);
        P->SetupAttachment(GetRootComponent());
        P->SetStaticMesh(PoleMesh);
        P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetCanEverAffectNavigation(false);
        P->SetCastShadow(true);
        P->SetVisibility(false);
        P->RegisterComponent();
        RacePoles.Add(P);
    }
    const FColor Suit(235,65,25),Dark(23,32,55),Snow(240,248,255),Glass(16,177,204),Ghost(54,211,242);
    for(int I=0;I<2;++I){
        if(Equipment)for(int32 Side=0;Side<2;++Side){
            auto* P=NewObject<UStaticMeshComponent>(this);
            P->SetupAttachment(GetRootComponent());
            P->SetStaticMesh(Equipment);
            P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            P->SetCanEverAffectNavigation(false);
            if(I)for(int32 Slot=0;Slot<P->GetNumMaterials();++Slot)P->SetMaterial(Slot,ColorMaterial(Ghost));
            P->SetCastShadow(I==0);
            P->SetVisibility(false);
            P->RegisterComponent();
            RaceSkis.Add(P);
        }
        auto Part=[&](UStaticMesh* Mesh,FColor Color){
            auto* P=NewObject<UStaticMeshComponent>(this);P->SetupAttachment(GetRootComponent());
            P->SetStaticMesh(Mesh);P->SetMaterial(0,ColorMaterial(I?Ghost:Color));
            P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);
            P->SetCastShadow(I==0);P->RegisterComponent();Body.Add(P);
        };
        Part(Ball,Dark);Part(Ball,Suit);Part(Ball,Snow);Part(Ball,Glass);Part(Ball,Snow);
        Part(Ball,Dark);Part(Ball,Suit);
        for(int Side=0;Side<2;++Side){
            Part(Box,Dark);Part(Box,Suit);Part(Box,Snow);Part(Ball,Suit);Part(Ball,Dark);Part(Ball,Snow);
            Part(Ball,Suit);Part(Ball,Dark);Part(Ball,Dark);Part(Tube,Snow);Part(Ball,Dark);
        }
    }

    // Phase 1 Rider FX: Dynamic Carved Ski Tracks, Volumetric Snow Spray & Live Frost/Wind Material Instances
    auto MakeFXMesh=[this](const TCHAR* MatPath)->UProceduralMeshComponent* {
        auto* Mat=LoadObject<UMaterialInterface>(nullptr,MatPath,nullptr,LOAD_NoWarn);
        if(!Mat)return nullptr;
        auto* PM=NewObject<UProceduralMeshComponent>(this);
        PM->SetupAttachment(GetRootComponent());
        PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PM->SetCanEverAffectNavigation(false);
        PM->SetCastShadow(false);
        PM->SetMaterial(0,Mat);
        PM->RegisterComponent();
        return PM;
    };
    SkiTracksMesh=MakeFXMesh(TEXT("/Game/SC16Equipment/FX/M_2027_SkiTrack.M_2027_SkiTrack"));
    SnowSprayMesh=MakeFXMesh(TEXT("/Game/SC16Equipment/FX/M_2027_SnowSpray.M_2027_SnowSpray"));

    FrostMats.Reset();
    WindMats.Reset();
    if(Athlete){
        const int32 NumMats=Athlete->GetNumMaterials();
        for(int32 Slot=0;Slot<NumMats;++Slot){
            if(auto* Mat=Athlete->GetMaterial(Slot)){
                const FString Name=Mat->GetName();
                const bool NeedFrost=Name.Contains(TEXT("Boots")) || Name.Contains(TEXT("RaceSuit"));
                const bool NeedWind=Name.Contains(TEXT("RaceBib")) || Name.Contains(TEXT("RaceSuit"));
                if(NeedFrost || NeedWind){
                    if(auto* MID=Athlete->CreateAndSetMaterialInstanceDynamicFromMaterial(Slot,Mat)){
                        if(NeedFrost)FrostMats.Add(MID);
                        if(NeedWind)WindMats.Add(MID);
                    }
                }
            }
        }
    }
    for(int32 Side=0;Side<FMath::Min(2,RaceSkis.Num());++Side){
        auto* SkiComp=RaceSkis[Side].Get();
        if(!SkiComp)continue;
        for(int32 Slot=0;Slot<SkiComp->GetNumMaterials();++Slot){
            if(auto* Mat=SkiComp->GetMaterial(Slot)){
                const FString Name=Mat->GetName();
                if(Name.Contains(TEXT("Topsheet")) || Name.Contains(TEXT("Binding"))){
                    if(auto* MID=SkiComp->CreateAndSetMaterialInstanceDynamicFromMaterial(Slot,Mat)){
                        FrostMats.Add(MID);
                    }
                }
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_RIDER_FX tracks=%d spray=%d frost_mats=%d wind_mats=%d"),
        int32(SkiTracksMesh!=nullptr),int32(SnowSprayMesh!=nullptr),FrostMats.Num(),WindMats.Num());
}

void AAlpinRacer::PlaceRacer(int32 Index,const alpin::State* Snapshot){
    int32 K=Index*(Body.Num()/2);
    const bool WithSkis=RaceSkis.Num()==4;
    const bool WithPoles=Index==0 && RacePoles.Num()==2;
    if(WithSkis)for(int32 Side=0;Side<2;++Side)RaceSkis[2*Index+Side]->SetVisibility(Snapshot!=nullptr);
    if(!Snapshot){
        if(Index==0 && Athlete)Athlete->SetVisibility(false);
        if(WithPoles)for(auto& P:RacePoles)P->SetVisibility(false);
        for(int32 I=0;I<Body.Num()/2;++I)Body[K+I]->SetVisibility(false);
        return;
    }
    const auto& S=*Snapshot;auto Pose=alpin::pose(S);
    const bool Detailed=Index==0 && Athlete && UpdateRacerVisual(Athlete,Motions,S);
    if(Index==0 && Athlete)Athlete->SetVisibility(Detailed);
    if(WithSkis)FitRaceSkis(Detailed?Athlete.Get():nullptr,S,Pose,RaceSkis[Index*2],RaceSkis[Index*2+1]);
    FVector Grips[2];
    const bool HasGrips=Detailed && GetRacerHandPositions(Athlete,Grips[0],Grips[1]);
    const V Forward={std::cos(S.yaw),std::sin(S.yaw),0},Up={0,0,1};
    auto Link=[&](V A,V B,double Width,double Depth,double Extra=0.){
        const int32 Part=K%29;
        const int32 Limb=Part>=7?(Part-7)%11:-1;
        const bool SkiPart=Limb==0 || Limb==1;
        const bool Show=SkiPart?!WithSkis:(!Detailed || (HasGrips && Limb>=9 && !WithPoles));
        auto* Mesh=Body[K++].Get();Mesh->SetVisibility(Show);
        if(!Show)return;
        const FVector Axis=Cm(B-A),Side=Cm(Pose.right);
        Mesh->SetWorldLocationAndRotation(Cm((A+B)*.5),FRotationMatrix::MakeFromZY(Axis,Side).ToQuat());
        Mesh->SetWorldScale3D(FVector(Depth,Width,Axis.Size()*.01+Extra));
    };
    Link(Pose.hip-Up*.1,Pose.hip+Up*.14,.4,.32,.045);
    Link(Pose.hip,Pose.shoulders,.462,.334,.18);
    Link(Pose.head-Up*.128,Pose.head+Up*.145,.29,.315,.01);
    Link(Pose.head+Forward*.086-Up*.048,Pose.head+Forward*.086+Up*.052,.302,.199,.015);
    Link(Pose.hip+(Pose.shoulders-Pose.hip)*.45,Pose.hip+(Pose.shoulders-Pose.hip)*.77,.483,.35,.01);
    Link(Pose.shoulders-Up*.04,Pose.head,.165,.175,.1);
    Link(Pose.shoulders-Pose.right*.165,Pose.shoulders+Pose.right*.165,.208,.22,.155);
    for(int I=0;I<2;++I){
        const double Sign=I?1.:-1.;
        if(Detailed && !WithSkis){
            // Fit the binding to the animated boot without moving the physics
            // centre. Preserve the edge angle and re-sample snow at the new XY.
            const FVector Boot=Athlete->GetBoneLocation(RacerAnkle(Athlete,I!=0),EBoneSpaces::WorldSpace);
            const V Delta=V{Boot.X*.01,Boot.Y*.01,Boot.Z*.01}-Pose.feet[I];
            const V Shift=Pose.right*alpin::clamp(Delta.dot(Pose.right),-.1,.1);
            for(V* Point:{&Pose.feet[I],&Pose.tips[I],&Pose.tails[I]}){
                const double Lift=Point->z-alpin::height(Point->x,Point->y);
                *Point=*Point+Shift;
                if(S.grounded)Point->z=alpin::height(Point->x,Point->y)+Lift;
            }
        }
        const V Foot=Pose.feet[I]+Up*.021,Ankle=Foot+Up*.118;
        const V Hip=Pose.hip+Pose.right*(Sign*.11),Shoulder=Pose.shoulders+Pose.right*(Sign*.195);
        Link(Pose.tails[I]+Up*.021,Foot,.104,.033);
        Link(Foot,Pose.tips[I]+Up*.018,.108,.033);
        Link(Foot-Forward*.125+Up*.092,Foot+Forward*.2+Up*.092,.153,.168);
        Link(Ankle,Pose.knees[I],.151,.17,.093);
        Link(Pose.knees[I],Hip,.212,.226,.143);
        Link(Pose.knees[I]-Up*.068,Pose.knees[I]+Up*.068,.185,.18,.038);
        Link(Shoulder,Pose.elbows[I],.151,.15,.141);
        Link(Pose.elbows[I],Pose.hands[I],.125,.132,.096);
        Link(Pose.hands[I]-Up*.048,Pose.hands[I]+Up*.048,.122,.152,.04);
        V Grip=Pose.hands[I],Pole=Pose.poles[I];
        if(HasGrips){
            Grip=V{Grips[I].X*.01,Grips[I].Y*.01,Grips[I].Z*.01};
            const V Back=(Pose.tails[I]-Foot).norm();
            Pole=Grip+Back*1.14+Pose.right*(Sign*.25)-Up*.25;
            Pole.z=std::max(Pole.z,alpin::height(Pole.x,Pole.y)+.055);
        }
        if(WithPoles){
            const FVector GPos=Cm(Grip),PPos=Cm(Pole),PAxis=PPos-GPos;
            const double PLen=PAxis.Size();
            const bool ShowPole=HasGrips && PLen>10.;
            RacePoles[I]->SetVisibility(ShowPole);
            if(ShowPole){
                RacePoles[I]->SetWorldLocationAndRotation(GPos,FRotationMatrix::MakeFromZY(PAxis,Cm(Pose.right)*Sign).ToQuat());
                RacePoles[I]->SetWorldScale3D(FVector(1.,1.,PLen*.01));
            }
        }
        Link(Grip,Pole,.014,.014);
        Link(Pole+Forward*.064,Pole+Forward*.093,.094,.094);
    }
}
