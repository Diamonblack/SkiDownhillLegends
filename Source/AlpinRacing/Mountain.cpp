#include "AlpinMode.h"
#include "RacingMode.h"
#include "ModernCourse.h"
#include "Core/StelvioDye.h"
#include "Core/StelvioLifts.h"
#include "Core/StelvioChairlift.h"
#include "AlpineRegion.h"
#include "AlpineForest.h"
#include "RacerVisual.h"
#include "Core/RacerExpression.h"
#include "Core/RiderMotion.h"
#include "SkiVisual.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "ProceduralMeshComponent.h"
#include "StelvioArena.inl"
#include "StelvioStart.inl"

namespace {
using alpin::V;
FVector Cm(V P){return FVector(P.x*100.,P.y*100.,P.z*100.);}
struct FAlpinBatch {
    TArray<FLinearColor> Colors;
    TArray<FVector> P,N;
    TArray<FVector2D> UV, EdgeDistances, BarProfile, BarReach;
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
    void NetUV(FVector A,FVector B,FVector C,FVector D,double U0,double U1,double VBot,double VTop){
        Tri(A,B,C);Tri(A,C,D);
        UV.Append({FVector2D(U0,VBot),FVector2D(U1,VBot),FVector2D(U1,VTop),
                   FVector2D(U0,VBot),FVector2D(U1,VTop),FVector2D(U0,VTop)});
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
double BasicTerrain(double X,double Y){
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

#include "SonnenjochArt.inl"

void AAlpinRacer::BuildMountain(){
    if(alpin::Original&&!FParse::Param(FCommandLine::Get(),TEXT("SC16TrackOnly"))){
        SnowReady=BuildSC16World();
        if(!SnowReady){
            UE_LOG(LogTemp,Error,TEXT("SC16 scene load failed. Rebuild with python Tools/ImportSC16World.py"));
            SetActorTickEnabled(false);
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    auto Add=[this](USceneComponent* Part){
        Part->SetupAttachment(GetRootComponent());
        Part->RegisterComponent();
    };
    const bool Alpine=RacingMode::SourceOnly()&&!alpin::Original;
    const bool Winter=!RacingMode::SourceOnly()&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinBasicWorld"));
    const int32 ChunkEnd=FMath::CeilToInt(alpin::Finish/120.)+1;
    FAlpineRegion Landscape;
    if(Winter&&alpin::Practice&&!alpin::Original&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinSimpleHills"))){
        if(!Landscape.Load(UTF8_TO_TCHAR(alpin::Practice->key),ChunkEnd*120.))
            UE_LOG(LogTemp,Warning,TEXT("ALPINE_LAND unavailable, using procedural hills"));
    }
    const auto Terrain=[&Landscape](double X,double Y){
        return Landscape.Ready()?Landscape.Height(X,Y):BasicTerrain(X,Y);
    };
    auto* Atmos=NewObject<USkyAtmosphereComponent>(this);
    if(Landscape.Ready()){
        Atmos->TransformMode=ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
        Atmos->SetRelativeLocation(FVector(0,0,-100.*Landscape.StartAltitude()));
    }
    if(Alpine){
        Atmos->RayleighScatteringScale=.036f;
        Atmos->MieScatteringScale=.0008f;
        auto& Grade=Camera->PostProcessSettings;
        Grade.bOverride_ColorContrast=true;
        Grade.ColorContrast=FVector4(1.,1.,1.,1.095);
        Grade.bOverride_ColorSaturation=true;
        Grade.ColorSaturation=FVector4(1.,1.,1.,1.13);
        Grade.bOverride_VignetteIntensity=true;
        Grade.VignetteIntensity=.33f;
    }
    WinterSun=Landscape.HasWinterSun();
    if(WinterSun){
        // Thin high-altitude air. Keep aerial perspective separate from valley mist.
        Atmos->MieScatteringScale=.0012f;
        Atmos->AerialPespectiveViewDistanceScale=.46f;
        auto& Grade=Camera->PostProcessSettings;
        // The project locks exposure. Preserve that reference across camera cuts,
        // compressing only the brightest snow with bilateral local exposure.
        Grade.bOverride_AutoExposureBias=true;
        Grade.AutoExposureBias=.8f;
        Grade.bOverride_LocalExposureHighlightContrastScale=true;
        Grade.LocalExposureHighlightContrastScale=.91f;
        Grade.bOverride_LocalExposureShadowContrastScale=true;
        Grade.LocalExposureShadowContrastScale=.97f;
        Grade.bOverride_LocalExposureDetailStrength=true;
        Grade.LocalExposureDetailStrength=1.12f;
        Grade.bOverride_BloomIntensity=true;
        Grade.BloomIntensity=.14f;
    }
    Add(Atmos);
    auto* Sun=NewObject<UDirectionalLightComponent>(this);
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(Winter?FRotator(-35.,-48.,0.):FRotator(-46.,-68.,0.));
    Sun->SetLightColor(Winter?FLinearColor(1.f,.96f,.90f):FLinearColor(1.f,.96f,.9f));
    Sun->SetIntensity(Winter?4.25f:3.9f);
    Sun->SetAtmosphereSunLight(true);
    Sun->DynamicShadowDistanceMovableLight=24000.f;
    Sun->ContactShadowLength=0.075f;
    if(Alpine){
        Sun->SetRelativeRotation(FRotator(-33.,48.,0.));
        Sun->SetLightColor(FLinearColor(1.f,.84f,.67f));
        Sun->SetIntensity(4.95f);
        Sun->DynamicShadowDistanceMovableLight=32000.f;
    }
    auto* Sky=NewObject<USkyLightComponent>(this);
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetIntensity(Alpine?1.68f:Winter?1.48f:1.52f);
    if(Alpine)Sky->SetLightColor(FLinearColor(.77f,.85f,1.f));
    auto* Fog=NewObject<UExponentialHeightFogComponent>(this);
    Fog->SetRelativeLocation(FVector(0,0,-26000));
    Fog->SetFogDensity(Landscape.Ready()?.00086f:Winter?.0040f:.009f);
    Fog->SetFogHeightFalloff(Landscape.Ready()?.011f:.12f);
    if(Landscape.Ready())Fog->SetFogMaxOpacity(.76f);
    Fog->SetStartDistance(Winter?13500.f:6800.f);
    Fog->SetFogInscatteringColor(Winter?FLinearColor(.40f,.60f,.89f):FLinearColor(.46f,.65f,.91f));
    if(Landscape.Detailed()){
        Fog->SetFogDensity(.00028f);
        Fog->SetFogMaxOpacity(.39f);
        Fog->SetFogHeightFalloff(.008f);
        Fog->SetFogInscatteringColor(FLinearColor(.33f,.43f,.57f));
        Sky->SetIntensity(1.19f);
        Sun->SetLightColor(FLinearColor(1.f,.924f,.818f));
    }
    if(WinterSun){
        // Sky capture already includes the blue winter atmosphere. A neutral
        // fill keeps dye and surface marks readable when a ridge hides the sun.
        Sun->SetRelativeRotation(Landscape.SunDirection());
        Sun->SetLightColor(FLinearColor(1.f,.957f,.89f));
        Sun->SetIntensity(11.5f);
        Sky->SetIntensity(1.46f);
        Sky->SetLightColor(FLinearColor(1.f,.98f,.92f));
        Sun->DynamicShadowDistanceMovableLight=26000.f;
        Sun->DynamicShadowCascades=4;
        Sun->CascadeDistributionExponent=2.45f;
        Sun->CascadeTransitionFraction=.15f;
        Sun->FarShadowCascadeCount=2;
        Sun->FarShadowDistance=360000.f;
        Sun->ShadowBias=.38f;
        Sun->ShadowSlopeBias=.57f;
        // Contact detail at the ski edge should not grow with camera distance.
        Sun->ContactShadowLengthInWS=true;
        Sun->ContactShadowLength=14.f;
        UE_LOG(LogTemp,Display,TEXT("ALPINE_LIGHT elevation=%.1f yaw=%.1f direct=%.2f sky=%.2f cascades=%d+%d"),
            -Landscape.SunDirection().Pitch,Landscape.SunDirection().Yaw,Sun->Intensity,Sky->Intensity,
            Sun->DynamicShadowCascades,Sun->FarShadowCascadeCount);
    }
    if(Landscape.Detailed()&&alpin::Practice&&GConfig){
        const FString Section=FString(TEXT("AlpinScenery."))+UTF8_TO_TCHAR(alpin::Practice->key);
        float Density=0.f,Falloff=0.f;
        if(GConfig->GetFloat(*Section,TEXT("ValleyFogDensity"),Density,GGameIni)&&
           GConfig->GetFloat(*Section,TEXT("ValleyFogFalloff"),Falloff,GGameIni)&&
           Density>0.f&&Density<=.02f&&Falloff>.01f&&Falloff<=.25f){
            // Layer two is relative to the main component. Follow the venue
            // finish elevation, leaving high rock faces and the foreground clear.
            const float FloorCm=float(100.*Terrain(alpin::Finish,alpin::center(alpin::Finish)));
            Fog->SetSecondFogHeightOffset(FloorCm-float(Fog->GetRelativeLocation().Z));
            Fog->SetSecondFogHeightFalloff(Falloff);
            Fog->SetSecondFogDensity(Density);
            Fog->SetStartDistance(23500.f);
            Fog->SetFogDensity(.00016f);
            Fog->SetFogMaxOpacity(.32f);
            Fog->SetFogInscatteringColor(FLinearColor(.54f,.56f,.60f));
            UE_LOG(LogTemp,Display,TEXT("ALPINE_VALLEY height=%.1fm density=%.5f falloff=%.3f"),FloorCm*.01,Density,Falloff);
        }
    }else if(Alpine){
        Fog->SetFogDensity(.0021f);
        Fog->SetFogHeightFalloff(.025f);
        Fog->SetFogMaxOpacity(.60f);
        Fog->SetStartDistance(13500.f);
        Fog->SetFogInscatteringColor(FLinearColor(.26f,.49f,.85f));
    }
    Add(Sun);
    Add(Sky);
    Add(Fog);
    auto Upload=[this,&Add](FAlpinBatch& Data,FColor Color,UMaterialInterface* Material=nullptr,bool CastShadows=true){
        if(!Data.I.Num())return;
        auto* Mesh=NewObject<UProceduralMeshComponent>(this);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(CastShadows);
        Add(Mesh);
        Mesh->CreateMeshSection_LinearColor(0,Data.P,Data.I,Data.N,Data.UV,
            Data.EdgeDistances,Data.BarProfile,Data.BarReach,Data.Colors,Data.Tangents,false,false);
        Mesh->SetMaterial(0,Material?Material:ColorMaterial(Color));
    };
    auto* Race=RacingMode::SourceOnly()?nullptr:LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowRace.M_SnowRace"));
    auto* Rough=RacingMode::SourceOnly()?nullptr:LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowRough.M_SnowRough"));
    auto* SideSnow=RacingMode::SourceOnly()?nullptr:LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/AlpinKit/Materials/M_SnowSide.M_SnowSide"));
    // Reference the supplied assets only when present. The original procedural world
    // remains selectable for a visual comparison and as fallback on partial builds.
    auto Surface=[Winter](const FString& Suffix)->UMaterialInterface* {
        if(!Winter)return nullptr;
        const FString Id=TEXT("MI_")+Suffix;
        const FString Path=TEXT("/Game/SC16/Live/")+Id+TEXT(".")+Id;
        return LoadObject<UMaterialInterface>(nullptr,*Path,nullptr,LOAD_NoWarn);
    };
    const FString Trail=alpin::Practice?UTF8_TO_TCHAR(alpin::Practice->key):TEXT("Sonnenjoch");
    const FString Region=alpin::Original?Trail.Mid(4):Trail.StartsWith(TEXT("Saslong"))?TEXT("Gro"):
        Trail.StartsWith(TEXT("Stelvio"))?TEXT("Bor"):Trail.StartsWith(TEXT("Beaver"))?TEXT("Bcr"):
        Trail.StartsWith(TEXT("Lauberhorn"))?TEXT("Wen"):TEXT("Kiz");
    auto* Piste=Surface(TEXT("Piste_")+Region);
    auto* Net=Surface(TEXT("Net"));
    auto* Stone=Surface(TEXT("Rock"));
    auto* Bark=Surface(TEXT("Trunk"));
    if(Piste)Race=Piste;
    if(const auto* Track=alpin::Original){
        using Layer=alpin::tracks::RenderPart;
        auto WorldPoint=[](alpin::sc::Vec Q){return FVector(Q.z,Q.x,Q.y)*100.;};
        // The visual LOD0, slope and surroundings are the exported scene
        // meshes. Their topology differs from the original contact grid.
        ModernCourse::Projection CourseUV;
        ModernCourse::Snow Snow;
        if(ModernCourse::Enabled()){
            Snow.Load(this,Selection.weather);
            if(Snow.Race){
                CourseUV.Init(*Track);
                Race=Snow.Race;Rough=Snow.Rough;SideSnow=Snow.Side;
                CourseSurface=Snow.Race;
            }
        }
        UMaterialInterface* LayerMaterials[]={Race,Rough,SideSnow,nullptr,Net};
        const FColor Colors[]={FColor(226,237,249),FColor(220,233,246),FColor(194,216,239),
                               FColor(26,120,190),FColor(222,69,32)};
        int32 Faces=0;
        for(const auto& Part:Track->scenery){
            FAlpinBatch Batch;
            Batch.P.Reserve(int32(Part.vertices.size()));Batch.N.Reserve(int32(Part.vertices.size()));
            Batch.I.Reserve(int32(Part.triangles.size()*3));
            for(size_t I=0;I<Part.vertices.size();++I){
                const auto Q=Part.vertices[I];
                const auto N=Part.normals[I];
                const FVector Normal=FVector(N.z,N.x,N.y).GetSafeNormal();
                Batch.P.Add(WorldPoint(Q));Batch.N.Add(Normal);
                FVector Tangent=FVector::ForwardVector;
                if(Snow.Race&&(Part.layer==Layer::Piste||Part.layer==Layer::Slope))
                    Batch.UV.Add(CourseUV.UV(Batch.P.Last(),Tangent));
                else if(Part.layer==Layer::Piste&&Piste)Batch.UV.Emplace(Q.z,Q.x);
                Batch.Tangents.Emplace(FVector::VectorPlaneProject(Tangent,Normal).GetSafeNormal(),false);
            }
            if(Part.layer==Layer::Net)Batch.Project(300.);
            for(const auto T:Part.triangles)Batch.I.Append({int32(T.a),int32(T.c),int32(T.b)});
            Faces+=Batch.I.Num()/3;
            Upload(Batch,Colors[Part.layer],LayerMaterials[Part.layer],Part.layer!=Layer::Marking);
        }
        FAlpinBatch RedFlags,BlueFlags,Posts,Chequers;
        const FVector Up(0,0,1);
        if(!BuildOriginalGates())for(int32 I=0;I<alpin::GateCount;++I){
            const auto& Pair=Track->flags[I];
            const FVector A=WorldPoint(Pair.left),B=WorldPoint(Pair.right);
            const FVector Across=(B-A).GetSafeNormal2D();
            auto& Fabric=I%2?BlueFlags:RedFlags;
            for(int32 Side:{-1,1}){
                const FVector Inner=Side<0?A:B,Outer=Inner+Across*(Side*148.);
                Fabric.Segment(Inner-Up*25.,Inner+Up*210.,3.6);
                Posts.Segment(Outer-Up*25.,Outer+Up*210.,3.2);
                Fabric.Quad(Inner+Up*82.,Outer+Up*82.,Outer+Up*194.,Inner+Up*194.);
            }
        }
        // The finish is the last checkpoint. The remaining spline is runout.
        const float FinishAt=Track->splits.back();
        const auto Point=Track->pointAt(FinishAt);
        const FVector Mid=WorldPoint(Point);
        const FVector Right=WorldPoint(Track->orientation(FinishAt).right).GetSafeNormal2D();
        auto* Arch=ModernCourse::Enabled()?ModernCourse::Instances(this,TEXT("Course"),TEXT("SM_FinishArch_2027"),180000):nullptr;
        if(Arch){
            const FVector Foot(Mid.X,Mid.Y,100.*alpin::height(Point.z,Point.x)-12.);
            Arch->AddInstance(FTransform(FRotationMatrix::MakeFromYZ(Right,Up).ToQuat(),Foot),true);
        }
        const double ArchZ=100.*alpin::height(Point.z,Point.x)+540.;
        auto Beam=[&](double Lateral,double Lift){
            const FVector P=Mid+Right*Lateral;
            return FVector(P.X,P.Y,ArchZ+Lift);
        };
        if(!Arch)for(int32 Side:{-1,1}){
            const FVector Top=Beam(Side*1600.,100.);
            const double Ground=alpin::height(Top.X*.01,Top.Y*.01);
            Posts.Segment(FVector(Top.X,Top.Y,(Ground< -90000.?Point.y:Ground)*100.-20.),Top,14.);
        }
        if(!Arch)for(int32 I=0;I<64;++I)for(int32 J=0;J<2;++J){
            auto& Squares=(I+J)%2?Posts:Chequers;
            const double A=I*50.-1600.,H=J*50.;
            Squares.Quad(Beam(A,H),Beam(A+50.,H),Beam(A+50.,H+50.),Beam(A,H+50.));
        }
        Upload(RedFlags,FColor(215,39,33));Upload(BlueFlags,FColor(18,76,185));
        Upload(Posts,FColor(248,250,255));Upload(Chequers,FColor(19,31,43));
        SnowReady=Race&&Rough&&SideSnow&&Faces>0;
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_WORLD triangles=%d ready=%d"),Faces,int32(SnowReady));
        return;
    }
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
    // Local CC0 scenery is optional. Public builds keep the generated forest and cabins.
    const bool WinterKit=(Alpine||Winter)&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinSimpleForest"));
    auto Scenery=[&](const TCHAR* Name,bool Trees)->UInstancedStaticMeshComponent* {
        if(!WinterKit)return nullptr;
        const FString Id(Name);
        const FString Path=TEXT("/Game/Alpine/Winter/")+Id+TEXT("/")+Id+TEXT("/StaticMeshes/")+Id;
        if(!FPackageName::DoesPackageExist(Path))return nullptr;
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+Id));
        if(!Mesh)return nullptr;
        UInstancedStaticMeshComponent* ISM=Trees
            ?static_cast<UInstancedStaticMeshComponent*>(NewObject<UHierarchicalInstancedStaticMeshComponent>(this))
            :NewObject<UInstancedStaticMeshComponent>(this);
        ISM->SetStaticMesh(Mesh);
        ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISM->SetCanEverAffectNavigation(false);
        ISM->SetCullDistances(Trees?74000:113000,Trees?92000:140000);
        Add(ISM);
        return ISM;
    };
    auto* Omega=Scenery(TEXT("SM_Omega"),false);
    TArray<UInstancedStaticMeshComponent*> Forest;
    for(const TCHAR* Id:{TEXT("SM_spruce0"),TEXT("SM_pine0")})
        if(auto* Tree=Scenery(Id,true))Forest.Add(Tree);
    const bool SnowForest=!Forest.IsEmpty();
    if(Winter&&!SnowForest)for(int32 P=0;P<UE_ARRAY_COUNT(ModernCourse::Pines2027);++P){
        auto* TreeMesh=LoadObject<UStaticMesh>(nullptr,ModernCourse::Pines2027[P],nullptr,LOAD_NoWarn);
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

    // 2027 Photorealistic FIS World Cup Piste Surfaces (Injected Blue-Ice, Forerunner Ruts, Corduroy Margins,
    // Airbrushed FIS Blue Dye Lines & Optical Bars, Sastrugi Berms & Steep-Slope Dolomite Rock Exposure)
    auto* Race2027Base=Winter?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16World2027/Piste/M_Piste2027_Race.M_Piste2027_Race"),nullptr,LOAD_NoWarn):nullptr;
    auto* Rough2027=Winter?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16World2027/Piste/M_Piste2027_Rough.M_Piste2027_Rough"),nullptr,LOAD_NoWarn):nullptr;
    auto* Side2027=Winter?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16World2027/Piste/M_Piste2027_Side.M_Piste2027_Side"),nullptr,LOAD_NoWarn):nullptr;
    const bool UsePiste2027=Race2027Base && Rough2027 && Side2027;
    const bool Profiled=alpin::isStelvio()&&Winter;
    auto* Banked=Profiled&&UsePiste2027?LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Alpine/FreeKit/M_BankedRace.M_BankedRace"),nullptr,LOAD_NoWarn):nullptr;
    UMaterialInterface* Polished=nullptr;
    if(Banked&&Landscape.IcePolish()>0.f){
        Polished=LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Alpine/FreeKit/M_PolishedRace.M_PolishedRace"),nullptr,LOAD_NoWarn);
        if(!Polished)UE_LOG(LogTemp,Warning,TEXT("ALPINE_ICE missing polished material, using BankedRace"));
    }
    alpin::dye::Layout Dye;
    UMaterialInterface* Guided=nullptr;
    if(Banked&&!RacingMode::Legacy()&&!alpin::Original){
        Guided=LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Alpine/FreeKit/M_GuidedRace.M_GuidedRace"),nullptr,LOAD_NoWarn);
        if(Guided){
            Dye.build(alpin::GateCount,alpin::Finish,alpin::gate,alpin::center,
                [](double X){return alpin::height(X,alpin::center(X));});
            if(!Dye.ready())Guided=nullptr;
            else if(Profiled&&!alpin::stelvio::applyDye(Dye))
                UE_LOG(LogTemp,Warning,TEXT("ALPINE_DYE unmatched reference interval, keeping terrain pattern"));
        }
        if(!Guided)UE_LOG(LogTemp,Warning,TEXT("ALPINE_DYE missing material or invalid gates, using original markings"));
    }
    if(Banked)Race2027Base=Guided?Guided:(Polished?Polished:Banked);
    if(UsePiste2027){
        auto* RaceMID=UMaterialInstanceDynamic::Create(Race2027Base,this);
        if(RaceMID){
            float IceI=1.05f,CordS=1.00f,DyeI=0.95f;
            FLinearColor RTint(0.995f,0.998f,1.005f,1.f);
            if(Region==TEXT("Kiz")){IceI=1.24f;CordS=0.95f;DyeI=0.96f;RTint=FLinearColor(0.99f,0.995f,1.01f,1.f);}
            else if(Region==TEXT("Gro")){IceI=0.88f;CordS=1.10f;DyeI=0.94f;RTint=FLinearColor(1.01f,1.00f,0.988f,1.f);}
            else if(Region==TEXT("Bor")){IceI=1.32f;CordS=0.90f;DyeI=0.96f;RTint=FLinearColor(0.96f,0.985f,1.01f,1.f);}
            else if(Region==TEXT("Wen")){IceI=0.98f;CordS=1.05f;DyeI=0.94f;RTint=FLinearColor(1.00f,1.00f,1.00f,1.f);}
            else if(Region==TEXT("Bcr")){IceI=0.86f;CordS=1.08f;DyeI=0.92f;RTint=FLinearColor(1.01f,1.00f,0.985f,1.f);}
            RaceMID->SetScalarParameterValue(TEXT("IceIntensity"),IceI);
            RaceMID->SetScalarParameterValue(TEXT("CorduroyStrength"),CordS);
            RaceMID->SetScalarParameterValue(TEXT("BlueDyeIntensity"),DyeI);
            RaceMID->SetVectorParameterValue(TEXT("RegionTint"),RTint);
            Race=RaceMID;
            if(Banked){
                CourseSurface=RaceMID;
                RaceMID->SetScalarParameterValue(TEXT("BlueDyeIntensity"),Guided?0.f:1.58f);
                if(Polished||Guided)RaceMID->SetScalarParameterValue(TEXT("IcePolish"),Landscape.IcePolish());
                UE_LOG(LogTemp,Display,TEXT("ALPINE_RACE material=%s"),Guided?TEXT("GuidedRace"):(Polished?TEXT("PolishedRace"):TEXT("BankedRace")));
            }
        }else Race=Race2027Base;
        Rough=Rough2027;
        SideSnow=Side2027;
    }

    // 2027 AAA World Meshes (Course Props, Sculpted Dolomite Rocks, FIS Spruce Boughs, Resort Atmosphere)
    auto* FencePostISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_FencePost_2027/SM_FencePost_2027/StaticMeshes/SM_FencePost_2027.SM_FencePost_2027"),65000,82000);
    auto* GateRedISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_RaceGate_Red_2027/SM_RaceGate_Red_2027/StaticMeshes/SM_RaceGate_Red_2027.SM_RaceGate_Red_2027"),95000,120000);
    auto* GateBlueISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_RaceGate_Blue_2027/SM_RaceGate_Blue_2027/StaticMeshes/SM_RaceGate_Blue_2027.SM_RaceGate_Blue_2027"),95000,120000);
    auto* BoughISM=MakeISM(TEXT("/Game/SC16World2027/Course/SM_SpruceBough_2027/SM_SpruceBough_2027/StaticMeshes/SM_SpruceBough_2027.SM_SpruceBough_2027"),55000,72000);
    constexpr const TCHAR* RockPaths2027[]={
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_01/SM_AlpineRock_01/StaticMeshes/SM_AlpineRock_01.SM_AlpineRock_01"),
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_02/SM_AlpineRock_02/StaticMeshes/SM_AlpineRock_02.SM_AlpineRock_02"),
        TEXT("/Game/SC16World2027/Rocks/SM_AlpineRock_03/SM_AlpineRock_03/StaticMeshes/SM_AlpineRock_03.SM_AlpineRock_03")
    };
    TArray<UInstancedStaticMeshComponent*> RockISMs;
    for(auto* Path:RockPaths2027)if(auto* RISM=MakeISM(Path,110000,145000))RockISMs.Add(RISM);
    const int32 OldRocks=RockISMs.Num();
    TArray<UInstancedStaticMeshComponent*> Saplings;
    if(Winter&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinSimpleHills"))){
        for(const TCHAR* Id:{TEXT("SM_Boulder"),TEXT("SM_Scree"),TEXT("SM_SaplingA"),TEXT("SM_SaplingB"),TEXT("SM_SaplingC")}){
            const FString Path=FString::Printf(TEXT("/Game/Alpine/Nature/%s/%s/StaticMeshes/%s.%s"),Id,Id,Id,Id);
            const bool Young=FCString::Strstr(Id,TEXT("Sapling"))!=nullptr;
            if(auto* Group=MakeISM(*Path,Young?16500:48000,Young?22000:65000))
                (Young?Saplings:RockISMs).Add(Group);
        }
    }
    // The scan is an open cliff face (+Y outward, +Z uphill), not a closed
    // boulder. Bed it into rising banks, away from the race and lift corridors.
    int32 DetailSeed=0,DetailStep=30;
    float MinRise=.33f;
    const FString ScenerySection=Landscape.Ready()?FString(TEXT("AlpinScenery."))+UTF8_TO_TCHAR(alpin::Practice->key):FString();
    const bool UseDetails=Landscape.Ready()&&!FParse::Param(FCommandLine::Get(),TEXT("AlpinSimpleCliffs"))&&
        GConfig->GetInt(*ScenerySection,TEXT("DetailSeed"),DetailSeed,GGameIni);
    if(UseDetails){
        GConfig->GetFloat(*ScenerySection,TEXT("MinBankRise"),MinRise,GGameIni);
        GConfig->GetInt(*ScenerySection,TEXT("DetailStepMetres"),DetailStep,GGameIni);
        DetailStep=FMath::Clamp(DetailStep,15,120);
        MinRise=FMath::Clamp(MinRise,.22f,.8f);
    }
    const TCHAR* CliffPath=TEXT("/Game/Alpine/FreeKit/Mountainside/SM_Mountainside/mountainside_2k/StaticMeshes/mountainside_2k");
    if(UseDetails&&
       FPackageName::DoesPackageExist(CliffPath)){
        const FString Asset=FString(CliffPath)+TEXT(".mountainside_2k");
        if(auto* Cliffs=MakeISM(*Asset,85000,110000)){
            FRandomStream Outcrop(DetailSeed);
            for(int Side:{-1,1}){
                for(double X=100.;X<alpin::Finish-160.;X+=12.){
                    const double D=Side*Outcrop.FRandRange(54.f,98.f),Y=alpin::center(X)+D;
                    const double Rise=Side*(Terrain(X,Y+6.)-Terrain(X,Y-6.))/12.;
                    if(Rise<MinRise||Landscape.Density(X,Y)>.58)continue;
                    const double Along=(Terrain(X+5.,Y)-Terrain(X-5.,Y))*.1;
                    const FVector Normal=FVector(-Along,-Side*Rise,1.).GetSafeNormal();
                    const FVector Up=FVector(0,Side,Rise).GetSafeNormal();
                    const FQuat Rotation=FRotationMatrix::MakeFromYZ(Normal,Up).ToQuat();
                    const double Size=Outcrop.FRandRange(1.05f,1.75f);
                    const FVector Base=Cm({X,Y,Terrain(X,Y)})-Size*(Up*480.+Normal*59.);
                    Cliffs->AddInstance(FTransform(Rotation,Base,FVector(Size*1.35,Size,Size)),true);
                    X+=Outcrop.FRandRange(48.f,112.f);
                }
            }
            UE_LOG(LogTemp,Display,TEXT("ALPINE_CLIFFS instances=%d"),Cliffs->GetInstanceCount());
        }
    }
    if(UseDetails){
        auto DetailGroup=[&](const FString& Path)->UInstancedStaticMeshComponent* {
            if(!FPackageName::DoesPackageExist(Path))return nullptr;
            const FString Asset=Path+TEXT(".")+FPackageName::GetShortName(Path);
            return MakeISM(*Asset,22000,32000);
        };
        auto* Stumps=DetailGroup(TEXT("/Game/Alpine/FreeKit/TreeStump01/Mesh/tree_stump_01_2k/StaticMeshes/tree_stump_01_2k"));
        TArray<UInstancedStaticMeshComponent*> Stones;
        for(int32 I=7;I<=13;++I){
            const FString Path=FString::Printf(TEXT("/Game/Alpine/FreeKit/RockMossSet02/Mesh/rock_moss_set_02_2k/StaticMeshes/rock_moss_set_02_rock%02d"),I);
            if(auto* StoneGroup=DetailGroup(Path))Stones.Add(StoneGroup);
        }
        FRandomStream Detail(DetailSeed^0x5638);
        int32 StoneCount=0;
        for(int Side:{-1,1}){
            for(double X=60.;X<alpin::Finish-110.;X+=DetailStep){
                const double RX=X+Detail.FRandRange(-6.f,6.f);
                const double Y=alpin::center(RX)+Side*Detail.FRandRange(22.f,31.f);
                const double Slope=(Terrain(RX,Y+1.)-Terrain(RX,Y-1.))*.5;
                const bool Wood=Landscape.Density(RX,Y)>.29&&std::abs(Slope)<.43&&Detail.FRand()<.64f;
                if(!Wood&&(Stones.IsEmpty()||std::abs(Slope)<.12))continue;
                auto* Group=Wood?Stumps:Stones[Detail.RandRange(0,Stones.Num()-1)];
                if(!Group)continue;
                const double Size=Wood?Detail.FRandRange(.82f,1.32f):Detail.FRandRange(1.05f,2.1f);
                const FVector BankNormal=FVector((Terrain(RX-1.,Y)-Terrain(RX+1.,Y))*.5,-Slope,1.).GetSafeNormal();
                const FQuat Tilt=FQuat::FindBetweenNormals(FVector::UpVector,BankNormal);
                const FQuat Spin(FVector::UpVector,Detail.FRandRange(0.f,6.283185f));
                const FVector Base=Cm({RX,Y,Terrain(RX,Y)-Size*(Wood?.045:.14)});
                Group->AddInstance(FTransform(Tilt*Spin,Base,FVector(Size)),true);
                if(!Wood)++StoneCount;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("ALPINE_DETAIL stumps=%d stones=%d shapes=%d"),Stumps?Stumps->GetInstanceCount():0,StoneCount,Stones.Num());
    }
    FRandomStream Fringes(81273),Canopy(45719);
    TArray<TArray<FTransform>> YoungTrees;
    YoungTrees.SetNum(Saplings.Num());
    TArray<TArray<FTransform>> RockTransforms;
    RockTransforms.SetNum(RockISMs.Num());
    TArray<FTransform> FencePostXforms,GateRedXforms,GateBlueXforms,BoughXforms;
    FRandomStream RockRNG(202703);
    FRandomStream BoughRNG(202709);

    UE_LOG(LogTemp,Display,TEXT("ALPIN_WORLD region=%s piste=%d net=%d rock=%d wood=%d pines=%d"),
        *Region,int32(Piste!=nullptr),int32(Net!=nullptr),int32(Stone!=nullptr),int32(Bark!=nullptr),Forest.Num());
    SnowReady=Race && Rough && SideSnow;
    if(Race && !Piste && !UsePiste2027){
        auto* Packed=UMaterialInstanceDynamic::Create(Race,this);
        Packed->SetScalarParameterValue(TEXT("Tile_cm"),210.f);
        Packed->SetScalarParameterValue(TEXT("NormalStrength"),.27f);
        Race=Packed;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SNOW ready=%d"),int32(SnowReady));
    if(Alpine){
        SonnenjochArt::Skyline(Upload);
        if(!Profiled)for(double X=308.;X<alpin::Finish-110.;X+=645.)
            SonnenjochArt::Lift(X,Terrain,Upload,Omega);
    }
    const bool CustomArena=Profiled&&Landscape.Ready();
    if(CustomArena){
        StelvioArena::Build(this,alpin::Finish,Terrain,[](double X){return alpin::center(X);},
            Add,[this](FColor Tint){return ColorMaterial(Tint);});
        StelvioStart::Build(this,Terrain,[](double X){return alpin::center(X);},Add,
            [this](FColor Tint){return ColorMaterial(Tint);});
    }
    // Map reference lateral UVs to the prepared surface, tapering back to the
    // fixed 17 m safety corridor. The net and timing planes stay in world metres.
    auto PreparedOffset=[Profiled](double X,double D){
        if(!Profiled||std::abs(D)>=17.)return D;
        const double W=alpin::stelvio::at(X).width*.5;
        if(std::abs(D)<=12.5)return D*(W/12.5);
        return std::copysign(W+(std::abs(D)-12.5)*(17.-W)/4.5,D);
    };
    FRandomStream RNG(1940367);
    for(int Chunk=-1;Chunk<ChunkEnd;++Chunk){
        const double Start=Chunk*120.;
        FAlpinBatch Ice,Wood,Fir,Caps,Rock,Flags,Nets,Binding,Guys,Grooves,Glints,Shadows,Needles;
        // A 50 cm racing surface follows the same height function as the ski contacts.
        // Farther out, increasingly wide strips form ridges on both valley walls.
        TArray<double> Offsets;
        for(double D:{-1450.,-1220.,-1050.,-880.,-760.,-640.,-560.,-500.,-440.,-380.,-325.,-275.,-235.,-195.,-160.,-132.,-106.,-86.,-70.,-57.,-47.,-38.,-31.,-26.,-22.,-19.})if(!Landscape.Ready()||D>=-70.)Offsets.Add(D);
        const int32 Outer=Offsets.Num();
        for(int J=-36;J<=36;++J)Offsets.Add(J*.5);
        for(int J=Outer-1;J>=0;--J)Offsets.Add(-Offsets[J]);
        if(Chunk==-1&&Landscape.Ready())Landscape.Build(this,Offsets);
        // Share seam positions and world-space normals between the five strips.
        const int32 Edges[]={0,Offsets.Find(-19.),Offsets.Find(-12.5),Offsets.Find(12.5),Offsets.Find(19.),Offsets.Num()-1};
        UMaterialInterface* Materials[]={SideSnow,Rough,Race,Rough,SideSnow};
        for(int32 Band=0;Band<5;++Band){
            FAlpinBatch Powder;
            const int32 Stride=Edges[Band+1]-Edges[Band]+1;
            const bool EmitUV=(Piste && Band==2) || (UsePiste2027 && Band>=1 && Band<=3);
            Powder.P.Reserve(241*Stride);Powder.N.Reserve(241*Stride);
            if(EmitUV)Powder.UV.Reserve(241*Stride);
            const bool DrawDye=Guided&&Band==2;
            if(DrawDye){
                Powder.EdgeDistances.Reserve(241*Stride);
                Powder.BarProfile.Reserve(241*Stride);
                Powder.BarReach.Reserve(241*Stride);
            }
            Powder.Tangents.Reserve(241*Stride);Powder.I.Reserve(240*(Stride-1)*6);
            for(int I=0;I<=240;++I){
                const double X=Start+I*.5;
                const double Mid=alpin::center(X);
                const auto DyeRow=DrawDye?Dye.at(X):alpin::dye::Row{};
                const double Slope=Profiled?(alpin::center(X+1.)-alpin::center(X-1.))*.5:0.;
                const double Bend=Banked?(alpin::center(X+14.)+alpin::center(X-14.)-2.*Mid)/196.:0.;
                const double Load=FMath::Clamp(Bend*92.,-1.,1.);
                const double Crest=Banked?alpin::height(X+6.,alpin::center(X+6.))
                    +alpin::height(X-6.,alpin::center(X-6.))-2.*alpin::height(X,Mid):0.;
                for(int32 J=0;J<Stride;++J){
                    const double U=Offsets[Edges[Band]+J];
                    const double D=PreparedOffset(X,U),Y=Mid+D;
                    double H=Terrain(X,Y);
                    // Subtle shoveled snow berm right beneath the red B-net skirt (|D|=16.5..18.6m, strictly outside skiable corridor!)
                    if(UsePiste2027 && std::abs(D)>16.4 && std::abs(D)<18.8){
                        const double T=1.-FMath::Clamp(std::abs(std::abs(D)-17.5)/1.1,0.,1.);
                        H+=(0.13+0.04*std::sin(X*0.17+D))*T*T*(3.-2.*T);
                    }
                    FVector Normal(Terrain(X-.2,Y)-Terrain(X+.2,Y),Terrain(X,Y-.2)-Terrain(X,Y+.2),.4);
                    if(std::abs(D)<17.){
                        if(UsePiste2027){
                            // Alias-free gentle macro slope undulations (2048px PBR maps provide crisp micro-detail!)
                            Normal.Y+=.008*std::sin(.38*Y+.07*X)+.005*std::sin(.17*Y-.04*X);
                            Normal.X+=.006*std::sin(.19*X+.12*Y);
                        }else{
                            Normal.Y+=.022*std::sin(12.27*Y+.031*X)+.012*std::sin(3.1*Y-.14*X);
                            Normal.X+=.013*std::sin(6.7*X+Y)+.009*std::sin(1.45*X-.55*Y);
                        }
                    }
                    if(Alpine&&std::abs(D)<17.){
                        Normal.Y+=.032*SonnenjochArt::Noise(X*.15,Y*1.35)+.019*std::sin(D*4.9);
                        Normal.X+=.018*SonnenjochArt::Noise(X*.9,Y*2.7);
                    }
                    Normal.Normalize();
                    if(Landscape.Ready()&&std::abs(D)==70.)Powder.P.Add(100.*Landscape.Seam(X,D>0.?1:-1));
                    else Powder.P.Add(Cm({X,Y,H}));
                    Powder.N.Add(Normal);
                    if(EmitUV)Powder.UV.Emplace(X,U);
                    if(DrawDye){
                        Powder.EdgeDistances.Emplace(D-DyeRow.left,DyeRow.right-D);
                        Powder.BarProfile.Emplace(DyeRow.barDistance,DyeRow.strength);
                        Powder.BarReach.Emplace(DyeRow.reachLeft,DyeRow.reachRight);
                    }
                    if(Banked&&Band==2){
                        const double Groove=std::exp(-FMath::Square((U-Load*3.1)/3.45));
                        const double Packing=DrawDye&&Profiled?alpin::stelvio::iceWear(X):1.;
                        const double Drift=std::exp(-FMath::Square((std::abs(U)-10.85)/1.5));
                        const double Shade=.945+FMath::Clamp(Crest*.10,-.085,.045)-.05*Groove;
                        Powder.Colors.Emplace(float(FMath::Min(1.,Packing*Groove*(.36+.6*std::abs(Load)))),
                            float(Drift*(.42+.55*FMath::Max(0.,-FMath::Sign(U)*Load))),float(Shade),float(FMath::Clamp(std::abs(Crest)*2.1,.18,1.)));
                    }
                    Powder.Tangents.Emplace(FVector::VectorPlaneProject(FVector(1.,Slope,0.),Normal).GetSafeNormal(),false);
                    if(I<240&&J+1<Stride){
                        const int32 K=I*Stride+J;
                        Powder.I.Append({K,K+1,K+Stride,K+1,K+Stride+1,K+Stride});
                    }
                }
            }
            const FColor SnowTone=Band==2?FColor(208,227,246):Band==1||Band==3?
                FColor(181,205,225):FColor(236,245,251);
            // The finish apron still receives the shadows of the arch, crowds and valley.
            // Avoid self-shadowing on this shallow, finely tessellated section.
            const bool FlatApron=CustomArena&&Start>=alpin::Finish-((Band==0||Band==4)?355.:235.);
            Upload(Powder,Alpine?SnowTone:FColor(224,238,249),Materials[Band],!FlatApron);
        }
        for(int Side:{-1,1}){
            auto At=[Side,&Terrain](double X,double D,double H=0.){
                const double Y=alpin::center(X)+D*Side;
                return Cm({X,Y,Terrain(X,Y)+H});
            };
            if(Alpine){
                // Tapered lines of compacted snow. Draw along the local fall line,
                // using the same samples as the race surface at every half metre.
                FRandomStream SnowRng(1231+Chunk*53+Side);
                for(int Lane=0;Lane<110;++Lane){
                    const double StartX=Start+SnowRng.RandRange(0,239)*.5;
                    const double Offset=SnowRng.FRandRange(.05f,15.9f);
                    const int Length=SnowRng.RandRange(5,38);
                    const double Drift=SnowRng.FRandRange(-.09f,.09f);
                    const double Width=SnowRng.FRandRange(.012f,.056f);
                    auto& Trace=Lane%3?Grooves:Glints;
                    FVector PrevA=FVector::ZeroVector,PrevB=FVector::ZeroVector;
                    for(int Step=0;Step<=Length;++Step){
                        const double T=double(Step)/Length,X=StartX+Step*.5;
                        const double D=Offset+Drift*Step+.34*std::sin(X*.18+Lane);
                        const double W=Width*(.05+std::sin(T*alpin::Pi));
                        const FVector A=At(X,D-W,.014),B=At(X,D+W,.014);
                        if(Step){
                            if(Side>0){Trace.Tri(PrevA,A,B);Trace.Tri(PrevA,B,PrevB);}
                            else {Trace.Tri(PrevA,B,A);Trace.Tri(PrevA,PrevB,B);}
                        }
                        PrevA=A;PrevB=B;
                    }
                }
                // Groups of shaded conifers fill the middle distance.
                if(!SnowForest)for(int J=0;J<104;++J){
                    const double X=Start+SnowRng.FRandRange(0.f,120.f),D=SnowRng.FRandRange(72.f,230.f);
                    const FVector Root=At(X,D,-1.7);
                    const double H=SnowRng.FRandRange(850.f,1970.f);
                    const double PhaseAngle=SnowRng.FRandRange(0.f,6.f);
                    auto& Crown=J%3?Shadows:Needles;
                    for(int Tier=0;Tier<4;++Tier){
                        const FVector Hub=Root+FVector(0,0,H*Tier*.19);
                        const double R=H*(.18-.034*Tier);
                        const FVector Tip=Hub+FVector(0,0,H*.43);
                        auto Branch=[&](int K){
                            const double Angle=PhaseAngle+K*alpin::Pi*.25+Tier*.8;
                            return Hub+FVector(R*std::cos(Angle),R*std::sin(Angle),K%2?R*.38:0.);
                        };
                        for(int N=0;N<8;++N)Crown.Tri(Branch(N),Branch(N+1),Tip);
                    }
                }
            }
            // A second, taller safety net follows the outside of sustained turns.
            // Evaluate full bays so every panel ends on a supporting post.
            if(Profiled&&Net)for(int Bay=0;Bay<120;Bay+=12){
                const double M=Start+Bay+6.;
                const bool FinishNet=CustomArena&&M>alpin::Finish-255.&&M<alpin::Finish+54.;
                const bool ChuteNet=CustomArena&&M>=2100.&&M<2352.;
                if(M<42.||(!FinishNet&&M>alpin::Finish-255.))continue;
                const double Turn=alpin::center(M+45.)+alpin::center(M-45.)-2.*alpin::center(M);
                // Complete six-metre bays on both wooded banks at the upper
                // crossing. Use the actual terrain at each row of posts.
                const bool ForestNet=M>=636.&&M<906.;
                // The tall, suspended sections end before the chair corridor.
                const bool Guyed=ForestNet&&((Side>0&&M>=672.&&M<768.)||
                    (Side<0&&M>=756.&&M<804.));
                if(!FinishNet&&!ForestNet&&!ChuteNet&&Side*Turn> -3.2)continue;
                // Parallel upper catch-net line on the most exposed Stelvio turns.
                // Both rows remain outside the 17 m prepared piste corridor.
                const bool DoubleNet=!FinishNet&&M>320.&&M<alpin::Finish-360.&&
                    (Side*Turn< -7.2||(ForestNet&&Side*Turn<0.));
                for(int K=0;K<12;++K){
                    const double Xp=Start+Bay+K;
                    auto OuterPost=[&](double Xo){
                        const double Flare=FMath::Clamp((Xo-alpin::Finish+12.)/36.,0.,1.);
                        return At(Xo,FinishNet?18.85+1.05*Flare:20.2,-.12);
                    };
                    auto Crown=[&](int Q){
                        const double T=(Q%6)/6.;
                        const double Station=Start+Bay+Q;
                        const double Margin=Side>0?FMath::Min(Station-672.,768.-Station):
                            FMath::Min(Station-756.,804.-Station);
                        const double H=Guyed?296.+FMath::Clamp(Margin/9.,0.,1.)*(90.+29.*std::sin(Station*.11)):296.;
                        return OuterPost(Start+Bay+Q)+FVector(0,Side*22.,H-(Guyed?222.:66.)*T*(1.-T));
                    };
                    const FVector L=OuterPost(Xp),R=OuterPost(Xp+1.),LT=Crown(K),RT=Crown(K+1);
                    if(K%6==0)Flags.Segment(L,LT,3.8,5);
                    if(K==11)Flags.Segment(R,RT,3.8,5);
                    if(Side>0)Nets.NetUV(L,R,RT,LT,K/8.,(K+1)/8.,2.,0.);
                    else Nets.NetUV(R,L,LT,RT,(K+1)/8.,K/8.,2.,0.);
                    Flags.Segment(LT,RT,1.8,4);
                    if(Guyed&&K==0){
                        // A-frame suspension with two shallow loops per bay.
                        // Keep the steel uprights outside the nets, 12 m apart.
                        auto Head=[&](int Q){
                            return At(Start+Bay+Q,22.3)+FVector(0.,-Side*78.,664.+31.*std::sin((Start+Bay+Q)*.09));
                        };
                        Guys.Segment(At(Xp,22.3,-.24),Head(0),5.2);
                        Guys.Segment(Head(0),Head(12),1.5,4);
                        for(int Q:{0,6}){
                            const FVector Hook=FMath::Lerp(Head(0),Head(12),Q/12.);
                            const FVector NextHook=FMath::Lerp(Head(0),Head(12),(Q+6)/12.);
                            Guys.Segment(Hook,Crown(Q+3),1.9,4);
                            Guys.Segment(Crown(Q+3),NextHook,1.9,4);
                            Guys.Segment(Hook,Crown(Q),1.45,4);
                        }
                        if(M+12.>=(Side>0?768.:804.)){
                            Guys.Segment(At(Xp+12.,22.3,-.24),Head(12),5.2);
                            Guys.Segment(Head(12),Crown(12),1.45,4);
                        }
                    }
                    if(DoubleNet){
                        auto UpperPost=[&](double Xo){return At(Xo,24.7,-.12);};
                        auto UpperCrown=[&](int Q){
                            const double T=(Q%6)/6.;
                            return UpperPost(Start+Bay+Q)+FVector(0,Side*22.,326.-66.*T*(1.-T));
                        };
                        const FVector UL=UpperPost(Xp),UR=UpperPost(Xp+1.),ULT=UpperCrown(K),URT=UpperCrown(K+1);
                        if(K%6==0){
                            Flags.Segment(UL,ULT,3.8,5);
                            Flags.Segment(L+FVector(0,Side*7.,90.),ULT,2.4,4);
                        }
                        if(K==11)Flags.Segment(UR,URT,3.8,5);
                        if(Side>0)Nets.NetUV(UL,UR,URT,ULT,K/8.,(K+1)/8.,2.,0.);
                        else Nets.NetUV(UR,UL,ULT,URT,(K+1)/8.,K/8.,2.,0.);
                        Flags.Segment(ULT,URT,1.8,4);
                    }
                    // Reinforced red edging on spectator-side nets remains visible when
                    // the fine mesh is smaller than one pixel in the finish camera.
                    if(FinishNet||ForestNet||ChuteNet){
                        for(double H:{.04,.93}){
                            const FVector Inset(0.,-Side*2.,0.);
                            Binding.Quad(FMath::Lerp(L,LT,H)+Inset,FMath::Lerp(R,RT,H)+Inset,
                                FMath::Lerp(R,RT,H+.065)+Inset,FMath::Lerp(L,LT,H+.065)+Inset);
                        }
                    }
                }
            }
            for(int J=0;J<120;++J){
                const double X=Start+J;
                // Use geometry only when the surface material cannot draw its own dye.
                if(!UsePiste2027&&!Profiled)Ice.Quad(At(X,12.4,.035),At(X+1,12.4,.035),At(X+1,12.61,.035),At(X,12.61,.035));
                if(Profiled&&!UsePiste2027){
                    // Hand-dyed piste edges are broad, irregular and intermittently
                    // softened by fresh snow, following the prepared-width envelope.
                    const double Phase=X*.071+Side*1.7;
                    const double Coverage=.64+.24*std::sin(X*.037+Side*2.1)+.12*std::sin(X*.153+Side*.7);
                    if(std::sin(X*.119+Side*2.8)<Coverage){
                        const double W=FMath::Clamp(.34+.22*std::sin(Phase)+.13*std::sin(X*.23),.12,.78);
                        const double D=9.2+.18*std::sin(X*.061+Side);
                        const double H=.045+.018*std::sin(X*.11+Side*2.);
                        Ice.Quad(At(X,PreparedOffset(X,D-W),H),At(X+1.,PreparedOffset(X+1.,D-W*.93),H),At(X+1.,PreparedOffset(X+1.,D+W*.93),H),At(X,PreparedOffset(X,D+W),H));
                    }
                    if(J%24==12){
                        auto Bar=[&](double Xp,double Dp){return At(Xp,PreparedOffset(Xp,Dp),.035);};
                        Ice.Quad(Bar(X-.11,6.),Bar(X+.11,6.),Bar(X+.11,9.2),Bar(X-.11,9.2));
                    }
                }
                // Follow the snow berm with the post collar and the bottom of the mesh.
                auto Foot=[&](double Xp){
                    return At(Xp,17.4,UsePiste2027 ? .12+.036*std::sin(Xp*.17+Side*17.4) : 0.);
                };
                if(J%4==0 || (J==119 && Chunk==ChunkEnd-1)){
                    auto Post=[&](double Xp){
                        const double Yaw=FMath::RadiansToDegrees(std::atan2(alpin::center(Xp+2.)-alpin::center(Xp-2.),4.));
                        if(FencePostISM)FencePostXforms.Emplace(FRotator(0.,Yaw+(Side>0?0.:180.),0.),Foot(Xp),FVector::OneVector);
                        else Flags.Segment(Foot(Xp)-FVector(0,0,17),Foot(Xp)+FVector(0,0,135),3.7);
                    };
                    Post(J==119?X+1.:X);
                }
                // Authentic low-profile cut FIS spruce twigs (Tannenzweige) angled into the snowpack outside the blue line!
                if(BoughISM && (J%36==10)&&(!CustomArena||X<alpin::Finish-2.)){
                    const double BX=X+BoughRNG.FRandRange(-2.0f,2.0f);
                    const double BD=9.80+BoughRNG.FRandRange(0.f,0.65f);
                    const double BScale=BoughRNG.FRandRange(0.56f,0.74f);
                    const FRotator BRot(BoughRNG.FRandRange(18.f,32.f),BoughRNG.FRandRange(0.f,360.f),BoughRNG.FRandRange(-12.f,12.f));
                    const auto EdgesAtBough=Dye.at(BX);
                    const double Outside=Side>0?EdgesAtBough.right:-EdgesAtBough.left;
                    BoughXforms.Emplace(BRot,At(BX,Guided?Outside+BD-9.2:PreparedOffset(BX,BD),-.06),FVector(BScale));
                }
                // One four-metre bay per pair of posts. The hem meets the upper hooks.
                auto Hem=[&](int K){
                    const double T=(K%4)*.25,Bow=4.*T*(1.-T);
                    return Foot(Start+K)+FVector(0.,Side*(4.+7.*Bow),122.-9.*Bow);
                };
                const FVector A=Foot(X)+FVector(0.,Side*4.,-4.),B=Foot(X+1)+FVector(0.,Side*4.,-4.);
                const FVector C=Hem(J+1),D=Hem(J);
                const double U=(J%8)/8.;
                if(Net){
                    if(Side>0)Nets.Net(A,B,C,D,U,U+.125);
                    else Nets.Net(B,A,D,C,U+.125,U);
                }else for(double T:{.22,.52,.82})
                    Nets.Quad(FMath::Lerp(A,D,T),FMath::Lerp(B,C,T),FMath::Lerp(B,C,T+.065),FMath::Lerp(A,D,T+.065));
                Flags.Segment(D,C,1.55,4);
                Flags.Segment(FMath::Lerp(A,D,.32),FMath::Lerp(B,C,.32),.95,4);
            }
            if(Saplings.Num())for(int J=0;J<19;++J){
                const double X=Start+Fringes.FRandRange(0.f,120.f),D=Fringes.FRandRange(21.3f,45.f);
                const double Cover=Landscape.Ready()?Landscape.Density(X,alpin::center(X)+Side*D):.5;
                if(Fringes.FRand()>.8*Cover||X>alpin::Finish-35.||X<40.)continue;
                const int32 Variant=Fringes.RandRange(0,Saplings.Num()-1);
                const double Size=Fringes.FRandRange(.48f,1.52f);
                YoungTrees[Variant].Emplace(FRotator(0,Fringes.FRandRange(0.f,360.f),0),At(X,D,-.16*Size),FVector(Size));
            }
            // Thicker near-canopy groups darken the outer edge visible from the run.
            // They use the existing decorative tree batches and sit beyond the piste/net.
            if(Profiled&&Forest.Num())for(int J=0;J<32;++J){
                const double X=Start+Canopy.FRandRange(0.f,120.f);
                const double D=Canopy.FRandRange(31.f,57.f);
                if(X<34.||X>alpin::Finish-35.)continue;
                const double Cover=Landscape.Ready()?Landscape.Density(X,alpin::center(X)+Side*D):.5;
                if(Canopy.FRand()>.95*Cover)continue;
                const int32 Species=(J%5<4)?0:Forest.Num()-1;
                const double Size=Canopy.FRandRange(1.05f,1.55f);
                Transforms[Species].Emplace(FRotator(0,Canopy.FRandRange(0.f,360.f),0),At(X,D,-.6),FVector(Size));
            }
            for(int Tree=0;Tree<(Landscape.Ready()?104:60);++Tree){
                const double X=Start+RNG.FRandRange(0.f,120.f),D=RNG.FRandRange(20.f,83.f);
                if(Landscape.Ready()&&Fringes.FRand()>=Landscape.Density(X,alpin::center(X)+D*Side))continue;
                const FVector Base=At(X,D,-.6);
                const double Size=RNG.FRandRange(.56f,1.33f)*(Alpine?1.42:1.);
                if(Forest.Num()){
                    // Sample the original RNG stream once for every skipped branch.
                    for(int32 N=0;N<7*(1+9*2);++N)RNG.FRand();
                    const int32 Species=SnowForest&&Forest.Num()==2?(Grove.FRand()<.73f?0:1):Grove.RandRange(0,Forest.Num()-1);
                    const double Scale=SnowForest?Size*(Alpine?1./1.42:1.)*Grove.FRandRange(.93f,1.19f):Size*Grove.FRandRange(.398f,.552f);
                    // Cut a corridor for both lanes of the lift, including the tree crowns.
                    auto ClearOfLift=[&](double Offset){
                        if(Profiled)return !alpin::stelvio::liftCorridor(X,alpin::center(X)+Side*Offset);
                        if(!SnowForest||!Omega)return true;
                        if(!Alpine)return Side<0||std::abs(Offset-37.5)>8.;
                        const double Y=alpin::center(X)+Side*Offset;
                        for(double Cross=308.;Cross<alpin::Finish-110.;Cross+=645.){
                            const double Along=Y-alpin::center(Cross);
                            if(std::abs(Along)<220.&&std::abs(X-Cross-.46*Along)<8.5)return false;
                        }
                        return true;
                    };
                    if(ClearOfLift(D))Transforms[Species].Emplace(FRotator(0,Grove.FRandRange(0.f,360.f),0),Base,FVector(Scale));
                    // Fill the distant valley sides without adding physics objects.
                    if(Tree%2==0){
                        const double Far=Grove.FRandRange(87.f,224.f);
                        if(Landscape.Ready()&&Fringes.FRand()>=Landscape.Density(X,alpin::center(X)+Far*Side))continue;
                        if(!ClearOfLift(Far))continue;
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
                if(Landscape.Ready()){
                    const double RY=alpin::center(RX)+Side*RD;
                    const double Steep=std::abs(Terrain(RX,RY+2.)-Terrain(RX,RY-2.))*.25;
                    if(RX>alpin::Finish-35.||Fringes.FRand()>.15+.96*Steep||(Side>0&&std::abs(RD-37.5)<5.))continue;
                }
                if(RockISMs.Num()){
                    const double SafeD=FMath::Max(RD,19.0+R*0.012);
                    const double S=R*0.01;
                    const int32 Kind=RockRNG.RandRange(0,RockISMs.Num()-1);
                    const FVector Scale(S*RockRNG.FRandRange(.90f,1.25f),S*RockRNG.FRandRange(.90f,1.25f),S*RockRNG.FRandRange(.85f,1.35f));
                    const FRotator Rot(RockRNG.FRandRange(-7.f,7.f),RockRNG.FRandRange(0.f,360.f),RockRNG.FRandRange(-7.f,7.f));
                    RockTransforms[Kind].Emplace(Rot,At(RX,SafeD,Kind>=OldRocks?-.19*S:-.32*S),Scale);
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
        if(Alpine){
            Upload(Grooves,FColor(169,201,232),nullptr,false);
            Upload(Glints,FColor(236,246,254),nullptr,false);
            Upload(Shadows,FColor(53,91,109),nullptr,false);
            Upload(Needles,FColor(90,128,145),nullptr,false);
        }
        Upload(Ice,FColor(36,139,205));Upload(Wood,FColor(86,65,56),Bark);
        Upload(Fir,Alpine?FColor(9,53,62):FColor(24,74,63));Upload(Caps,FColor(249,251,253));Upload(Rock,FColor(87,99,119),Stone);
        Upload(Flags,FColor(215,51,27));Upload(Nets,FColor(255,35,22),Net);
        Upload(Binding,FColor(187,15,37),nullptr,false);
        if(Guys.P.Num())Upload(Guys,FColor(169,161,142),nullptr,false);
    }
    int32 YoungCount=0,LargeCount=0,ScanCount=0;
    for(int32 K=0;K<Saplings.Num();++K){
        if(Profiled)YoungTrees[K].RemoveAll([](const FTransform& Tree){
            const FVector P=Tree.GetLocation()*.01;
            return alpin::stelvio::liftCorridor(P.X,P.Y);
        });
        YoungCount+=YoungTrees[K].Num();
        Saplings[K]->AddInstances(YoungTrees[K],false,true,false);
    }
    for(const auto& Group:Transforms)LargeCount+=Group.Num();
    for(int32 K=OldRocks;K<RockISMs.Num();++K)ScanCount+=RockTransforms[K].Num();
    UE_LOG(LogTemp,Display,TEXT("ALPINE_NATURE trees=%d saplings=%d scans=%d variants=%d"),LargeCount,YoungCount,ScanCount,Saplings.Num()+RockISMs.Num()-OldRocks);
    if(Landscape.Detailed()&&SnowForest){
        TArray<FTransform> NearTrees;
        NearTrees.Reserve(LargeCount);
        for(const auto& Group:Transforms)NearTrees.Append(Group);
        Landscape.FillForest(NearTrees);
        AlpineForest::Plant(this,NearTrees,Landscape.ForestSeed(),false,Landscape.ForestInfill());
    }else for(int32 K=0;K<Forest.Num();++K)Forest[K]->AddInstances(Transforms[K],false,true,false);
    for(int32 K=0;K<RockISMs.Num();++K)RockISMs[K]->AddInstances(RockTransforms[K],false,true,false);
    GateWings.Reset();
    if(FencePostISM)FencePostISM->AddInstances(FencePostXforms,false,true,false);

    FAlpinBatch Red,Blue,White,Finish,Cable;
    for(int I=0;I<alpin::GateCount;++I){
        const auto G=alpin::gate(I);
        // Keep both timing poles on the simulation plane, rotate only the wings.
        const double Heading=std::atan2(alpin::center(G.x+6.)-alpin::center(G.x-6.),12.);
        const double DX=-std::sin(Heading),DY=std::cos(Heading);
        if(GateRedISM && GateBlueISM){
            auto& Dest=I%2?GateBlueXforms:GateRedXforms;
            for(int Sign:{-1,1}){
                const double GY=G.y+Sign*G.half;
                const double Z=Terrain(G.x,GY);
                const double DZ=Terrain(G.x+Sign*1.48*DX,GY+Sign*1.48*DY)-Z;
                const UStaticMesh* Mesh=(I%2?GateBlueISM:GateRedISM)->GetStaticMesh();
                const double Axis=Mesh->GetBounds().Origin.Y<0.?-1.:1.;
                const double Yaw=FMath::RadiansToDegrees(Heading)+(Sign==Axis?0.:180.);
                const double Roll=-Axis*FMath::RadiansToDegrees(std::atan2(DZ,1.48));
                Dest.Emplace(FRotator(0.,Yaw,Roll),Cm({G.x,GY,Z}),FVector(1.,std::hypot(1.48,DZ)/1.48,1.));
                // Anchor-to-anchor vector in world centimetres, including the bank.
                GateWings.Add(FGateWing{I%2?GateBlueISM:GateRedISM,Dest.Num()-1,Dest.Last(),
                    FVector(Sign*148.*DX,Sign*148.*DY,DZ*100.)});
                // Place fresh low-angled green FIS spruce twigs just outside each gate outer pole for optical contrast!
                if(BoughISM){
                    const double BX=G.x+Sign*1.65*DX,BY=GY+Sign*1.65*DY;
                    if(std::abs(BY-alpin::center(BX))<16.2){
                        const FRotator BRot(BoughRNG.FRandRange(16.f,28.f),BoughRNG.FRandRange(0.f,360.f),BoughRNG.FRandRange(-10.f,10.f));
                        BoughXforms.Emplace(BRot,Cm({BX,BY,Terrain(BX,BY)-.06}),FVector(BoughRNG.FRandRange(0.68f,0.86f)));
                    }
                }
            }
            continue;
        }
        auto& Cloth=I%2?Blue:Red;
        for(int Sign:{-1,1}){
            const double Y=G.y+Sign*G.half;
            auto Flag=[&](double D,double Z){return Cm({G.x+Sign*D*DX+.12*std::sin(D*4),Y+Sign*D*DY,Terrain(G.x+Sign*D*DX,Y+Sign*D*DY)+Z});};
            Cloth.Segment(Flag(0,-.18),Flag(0,2.1),3.6);
            White.Segment(Flag(1.48,-.18),Flag(1.48,2.1),3.2);
            for(int J=0;J<6;++J){
                double A=J*1.48/6.,B=(J+1)*1.48/6.;
                Cloth.Quad(Flag(A,.82),Flag(B,.82),Flag(B,1.94),Flag(A,1.94));
                if(Alpine){
                    // Two peak outlines, following the folds of the flag.
                    auto Summit=[&](double D,double Z){
                        const double Height=D<.74?1.15+.54*(1.-std::abs(D-.49)/.49):
                            1.15+.39*(1.-std::abs(D-.9867)/.4933);
                        return Flag(D,Height+Z)+FVector(-1.,0.,0.);
                    };
                    White.Quad(Summit(A,0.),Summit(B,0.),Summit(B,.12),Summit(A,.12));
                }else White.Quad(Flag(A,1.6)+FVector(-1,0,0),Flag(B,1.6)+FVector(-1,0,0),Flag(B,1.72)+FVector(-1,0,0),Flag(A,1.72)+FVector(-1,0,0));
            }
        }
    }
    UploadGates(GateRedISM,GateBlueISM,GateRedXforms,GateBlueXforms);
    if(BoughISM)BoughISM->AddInstances(BoughXforms,false,true,false);

    // Authentic World Cup Sponsor Safety Skirts mounted cleanly INSIDE the orange B-net at Start & Finish!
    if(UsePiste2027){
        if(auto* BannerMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16World2027/Materials/M_Arch2027_Banner.M_Arch2027_Banner"),nullptr,LOAD_NoWarn)){
            FAlpinBatch Banners;
            struct FBannerZone{double XStart,XEnd,U0,U1;};
            // Start uses "ALPIN RACING // WORLD CUP 2027" (no ZIEL); Finish uses full "... // ZIEL" top strip (V=[0.004..0.372])
            const FBannerZone Zones[]={
                {0.,60.,0.00,0.742},
                {alpin::Finish-72.,alpin::Finish+6.,0.00,1.00}
            };
            for(const auto& ZRange:Zones){
                for(int Side:{-1,1}){
                    for(double BX=ZRange.XStart;BX<ZRange.XEnd;BX+=6.0){
                        const double X0=BX,X1=FMath::Min(BX+6.0,ZRange.XEnd);
                        // 28cm inside orange B-net (D=17.4m) so orange mesh rises cleanly behind & above with zero Z-fighting!
                        const double Y0=alpin::center(X0)+17.12*Side,Y1=alpin::center(X1)+17.12*Side;
                        const double Z0=Terrain(X0,Y0),Z1=Terrain(X1,Y1);
                        const FVector P0B=Cm({X0,Y0,Z0+.03}),P1B=Cm({X1,Y1,Z1+.03});
                        const FVector P1T=Cm({X1,Y1,Z1+1.04}),P0T=Cm({X0,Y0,Z0+1.04});
                        // Face inward toward piste (proven front-face winding) AND keep text reading left-to-right on BOTH sides!
                        if(Side>0)Banners.NetUV(P0B,P1B,P1T,P0T,ZRange.U1,ZRange.U0,0.372,0.004);
                        else Banners.NetUV(P1B,P0B,P0T,P1T,ZRange.U1,ZRange.U0,0.372,0.004);
                    }
                }
            }
            Upload(Banners,FColor(18,32,58),BannerMat);
        }
    }

    const double F=alpin::Finish,Y=alpin::center(F),Z=alpin::height(F,Y);
    auto* FinishArchMesh=Winter&&!CustomArena?LoadObject<UStaticMesh>(nullptr,TEXT("/Game/SC16World2027/Course/SM_FinishArch_2027/SM_FinishArch_2027/StaticMeshes/SM_FinishArch_2027.SM_FinishArch_2027"),nullptr,LOAD_NoWarn):nullptr;
    if(FinishArchMesh){
        const double ZL=alpin::height(F,Y-17.),ZR=alpin::height(F,Y+17.);
        auto* Arch=NewObject<UStaticMeshComponent>(this);
        Arch->SetStaticMesh(FinishArchMesh);
        Arch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Arch->SetCanEverAffectNavigation(false);
        Arch->SetRelativeLocationAndRotation(Cm({F,Y,(ZL+ZR)*.5-.12}),
            FRotationMatrix::MakeFromXY(FVector::ForwardVector,FVector(0.,3400.,(ZR-ZL)*100.)).ToQuat());
        Add(Arch);
    }else if(!CustomArena){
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
        auto SurfNormal=[&Terrain](double PX,double PY){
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
            auto Connect=[&](const TArray<FTransform>& TowerXforms,bool Gondolas,bool ChairRoute=false){
                if(Gondolas&&Landscape.Ready()&&!Omega)Landscape.Cabins(this,TowerXforms);
                TowerCount+=TowerXforms.Num();
                TowerISM->AddInstances(TowerXforms,false,true,false);
                TArray<FVector> ChairLaneA,ChairLaneB;
                // Use the rendered cable segments as the carrier path so that the
                // grip remains on the wire, including between the sheave grooves.
                constexpr int32 Segs=6;
                if(ChairRoute){
                    ChairLaneA.Reserve(1+Segs*TowerXforms.Num());
                    ChairLaneB.Reserve(1+Segs*TowerXforms.Num());
                }
                double MinWireHeight=1.e9;
                for(int32 T=0;T+1<TowerXforms.Num();++T){
                    for(double SideY:{-322.,322.}){
                        const FVector P0=TowerXforms[T].TransformPosition(FVector(0.,SideY,1410.));
                        const FVector P1=TowerXforms[T+1].TransformPosition(FVector(0.,SideY,1410.));
                        if(Gondolas&&Omega){
                            const double Fraction=SideY>0.?1./3.:2./3.;
                            const FVector Hook=FMath::Lerp(P0,P1,Fraction)-FVector(0,0,840.*Fraction*(1.-Fraction));
                            if(Hook.Z>100.*Terrain(Hook.X*.01,Hook.Y*.01)+650.)
                                Omega->AddInstance(FTransform(FRotator(0,(P1-P0).Rotation().Yaw,0),Hook),true);
                        }
                        auto& Lane=SideY<0.?ChairLaneA:ChairLaneB;
                        if(ChairRoute&&T==0)Lane.Add(P0);
                        FVector A=P0;
                        for(int32 S=1;S<=Segs;++S){
                            const double U=double(S)/Segs;
                            const FVector B=FMath::Lerp(P0,P1,U)-FVector(0.,0.,840.*U*(1.-U));
                            Cable.Segment(A,B,3.8,5);
                            if(ChairRoute){
                                Lane.Add(B);
                                for(int32 J=0;J<=4;++J){
                                    const FVector Point=FMath::Lerp(A,B,J*.25);
                                    MinWireHeight=FMath::Min(MinWireHeight,Point.Z*.01-Terrain(Point.X*.01,Point.Y*.01));
                                }
                            }
                            A=B;
                        }
                    }
                }
                if(ChairRoute){
                    auto* Motion=NewObject<UStelvioChairliftComponent>(this);
                    Motion->RegisterComponent();
                    StelvioChairLines.Add(Motion);
                    UE_LOG(LogTemp,Display,TEXT("ALPIN_LIFT_WIRE min_ground_m=%.2f"),MinWireHeight);
                    auto LoadChair=[](const TCHAR* Name){
                        const FString Id(Name),Path=TEXT("/Game/Alpine/Lifts/")+Id+TEXT(".")+Id;
                        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn);
                        if(!Mesh)UE_LOG(LogTemp,Warning,TEXT("ALPIN_LIFT_CHAIR missing mesh %s"),*Path);
                        return Mesh;
                    };
                    auto* Empty=LoadChair(TEXT("SM_ChairOpen"));
                    auto* Blue=LoadChair(TEXT("SM_ChairBlue"));
                    auto* Red=LoadChair(TEXT("SM_ChairRed"));
                    Motion->Configure(ChairLaneA,ChairLaneB,Empty,Blue,Red);
                    if(Empty&&Blue&&Red&&FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture"))){
                        // Sample both moving lanes, including each outer seat.
                        // The seat mesh origin is the grip on the wire.
                        double Drop=0.,HalfSpan=0.;
                        for(auto* Chair:{Empty,Blue,Red}){
                            const FBox Box=Chair->GetBoundingBox();
                            Drop=FMath::Max(Drop,-Box.Min.Z);
                            HalfSpan=FMath::Max(HalfSpan,FMath::Max(-Box.Min.Y,Box.Max.Y));
                        }
                        double MinSeat=1.e9,MinNet=1.e9,MinOffset=1.e9;
                        for(const auto& Mast:TowerXforms){
                            const auto P=Mast.GetLocation()*.01;
                            MinOffset=FMath::Min(MinOffset,FMath::Abs(P.Y-alpin::center(P.X)));
                        }
                        for(const auto* Path:{&ChairLaneA,&ChairLaneB})for(int32 I=1;I<Path->Num();++I){
                            const auto A=(*Path)[I-1],B=(*Path)[I];
                            const FVector Across=FVector::CrossProduct(FVector::UpVector,B-A).GetSafeNormal();
                            const int32 Steps=FMath::CeilToInt((B-A).Size()/40.);
                            for(int32 J=0;J<Steps;++J)for(double Side:{-HalfSpan,0.,HalfSpan}){
                                const auto P=(FMath::Lerp(A,B,double(J)/Steps)+Across*Side)*.01;
                                const double Clearance=P.Z-Drop*.01-Terrain(P.X,P.Y);
                                MinSeat=FMath::Min(MinSeat,Clearance);
                                const double D=FMath::Abs(P.Y-alpin::center(P.X));
                                if(D>=15.&&D<=27.)MinNet=FMath::Min(MinNet,Clearance-3.26);
                            }
                        }
                        // -1 signals a line that never crosses the net corridor.
                        if(MinNet==1.e9)MinNet=-1.;
                        UE_LOG(LogTemp,Display,TEXT("ALPIN_LIFT_CHECK seat_ground_m=%.2f seat_net_m=%.2f mast_offset_m=%.2f drop_cm=%.1f"),
                            MinSeat,MinNet,MinOffset,Drop);
                    }
                }
            };
            if(Profiled){
                auto PlaceLine=[&](const auto& Route,bool Gondolas,bool ChairRoute=false,double MastCm=1410.,double CrossingCm=760.){
                    TArray<FTransform> Pylons;
                    for(int32 I=0;I<int32(UE_ARRAY_COUNT(Route));++I){
                        const auto P=Route[I];
                        const auto A=Route[I?I-1:0];
                        const auto B=Route[FMath::Min(I+1,int32(UE_ARRAY_COUNT(Route))-1)];
                        const double Yaw=FMath::RadiansToDegrees(std::atan2(B.y-A.y,B.x-A.x));
                        Pylons.Emplace(FRotator(0.,Yaw,0.),Cm({P.x,P.y,Terrain(P.x,P.y)-.25}),FVector(1.,1.,MastCm/1410.));
                    }
                    // Adjust the mast height where the reconstructed terrain is
                    // convex. Cable sag peaks at 2.10 m between adjacent towers.
                    for(int32 I=1;I<Pylons.Num();++I){
                        const auto A=Pylons[I-1].GetLocation(),B=Pylons[I].GetLocation();
                        double Extra=0.;
                        for(int32 J=1;J<16;++J){
                            const double T=J/16.;
                            const FVector P=FMath::Lerp(A,B,T);
                            Extra=FMath::Max(Extra,100.*Terrain(P.X*.01,P.Y*.01)+760.+840.*T*(1.-T)-P.Z-MastCm);
                        }
                        // Check both seat edges on a cross-slope, not only the tower centre.
                        if(ChairRoute)for(double Across:{-445.,445.}){
                            const FVector AEdge=Pylons[I-1].TransformPosition(FVector(0.,Across,0.));
                            const FVector BEdge=Pylons[I].TransformPosition(FVector(0.,Across,0.));
                            for(int32 J=0;J<=32;++J){
                                const double U=J/32.;
                                const FVector Point=FMath::Lerp(AEdge,BEdge,U);
                                const double Floor=100.*Terrain(Point.X*.01,Point.Y*.01);
                                const double Required=FMath::Abs(Point.Y*.01-alpin::center(Point.X*.01))<30.?CrossingCm:760.;
                                Extra=FMath::Max(Extra,Floor+Required+840.*U*(1.-U)-Point.Z-MastCm);
                            }
                        }
                        if(Extra>0.)for(int32 Q:{I-1,I}){
                            const double H=FMath::Max(Pylons[Q].GetScale3D().Z,(MastCm+Extra)/1410.);
                            Pylons[Q].SetScale3D(FVector(1.,1.,H));
                        }
                    }
                    Connect(Pylons,Gondolas,ChairRoute);
                };
                PlaceLine(alpin::stelvio::Gondola,true);
                // Preserve the surveyed Ciuk/Laghetti line and the separate valley
                // gondola. A short upper forest-edge reference span is a visual
                // reconstruction for Paris 00:07.32, not a confirmed historic axis.
                PlaceLine(alpin::stelvio::Ciuk,false,true);
                PlaceLine(alpin::stelvio::UpperForestReference,false,true,alpin::stelvio::UpperForestMastCm,824.);
            }else{
                TArray<FTransform> TowerXforms;
                for(double TX=55.;TX<alpin::Finish-50.;TX+=185.){
                    const double TY=alpin::center(TX)+37.5;
                    const double TYPrev=alpin::center(TX-20.)+37.5,TYNext=alpin::center(TX+20.)+37.5;
                    const double Yaw=FMath::RadiansToDegrees(std::atan2(TYNext-TYPrev,40.));
                    TowerXforms.Emplace(FRotator(0.,Yaw,0.),Cm({TX,TY,Terrain(TX,TY)-.25}),FVector::OneVector);
                }
                Connect(TowerXforms,true);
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
    if(SnowForest||Omega){
        UE_LOG(LogTemp,Display,TEXT("ALPIN_WINTER trees=%d species=%d cabins=%d"),
            SnowForest?LargeCount:0,SnowForest?Forest.Num():0,Omega?Omega->GetInstanceCount():0);
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_WORLD2027 piste2027=%d boughs=%d gates=%d/%d fence=%d rocks=%d arch=%d start=%d cannons=%d towers=%d groomers=%d"),
        int32(UsePiste2027),BoughXforms.Num(),GateRedXforms.Num(),GateBlueXforms.Num(),FencePostXforms.Num(),RockISMs.Num(),
        int32(FinishArchMesh!=nullptr),int32(StartHouseMesh!=nullptr),CannonCount,TowerCount,GroomerCount);

    Upload(Red,FColor(235,47,37));Upload(Blue,FColor(20,86,230));Upload(White,FColor::White);
    Upload(Finish,FColor(17,26,38));Upload(Cable,FColor(28,34,42));
    Sky->RecaptureSky();
}

void AAlpinRacer::BindRiderEffects(){
    // Keep the ski materials and replace only the current body's bindings.
    FrostMats.RemoveAll([](const auto& MID){
        return !MID||!MID->Parent||MID->Parent->GetName().Contains(TEXT("Boots"))||
            MID->Parent->GetName().Contains(TEXT("RaceSuit"));
    });
    WindMats.Reset();
    if(Athlete){
        const int32 NumMats=Athlete->GetNumMaterials();
        for(int32 Slot=0;Slot<NumMats;++Slot){
            if(auto* Mat=Athlete->GetMaterial(Slot)){
                auto* MID=Cast<UMaterialInstanceDynamic>(Mat);
                const FString Name=MID&&MID->Parent?MID->Parent->GetName():Mat->GetName();
                const bool NeedFrost=Name.Contains(TEXT("Boots")) || Name.Contains(TEXT("RaceSuit"));
                const bool NeedWind=Name.Contains(TEXT("RaceBib")) || Name.Contains(TEXT("RaceSuit"));
                if(NeedFrost || NeedWind){
                    if(!MID)MID=Athlete->CreateAndSetMaterialInstanceDynamicFromMaterial(Slot,Mat);
                    if(MID){
                        if(NeedFrost)FrostMats.Add(MID);
                        if(NeedWind)WindMats.Add(MID);
                    }
                }
            }
        }
    }
}

void AAlpinRacer::BuildRacers(){
    // A generated course can still use the animated 2027 racer and equipment.
    const bool Model=!RacingMode::SourceOnly()||RacingMode::Remaster();
    if(Model)Athlete=CreateRacerVisual(this,Motions);
    auto* Equipment=Model?LoadRaceSki():nullptr;
    auto* PoleMesh=RacingMode::Legacy()||!Model?nullptr:LoadRacePole();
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
    const bool Alpine=RacingMode::SourceOnly();
    const FColor Suit=Alpine?FColor(246,50,21):FColor(235,65,25);
    const FColor Dark(23,32,55),Snow(240,248,255),Ghost(54,211,242);
    const FColor Glass=Alpine?FColor(0,193,222):FColor(16,177,204);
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
        Part(Ball,Dark);Part(Ball,Suit);Part(Ball,Alpine?Suit:Snow);Part(Ball,Glass);Part(Ball,Snow);
        Part(Ball,Dark);Part(Ball,Suit);
        for(int Side=0;Side<2;++Side){
            Part(Box,Alpine?Glass:Dark);Part(Box,Suit);Part(Box,Alpine?Dark:Snow);Part(Ball,Suit);Part(Ball,Dark);Part(Ball,Alpine?Dark:Snow);
            Part(Ball,Suit);Part(Ball,Dark);Part(Ball,Dark);
            Part(Tube,Alpine?Dark:Snow);Part(Ball,Alpine?Suit:Dark);
            if(!I&&RacingMode::Legacy()){
                LegacyPoleParts.Add(Body.Last(1));
                LegacyPoleParts.Add(Body.Last());
            }
        }
    }

    if(RacingMode::SourceOnly()){
        if(!Athlete)SonnenjochArt::RacingKit(this,Body,[this](FColor Tint){return ColorMaterial(Tint);});
        SkiTracksMesh=NewObject<UProceduralMeshComponent>(this);
        SkiTracksMesh->SetupAttachment(GetRootComponent());
        SkiTracksMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SkiTracksMesh->SetCanEverAffectNavigation(false);
        SkiTracksMesh->SetCastShadow(false);
        SkiTracksMesh->SetMaterial(0,ColorMaterial(FColor(139,181,218)));
        SkiTracksMesh->RegisterComponent();
        SkiTracksMesh->SetVisibility(false);
        return;
    }
    if(RacingMode::Legacy())return;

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
    WindMPC=LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/SC16World2027/MPC_AlpinWind.MPC_AlpinWind"),nullptr,LOAD_NoWarn);
    if(SkiTracksMesh)SkiTracksMesh->SetTranslucentSortPriority(0);
    if(SnowSprayMesh)SnowSprayMesh->SetTranslucentSortPriority(5);

    // The moving fill creates a visible pool of light on shaded ice.
    if(!WinterSun){
        RiderRimLight=NewObject<UPointLightComponent>(this);
        RiderRimLight->SetMobility(EComponentMobility::Movable);
        RiderRimLight->SetIntensityUnits(ELightUnits::Candelas);
        RiderRimLight->SetIntensity(2.4f);
        RiderRimLight->SetAttenuationRadius(460.f);
        RiderRimLight->SetLightColor(FLinearColor(0.76f,0.90f,1.0f));
        RiderRimLight->SetCastShadows(false);
        RiderRimLight->SetupAttachment(GetRootComponent());
        RiderRimLight->RegisterComponent();
    }

    FrostMats.Reset();
    BindRiderEffects();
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
    UE_LOG(LogTemp,Display,TEXT("ALPIN_RIDER_FX tracks=%d spray=%d frost_mats=%d wind_mats=%d wind_mpc=%d"),
        int32(SkiTracksMesh!=nullptr),int32(SnowSprayMesh!=nullptr),FrostMats.Num(),WindMats.Num(),int32(WindMPC!=nullptr));
}

void AAlpinRacer::PlaceRacer(int32 Index,const alpin::State* Snapshot){
    int32 K=Index*(Body.Num()/2);
    const bool WithSkis=RaceSkis.Num()==4;
    const bool WithPoles=Index==0 && RacePoles.Num()==2;
    if(WithSkis)for(int32 Side=0;Side<2;++Side)RaceSkis[2*Index+Side]->SetVisibility(Snapshot!=nullptr);
    if(!Snapshot){
        if(Index==0 && Athlete)Athlete->SetVisibility(false);
        if(WithPoles)for(auto& P:RacePoles)P->SetVisibility(false);
        for(int32 I=0;I<Body.Num()/2;++I)Body[K+I]->SetVisibility(false,RacingMode::SourceOnly());
        return;
    }
    const auto& S=*Snapshot;auto Pose=alpin::pose(S);
    bool Detailed=false;
    alpin::RiderMotion Motion;
    const bool Modern=!RacingMode::Legacy();
    if(Index==0 && Athlete){
        const bool Replay=Mode==Phase::Replay;
        const auto& History=Replay?(ReferenceReplay?ReferenceFrames:Previous):LiveTrail;
        const double FaceTime=Replay?RunoutFrame*alpin::Dt:ResultSeconds;
        const bool PersonalBest=HasRecord && !(Replay && ReferenceReplay);
        const auto Face=RacingMode::Legacy()?alpin::Expression{}:alpin::racerExpression(S,History,FaceTime,PersonalBest);
        if(Modern)Motion=alpin::rider::sample(S,History);
        Detailed=UpdateRacerVisual(Athlete,Motions,S,Face,ResultSeconds,Modern?&Motion:nullptr);
    }
    if(Index==0 && Athlete)Athlete->SetVisibility(Detailed);
    if(WithSkis)FitRaceSkis(Detailed?Athlete.Get():nullptr,S,Pose,RaceSkis[Index*2],RaceSkis[Index*2+1],Motion.stride);
    FVector Grips[2];
    const bool HasGrips=Detailed && GetRacerHandPositions(Athlete,Grips[0],Grips[1]);
    const V Forward={std::cos(S.yaw),std::sin(S.yaw),0},Up={0,0,1};
    auto Link=[&](V A,V B,double Width,double Depth,double Extra=0.){
        const int32 Part=K%29;
        const int32 Limb=Part>=7?(Part-7)%11:-1;
        const bool SkiPart=Limb==0 || Limb==1;
        const bool Show=SkiPart?!WithSkis:(!Detailed || (HasGrips && Limb>=9 && !WithPoles));
        auto* Mesh=Body[K++].Get();Mesh->SetVisibility(Show,RacingMode::SourceOnly());
        if(!Show)return;
        const FVector Axis=Cm(B-A),Side=Cm(Pose.right);
        Mesh->SetWorldLocationAndRotation(Cm((A+B)*.5),FRotationMatrix::MakeFromZY(Axis,Side).ToQuat());
        Mesh->SetWorldScale3D(FVector(Depth,Width,Axis.Size()*.01+Extra));
    };
    Link(Pose.hip-Up*.1,Pose.hip+Up*.14,.4,.32,.045);
    Link(Pose.hip,Pose.shoulders,.462,.334,.18);
    Link(Pose.head-Up*.128,Pose.head+Up*.145,.29,.315,.01);
    Link(Pose.head+Forward*.086-Up*.048,Pose.head+Forward*.086+Up*.052,.302,.199,.015);
    const bool Alpine=RacingMode::SourceOnly();
    Link(Pose.hip+(Pose.shoulders-Pose.hip)*.45,Pose.hip+(Pose.shoulders-Pose.hip)*.77,Alpine?.32:.483,Alpine?.22:.35,.01);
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
            const double TuckSmooth=alpin::rider::ease(S.tuck);
            if(Modern){
                // The inside basket trails low, the outside one swings clear.
                // Keep shaft length constant from the grip through recovery.
                const double Flight=Motion.airborne();
                const double Inside=Motion.inside(Sign)*(1.-Flight),Outside=Motion.outside(Sign)*(1.-Flight);
                const double Compact=alpin::rider::ease(Motion.tuck(S.tuck))*(1.-Inside-Outside)*(1.-Flight);
                // After planting, the baskets rise behind the straightening arms.
                const double Release=alpin::rider::ease((Motion.push-.43)/.48)*(1.-Motion.plant);
                const double Sweep=.17+.21*Compact+.15*Outside+.09*Motion.push+.21*Release;
                const double Drop=.35-.14*Compact-.21*Inside-.18*Flight+.38*Motion.push-1.32*Release;
                const V Trail=Back*(1.-.84*Motion.plant)+Pose.right*(Sign*Sweep)
                    -Up*(Drop+.68*Motion.plant);
                constexpr double Length=1.18;
                Pole=Grip+Trail.norm()*Length;
                // Rotate a low basket up around the hand. Clamping only its
                // height would change the length of the shaft during a push.
                for(int Pass=0;Pass<2;++Pass){
                    const double Floor=alpin::height(Pole.x,Pole.y)+.055;
                    if(Pole.z>=Floor)break;
                    const double Rise=alpin::clamp(Floor-Grip.z,-Length,Length);
                    const V Horizontal=V{Trail.x,Trail.y,0.}.norm();
                    Pole=Grip+Horizontal*std::sqrt(Length*Length-Rise*Rise)+Up*Rise;
                }
            }else{
                double LatFlare=FMath::Lerp(.24,.085,TuckSmooth);
                double VertDrop=FMath::Lerp(-.24,.035,TuckSmooth);
                double PoleLen=FMath::Lerp(1.14,1.18,TuckSmooth);
                if(!S.grounded){
                    LatFlare=FMath::Lerp(LatFlare,.13,.65);
                    VertDrop=FMath::Lerp(VertDrop,-.06,.65);
                }
                const double Chatter=S.grounded&&S.measuredSpeed()>18.
                    ?0.011*alpin::clamp((S.measuredSpeed()-18.)/22.,0.,1.)*std::sin(S.x*6.3+I*2.1):0.;
                Pole=Grip+Back*PoleLen+Pose.right*(Sign*LatFlare)+Up*(VertDrop+Chatter);
                Pole.z=std::max(Pole.z,alpin::height(Pole.x,Pole.y)+.055);
            }
        }
        if(WithPoles){
            const FVector GPos=Cm(Grip),PPos=Cm(Pole),PAxis=PPos-GPos;
            const double PLen=PAxis.Size();
            const bool ShowPole=HasGrips && PLen>10.;
            RacePoles[I]->SetVisibility(ShowPole);
            if(ShowPole){
                const double TuckSmooth=alpin::clamp(S.tuck,0.,1.);
                const FVector PoleRef=FMath::Lerp(Cm(Pose.right)*Sign,FVector(0.,0.,1.),TuckSmooth*0.42).GetSafeNormal();
                RacePoles[I]->SetWorldLocationAndRotation(GPos,FRotationMatrix::MakeFromZY(PAxis,PoleRef).ToQuat());
                RacePoles[I]->SetWorldScale3D(FVector(1.,1.,PLen*.01));
            }
        }
        Link(Grip,Pole,.014,.014);
        Link(Pole+Forward*.064,Pole+Forward*.093,Alpine?.06:.094,Alpine?.06:.094);
    }
}

void AAlpinRacer::UpdateRiderFX(const alpin::State& S,const std::vector<alpin::State>* History,int32 HistoryIndex){
    if(CourseSurface&&SurfaceWeather!=S.weather){
        SurfaceWeather=S.weather;
        ModernCourse::Snow::Adjust(CourseSurface,SurfaceWeather);
    }
    // Phase 4 Rider Follow Rim-Light positioned slightly ahead & above racer for crisp silhouette specular rim
    if(RiderRimLight){
        const FVector FwdDir(std::cos(S.yaw),std::sin(S.yaw),0.);
        const FVector RimPos=Cm({S.x,S.y,S.z})+FwdDir*175.+FVector(0.,0.,210.);
        RiderRimLight->SetWorldLocation(RimPos);
    }

    // Reconstruct contact from 100 Hz poses. Seeks, pauses and skipped renders
    // use the same impulse, and the timing plane stays independent of the mesh.
    if(History && HistoryIndex>=0 && HistoryIndex<int32(History->size())){
        for(auto& Wing:GateWings){
            auto* Component=Wing.Mesh.Get();
            if(!Component)continue;
            // Sweep body points against each upright separately, including the
            // outside pole. Sample the whole contact interval at simulation rate.
            for(int32 Pole=0;Pole<2;++Pole){
                const FVector Base=Wing.Rest.GetTranslation()+(Pole?Wing.Span:FVector::ZeroVector);
                double Angle=0.;
                if(std::abs(Base.X-S.x*100.)<4200. && std::abs(Base.Y-S.y*100.)<(alpin::Original?4200.:1800.)){
                    const FVector Shaft=Wing.Rest.GetRotation().GetUpVector()*210.;
                    for(int32 K=FMath::Max(1,HistoryIndex-75);K<=HistoryIndex;++K){
                        const auto& R=(*History)[K];
                        const auto& Prev=(*History)[K-1];
                        if(std::abs(Base.X-R.x*100.)>180. || std::abs(Base.Y-R.y*100.)>170.
                            || std::abs(R.x-Prev.x)>1.5 || std::abs(R.y-Prev.y)>1.5)continue;
                        const auto A=alpin::pose(Prev),B=alpin::pose(R);
                        auto Touch=[&](alpin::V From,alpin::V To,double Radius){
                            FVector Body,Post;
                            FMath::SegmentDistToSegmentSafe(Cm(From),Cm(To),Base,Base+Shaft,Body,Post);
                            return FVector::DistSquared(Body,Post)<=FMath::Square(Radius+1.6);
                        };
                        bool Hit=Touch(A.hip,B.hip,19.) || Touch(A.head,B.head,15.) || Touch(A.shoulders,B.shoulders,18.);
                        for(int32 J=0;J<2 && !Hit;++J){
                            const double Side=J? .19:-.19;
                            Hit=Touch(A.shoulders+A.right*Side,B.shoulders+B.right*Side,10.)
                                || Touch(A.elbows[J],B.elbows[J],9.) || Touch(A.hands[J],B.hands[J],8.)
                                || Touch(A.knees[J],B.knees[J],10.) || Touch(A.feet[J],B.feet[J],8.);
                        }
                        if(!Hit)continue;
                        const double Age=(HistoryIndex-K+.5)/double(alpin::Hz);
                        Angle=.86*FMath::Clamp(R.measuredSpeed()/36.,0.,1.)*std::exp(-8.*Age)*std::sin(26.*Age);
                        if(alpin::Original){
                            // The gate shader normalises the hinge axis toward +X.
                            // SC16 can run in either direction across the valley.
                            FVector Bend=FVector::CrossProduct(Wing.Span,Shaft);
                            if(Bend.X<0.)Bend=-Bend;
                            if(Bend.X*(R.x-Prev.x)+Bend.Y*(R.y-Prev.y)<0.)Angle=-Angle;
                        }
                        break;
                    }
                }
                const bool Moving=std::abs(Angle)>.0005;
                if(Moving || Wing.Moving[Pole]){
                    Component->SetCustomDataValue(Wing.Index,9+Pole,Moving?float(Angle):0.f,true);
                    if(CaptureRun && Moving!=Wing.Moving[Pole])
                        UE_LOG(LogTemp,Display,TEXT("GATE_FLEX frame=%d pole=%d active=%d"),HistoryIndex,Pole,int32(Moving));
                    Wing.Moving[Pole]=Moving;
                }
            }
        }
    }

    // Drive GPU Flag Wind & Racer Slipstream Wake + Alpine Forest Sway via MPC_AlpinWind
    if(WindMPC && GetWorld()){
        if(auto* Inst=GetWorld()->GetParameterCollectionInstance(WindMPC)){
            Inst->SetVectorParameterValue(TEXT("RacerPosSpeed"),
                FLinearColor(float(S.x*100.),float(S.y*100.),float(S.z*100.),(CaptureRun && FParse::Param(FCommandLine::Get(),TEXT("NoGateWake")))?0.f:float(S.measuredSpeed())));
            Inst->SetVectorParameterValue(TEXT("RacerForward"),
                FLinearColor(float(std::cos(S.yaw)),float(std::sin(S.yaw)),0.f,float(S.tick)/float(alpin::Hz)));
            const float WeatherWind=(S.weather==2)?1.40f:(S.weather==1||S.weather==3)?1.18f:1.0f;
            Inst->SetScalarParameterValue(TEXT("WindStrength"),WeatherWind);
        }
    }

    // 1. Dynamic Snow/Frost Accumulation on Boots, Lower Suit & Skis
    const float BootZ=RaceSkis.Num()>=2
        ?0.5f*float(RaceSkis[0]->GetComponentLocation().Z+RaceSkis[1]->GetComponentLocation().Z)
        :float(S.z*100.);
    const float RunFrost=FMath::Clamp(float(S.x/1100.),0.f,.42f);
    const float ActiveFrost=.22f*FMath::Clamp(float(std::abs(S.steer)+S.brake),0.f,1.f)
        +.20f*FMath::Clamp(float(S.impact*2.5),0.f,1.f);
    const float SnowAcc=FMath::Clamp(RunFrost+ActiveFrost,0.f,.68f);
    for(auto& MID:FrostMats){
        if(!MID)continue;
        const bool IsSuit=MID->Parent && MID->Parent->GetName().Contains(TEXT("Suit"));
        MID->SetScalarParameterValue(TEXT("SnowAccumulation"),IsSuit?SnowAcc*0.62f:SnowAcc);
        MID->SetScalarParameterValue(TEXT("BootWorldZ"),BootZ);
    }
    const float WindSpeedKmh=float(S.measuredSpeed()*3.6);
    const float WindFac=FMath::Clamp((WindSpeedKmh-52.f)/88.f,0.f,1.f);
    for(auto& MID:WindMats){
        if(!MID)continue;
        const bool IsBib=MID->Parent && MID->Parent->GetName().Contains(TEXT("Bib"));
        MID->SetScalarParameterValue(TEXT("BootWorldZ"),BootZ);
        MID->SetScalarParameterValue(TEXT("WindFlutter"),WindFac*(IsBib?0.36f:0.15f));
    }

    auto GetSample=[&](int32 BackTicks,alpin::State& Out)->bool {
        if(!History || History->empty() || HistoryIndex<0)return false;
        const int32 Idx=HistoryIndex-BackTicks;
        if(Idx<0 || Idx>=int32(History->size()))return false;
        Out=(*History)[Idx];
        return true;
    };

    // 2. Carved Twin Ski Tracks (Deterministic ribbon strips behind both skis, breaking cleanly in air)
    if(SkiTracksMesh){
        TArray<FVector> Verts,Norms;
        TArray<int32> Tris;
        TArray<FVector2D> UVs;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangs;
        Verts.Reserve(360);Norms.Reserve(360);Tris.Reserve(1024);UVs.Reserve(360);Colors.Reserve(360);

        constexpr int32 MaxBack=180,Stride=2;
        for(int32 Side=0;Side<2;++Side){
            bool PrevValid=false;
            FVector PrevPos;
            double DistV=0.;
            int32 PrevIdxL=0,PrevIdxR=0;
            for(int32 Back=0;Back<=MaxBack;Back+=Stride){
                alpin::State H;
                if(!GetSample(Back,H) || !H.grounded){PrevValid=false;continue;}
                const auto HP=alpin::pose(H);
                const V Foot=HP.feet[Side];
                const double GroundZ=alpin::height(Foot.x,Foot.y)+(RacingMode::SourceOnly()?.018:.032);
                const FVector Pos=Cm({Foot.x,Foot.y,GroundZ});
                if(PrevValid){
                    const double StepCm=FVector::Dist(PrevPos,Pos);
                    if(StepCm>450. || StepCm<2.){PrevValid=false;continue;}
                    DistV+=StepCm*.01;
                }
                const double Edge=FMath::Clamp(std::abs(H.steer)*1.15+H.brake*1.25,0.,1.);
                const double HalfW=RacingMode::SourceOnly()?
                    (4.3+2.*Edge)*(1.-double(Back)/MaxBack):10.5+9.5*Edge;
                const FVector Right=FVector(-std::sin(H.yaw),std::cos(H.yaw),0.).GetSafeNormal();
                const FVector PL=Pos-Right*HalfW;
                const FVector PR=Pos+Right*HalfW;
                const FVector N(
                    alpin::height(Foot.x-.2,Foot.y)-alpin::height(Foot.x+.2,Foot.y),
                    alpin::height(Foot.x,Foot.y-.2)-alpin::height(Foot.x,Foot.y+.2),.4);
                const FVector SN=N.GetSafeNormal();
                const float AgeT=float(Back)/float(MaxBack);
                const float FadeIn=FMath::Clamp(float(Back)/3.f,0.45f,1.f);
                const float FadeOut=FMath::Pow(1.f-AgeT,1.25f);
                const float Alpha=FadeIn*FadeOut*(0.56f+0.38f*float(Edge));
                // Deepen icy-blue sheared snow trench contrast slightly so tracks read crisply on bright sunlit snow
                const FLinearColor Col(0.84f,0.90f,0.98f,Alpha);

                const int32 CurL=Verts.Num();
                Verts.Add(PL);Verts.Add(PR);
                Norms.Add(SN);Norms.Add(SN);
                UVs.Emplace(0.f,float(DistV*.45));
                UVs.Emplace(1.f,float(DistV*.45));
                Colors.Add(Col);Colors.Add(Col);

                if(PrevValid){
                    // Cur is BEHIND Prev (walking backwards in time), so Cur -> Prev is +Forward:
                    // Match Mountain.cpp line 201 upward-facing (+Z) winding: (CurL, CurR, PrevL), (CurR, PrevR, PrevL)
                    Tris.Append({CurL,CurL+1,PrevIdxL,CurL+1,PrevIdxR,PrevIdxL});
                }
                PrevIdxL=CurL;PrevIdxR=CurL+1;
                PrevPos=Pos;PrevValid=true;
            }
        }
        if(Tris.Num()>0){
            SkiTracksMesh->CreateMeshSection_LinearColor(0,Verts,Tris,Norms,UVs,Colors,Tangs,false);
            SkiTracksMesh->SetVisibility(true);
        }else{
            SkiTracksMesh->ClearAllMeshSections();
            SkiTracksMesh->SetVisibility(false);
        }
    }

    // 3. Physics-Driven Volumetric Carving Snow Spray, Ice Flecks & Jump Landing Burst
    if(SnowSprayMesh && Camera){
        TArray<FVector> Verts,Norms;
        TArray<int32> Tris;
        TArray<FVector2D> UVs;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangs;
        Verts.Reserve(1400);Norms.Reserve(1400);Tris.Reserve(2100);UVs.Reserve(1400);Colors.Reserve(1400);

        const FVector CamLoc=Camera->GetComponentLocation();
        const FQuat CamQ=Camera->GetComponentQuat();
        const FVector CamFwd=CamQ.GetForwardVector();
        const FVector CamRight=CamQ.GetRightVector();
        const FVector CamUp=CamQ.GetUpVector();
        const FVector PuffNorm=(FVector(0.,0.,.55)-CamFwd*.84).GetSafeNormal();

        auto Hash01=[](uint32 Seed)->double {
            Seed^=Seed>>16;Seed*=0x7feb352du;Seed^=Seed>>15;Seed*=0x846ca68bu;Seed^=Seed>>16;
            return double(Seed&0xFFFFu)/65535.;
        };
        auto AddPuff=[&](const FVector& CenterCm,double RadiusCm,double SpinRad,const FLinearColor& TopTint,const FLinearColor& BotTint){
            if(FVector::DistSquared(CenterCm,CamLoc)<135.*135.)return; // Keep camera lens unobstructed
            const double C=std::cos(SpinRad),Sn=std::sin(SpinRad);
            const FVector R=(CamRight*C+CamUp*Sn)*RadiusCm;
            const FVector U=(-CamRight*Sn+CamUp*C)*RadiusCm;
            const int32 Base=Verts.Num();
            Verts.Add(CenterCm-R-U); // bottom-left
            Verts.Add(CenterCm+R-U); // bottom-right
            Verts.Add(CenterCm+R+U); // top-right
            Verts.Add(CenterCm-R+U); // top-left
            for(int32 K=0;K<4;++K)Norms.Add(PuffNorm);
            // Volumetric sunlit crest + cool glacier-shadow underside so spray pops dramatically over bright snow!
            Colors.Add(BotTint);Colors.Add(BotTint);Colors.Add(TopTint);Colors.Add(TopTint);
            UVs.Emplace(0.f,1.f);UVs.Emplace(1.f,1.f);UVs.Emplace(1.f,0.f);UVs.Emplace(0.f,0.f);
            Tris.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
        };

        // Dense high-speed plume window: at 130-145 km/h (36-40 m/s), 0..24 ticks covers the entire visible 9m zone behind the skis!
        constexpr int32 SprayWindow=28;
        for(int32 Back=0;Back<=SprayWindow;++Back){
            alpin::State H;
            if(!GetSample(Back,H) || !H.grounded)continue;
            const double Speed=H.measuredSpeed();
            const double SpeedFac=alpin::clamp((Speed-4.5)/16.,0.,1.);
            const double Carve=std::abs(H.steer)*1.35+H.brake*1.65;
            const double EdgeLoad=alpin::clamp(Carve*SpeedFac,0.,1.45);
            const double GlideMist=SpeedFac*.22;
            const double Intensity=FMath::Max(EdgeLoad,GlideMist);
            if(Intensity<0.06)continue;

            const double Age=double(Back)/double(alpin::Hz);
            const double MaxLife=double(SprayWindow)/double(alpin::Hz);
            const double LifeFrac=Age/MaxLife;
            if(LifeFrac>=1.0)continue;
            const double TDrag=Age/(1.+1.8*Age);

            const auto HP=alpin::pose(H);
            const FVector Fwd(std::cos(H.yaw),std::sin(H.yaw),0.);
            const FVector Right(-std::sin(H.yaw),std::cos(H.yaw),0.);
            const double OutSign=H.steer>=0.?-1.:1.; // Spray erupts outward opposite the turn center

            const int32 PlumeLayers=(EdgeLoad>0.22 && Back<=18)?2:1;
            for(int32 Side=0;Side<2;++Side){
                for(int32 L=0;L<PlumeLayers;++L){
                    const uint32 Seed=uint32(H.tick*193+Side*977+L*491+17);
                    const double R1=Hash01(Seed),R2=Hash01(Seed+1),R3=Hash01(Seed+2),R4=Hash01(Seed+3);
                    const double ThrowDir=(H.brake>.18 && std::abs(H.steer)<.18)?(Side?1.:-1.):OutSign;
                    const V FootV=HP.feet[Side];
                    const V TailV=HP.tails[Side];
                    const double AlongT=0.15+0.80*R1;
                    const V EmitV={
                        FMath::Lerp(FootV.x,TailV.x,AlongT),
                        FMath::Lerp(FootV.y,TailV.y,AlongT),
                        alpin::height(FootV.x,FootV.y)+0.05
                    };
                    const FVector Origin=Cm(EmitV)+Right*(ThrowDir*(5.+12.*R2));
                    const double LayerSpread=L==0?1.0:1.45;
                    const double LatSpd=(210.+680.*EdgeLoad)*(0.68+0.64*R2)*LayerSpread;
                    const double UpSpd=(130.+410.*EdgeLoad)*(0.65+0.68*R3)*LayerSpread;
                    const double BackSpd=(45.+7.*Speed)*(0.6+0.6*R1);
                    const FVector Vel=Right*(ThrowDir*LatSpd)+FVector(0.,0.,UpSpd)-Fwd*BackSpd;

                    FVector Pos=Origin+Vel*TDrag-FVector(0.,0.,310.*Age*Age);
                    const double RadCm=(16.+64.*std::pow(LifeFrac,0.68))*(0.55+0.78*Intensity)*(0.78+0.46*R4)*(L==0?1.0:0.78);
                    const double MinZ=100.*alpin::height(Pos.X*.01,Pos.Y*.01)+RadCm*0.30;
                    if(Pos.Z<MinZ)Pos.Z=MinZ;

                    const float FadeIn=FMath::Clamp(float(Age/0.020),0.38f,1.f);
                    const float FadeOut=FMath::Pow(1.f-float(LifeFrac),1.25f);
                    const float Alpha=FadeIn*FadeOut*FMath::Clamp(0.26f+0.62f*float(Intensity),0.f,0.88f)*(L==0?1.f:0.72f);
                    const FLinearColor TopCol(0.98f,1.0f,1.0f,Alpha);
                    const FLinearColor BotCol(0.62f,0.75f,0.90f,Alpha*0.95f);
                    AddPuff(Pos,RadCm,R4*6.28318+Age*2.2*(Side?1.:-1.),TopCol,BotCol);
                }

                // Crisp high-arcing ice-crystal spray flecks off the carved outside edge
                if(EdgeLoad>0.25 && (Back%2==0)){
                    const uint32 ISeed=uint32(H.tick*313+Side*541+99);
                    const double I1=Hash01(ISeed),I2=Hash01(ISeed+1),I3=Hash01(ISeed+2);
                    const V FootV=HP.feet[Side];
                    const FVector Origin=Cm({FootV.x,FootV.y,alpin::height(FootV.x,FootV.y)+0.06});
                    const double ThrowDir=(H.brake>.18 && std::abs(H.steer)<.18)?(Side?1.:-1.):OutSign;
                    const FVector IceVel=Right*(ThrowDir*(420.+820.*EdgeLoad)*(0.7+0.6*I1))
                        +FVector(0.,0.,(260.+520.*EdgeLoad)*(0.7+0.6*I2))-Fwd*(40.+5.*Speed);
                    FVector IcePos=Origin+IceVel*TDrag-FVector(0.,0.,540.*Age*Age);
                    const double IceRad=(6.+12.*I3)*(0.7+0.5*EdgeLoad);
                    if(IcePos.Z>100.*alpin::height(IcePos.X*.01,IcePos.Y*.01)+5.){
                        const float IAlpha=FMath::Pow(1.f-float(LifeFrac),1.1f)*0.78f;
                        AddPuff(IcePos,IceRad,I1*6.28318,FLinearColor(1.f,1.f,1.f,IAlpha),FLinearColor(0.72f,0.84f,0.96f,IAlpha));
                    }
                }
            }

            // Touchdown landing powder burst on ground-impact transitions
            alpin::State HPrev;
            if(GetSample(Back+1,HPrev) && !HPrev.grounded){
                const double BurstLife=Age/MaxLife;
                if(BurstLife<1.0){
                    const double ImpactAmp=alpin::clamp(H.impact*1.8+0.55,0.55,1.4);
                    const FVector LandOrigin=Cm({H.x,H.y,alpin::height(H.x,H.y)+0.08});
                    for(int32 B=0;B<16;++B){
                        const double Ang=B*(2.*alpin::Pi/16.)+Hash01(uint32(H.tick+B*37))*0.35;
                        const double Spd=(240.+340.*Hash01(uint32(H.tick+B*73)))*ImpactAmp;
                        const double UpB=(110.+190.*Hash01(uint32(H.tick+B*113)))*ImpactAmp;
                        const double TB=Age/(1.+1.8*Age);
                        FVector BP=LandOrigin+FVector(std::cos(Ang)*Spd*TB,std::sin(Ang)*Spd*TB,UpB*TB-280.*Age*Age);
                        const double BRad=(24.+74.*std::pow(BurstLife,0.65))*ImpactAmp;
                        const double BMinZ=100.*alpin::height(BP.X*.01,BP.Y*.01)+BRad*0.32;
                        if(BP.Z<BMinZ)BP.Z=BMinZ;
                        const float BAlpha=FMath::Pow(1.f-float(BurstLife),1.2f)*0.78f;
                        AddPuff(BP,BRad,Ang,FLinearColor(0.99f,1.0f,1.0f,BAlpha),FLinearColor(0.64f,0.77f,0.91f,BAlpha));
                    }
                }
            }
        }

        // Phase 4 Peripheral High-Speed Wind & Snow-Crystal Streaks (> 95 km/h, outer frame only!)
        static const bool MacroSkiCam=FParse::Param(FCommandLine::Get(),TEXT("AlpinSkiCam"));
        const double CurKmh=S.measuredSpeed()*3.6;
        if(!MacroSkiCam && CurKmh>95.){
            const double WindStr=alpin::clamp((CurKmh-95.)/50.,0.,1.);
            const FVector TravelDir(std::cos(S.yaw),std::sin(S.yaw),-.22);
            const FVector StreakAxis=TravelDir.GetSafeNormal();
            constexpr int32 NumStreaks=22;
            for(int32 W=0;W<NumStreaks;++W){
                const double Phase=std::fmod(S.x*0.17+W*0.373,1.0);
                const double DepthCm=260.+Phase*920.;
                const double Ang=W*(2.*alpin::Pi/NumStreaks)+Hash01(uint32(W*97+13))*0.28;
                // Keep inner 65% of screen completely clean around the athlete!
                const double RingR=215.+210.*Hash01(uint32(W*211+5));
                const FVector Center=CamLoc+CamFwd*DepthCm+CamRight*(std::cos(Ang)*RingR*1.45)+CamUp*(std::sin(Ang)*RingR*0.78);
                if(Center.Z<100.*alpin::height(Center.X*.01,Center.Y*.01)+35.)continue;
                const double HalfLen=(26.+44.*WindStr)*(0.75+0.5*Hash01(uint32(W*59+3)));
                const double HalfThick=1.35+0.8*WindStr;
                const FVector SideVec=FVector::CrossProduct(StreakAxis,CamFwd).GetSafeNormal();
                if(SideVec.IsNearlyZero())continue;
                const float SAlpha=float(WindStr*(0.14+0.16*std::sin(Phase*alpin::Pi)));
                const FLinearColor SCol(0.92f,0.97f,1.0f,SAlpha);
                const int32 Base=Verts.Num();
                Verts.Add(Center-StreakAxis*HalfLen-SideVec*HalfThick);
                Verts.Add(Center-StreakAxis*HalfLen+SideVec*HalfThick);
                Verts.Add(Center+StreakAxis*HalfLen+SideVec*HalfThick);
                Verts.Add(Center+StreakAxis*HalfLen-SideVec*HalfThick);
                for(int32 K=0;K<4;++K){Norms.Add(PuffNorm);Colors.Add(SCol);}
                UVs.Emplace(0.f,0.5f);UVs.Emplace(1.f,0.5f);UVs.Emplace(1.f,0.5f);UVs.Emplace(0.f,0.5f);
                Tris.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
            }
        }

        if(Tris.Num()>0){
            SnowSprayMesh->CreateMeshSection_LinearColor(0,Verts,Tris,Norms,UVs,Colors,Tangs,false);
            SnowSprayMesh->SetVisibility(true);
        }else{
            SnowSprayMesh->ClearAllMeshSections();
            SnowSprayMesh->SetVisibility(false);
        }
    }
}
