#include "AlpineRegion.h"
#include "AlpineForest.h"
#include "Core/RaceSim.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace {
double Fade(double A,double B,double V){
    const double T=FMath::Clamp((V-A)/(B-A),0.,1.);
    return T*T*(3.-2.*T);
}
double Axis(double V,double Limit){
    if(V< -400.)return (V+8400.)/40.;
    if(V<=Limit)return 200.+(V+400.)/10.;
    return 200.+(Limit+400.)/10.+(V-Limit)/40.;
}
struct FScenery {
    TArray<FVector> P,N;
    TArray<int32> I;
    TArray<FLinearColor> C;
    TArray<FVector2D> UV;
    void Send(AActor* Owner,UMaterialInterface* Material,bool Shadows,bool Far=false){
        if(!I.Num()||!Material)return;
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
        Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(Shadows);
        if(Far)Mesh->SetCastFarShadow(true);
        Mesh->RegisterComponent();
        Mesh->CreateMeshSection_LinearColor(0,P,I,N,UV,C,TArray<FProcMeshTangent>(),false,false);
        Mesh->SetMaterial(0,Material);
    }
    // A single strip spans 16.8 km. Give shadow culling tight bounds across
    // the valley too. Copy shared edge samples exactly, including their normals.
    void SendTerrain(AActor* Owner,UMaterialInterface* Material,const TArray<double>& Columns) const {
        const int32 Stride=Columns.Num();
        constexpr int32 TileWidth=64;
        TArray<FScenery> Tiles;
        Tiles.SetNum(FMath::DivideAndRoundUp(Stride-1,TileWidth));
        const int32 Rows=P.Num()/Stride;
        for(int32 T=0;T<Tiles.Num();++T){
            auto& Tile=Tiles[T];
            const int32 Start=T*TileWidth,Width=FMath::Min(TileWidth+1,Stride-Start);
            Tile.P.Reserve(Rows*Width);Tile.N.Reserve(Rows*Width);
            Tile.C.Reserve(Rows*Width);Tile.UV.Reserve(Rows*Width);
            Tile.I.Reserve((Rows-1)*(Width-1)*6);
            for(int32 R=0;R<Rows;++R){
                const int32 K=R*Stride+Start;
                Tile.P.Append(P.GetData()+K,Width);Tile.N.Append(N.GetData()+K,Width);
                Tile.C.Append(C.GetData()+K,Width);Tile.UV.Append(UV.GetData()+K,Width);
            }
        }
        // Extend the receiving-only finish apron past the ±70 m seam. The
        // coarse peripheral triangles otherwise cast a staircase on the
        // shallow runout. Preserve every vertex, normal and external shadow.
        TArray<TArray<int32>> Apron;
        Apron.SetNum(Tiles.Num());
        // Land.I contains only complete quads, with a hole for the racing mesh.
        for(int32 Q=0;Q<I.Num();Q+=6){
            const int32 Row=I[Q]/Stride,Col=I[Q]%Stride,T=Col/TileWidth;
            const int32 Width=FMath::Min(TileWidth+1,Stride-T*TileWidth);
            const int32 K=Row*Width+Col%TileWidth;
            const double X=P[I[Q]].X*.01;
            const bool Flat=X>=alpin::Finish-290.&&X<alpin::Finish+120.&&
                FMath::Abs(Columns[Col]+Columns[Col+1])<2.*145.;
            auto& Indices=Flat?Apron[T]:Tiles[T].I;
            Indices.Append({K,K+1,K+Width,K+1,K+Width+1,K+Width});
        }
        for(int32 T=0;T<Tiles.Num();++T){
            auto& Tile=Tiles[T];
            Tile.Send(Owner,Material,true,true);
            if(!Apron[T].IsEmpty()){
                Tile.I=MoveTemp(Apron[T]);
                Tile.Send(Owner,Material,false);
            }
        }
    }
    void Face(FVector A,FVector B,FVector D,FVector E,FColor Color){
        const int32 K=P.Num();
        const FVector Normal=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
        for(auto V:{A,B,D,E}){
            P.Add(100.*V);N.Add(Normal);C.Add(FLinearColor::FromSRGBColor(Color));
        }
        I.Append({K,K+2,K+1});
        if(D!=E)I.Append({K,K+3,K+2});
    }
    // Local dimensions in metres. All walls extend into the foundation on sloping lots.
    void Block(FVector Center,FVector Size,FColor Color,FRotator Rot=FRotator::ZeroRotator){
        const FQuat Q=Rot.Quaternion();
        const FVector X=Q.GetForwardVector()*(Size.X*.5),Y=Q.GetRightVector()*(Size.Y*.5),Z=Q.GetUpVector()*(Size.Z*.5);
        for(double S:{-1.,1.}){
            const auto U=X*S,V=Y,W=Z*S;
            Face(Center+W-U-V,Center+W+U-V,Center+W+U+V,Center+W-U+V,Color);
            Face(Center+U-V-W,Center+U+V-W,Center+U+V+W,Center+U-V+W,Color);
            Face(Center+V*S-X*S-Z,Center+V*S-X*S+Z,Center+V*S+X*S+Z,Center+V*S+X*S-Z,Color);
        }
    }
};
#include "FinishDistrict.inl"
}

bool FAlpineRegion::Load(const FString& Key,double Runout){
    Course=Key; End=Runout;
    DetailEnabled=false; DetailSeed=0;
    const FString Section=FString(TEXT("AlpinScenery."))+Key;
    if(!GConfig||!GConfig->GetFloat(*Section,TEXT("SunElevation"),SunElevation,GGameIni)||
       !GConfig->GetFloat(*Section,TEXT("SunRayYaw"),SunRayYaw,GGameIni)||
       !FMath::IsFinite(SunRayYaw)||!(SunElevation>0.f&&SunElevation<=90.f))SunElevation=0.f;
    DetailEnabled=GConfig&&GConfig->GetInt(*Section,TEXT("DetailSeed"),DetailSeed,GGameIni);
    auto Fraction=[&](const TCHAR* Name){
        float Value=0.f;
        if(!DetailEnabled||!GConfig->GetFloat(*Section,Name,Value,GGameIni)||!FMath::IsFinite(Value))return 0.f;
        return FMath::Clamp(Value,0.f,1.f);
    };
    Infill=Fraction(TEXT("ForestInfill"));
    Polish=Fraction(TEXT("IcePolish"));
    HasLodge=DetailEnabled&&GConfig->GetFloat(*Section,TEXT("LodgeStation"),LodgeStation,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("LodgeOffset"),LodgeOffset,GGameIni);
    TArray<uint8> Bytes;
    static_assert(sizeof(FCell)==4);
    if(!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Alpine/Data")/(Key+TEXT(".alp"))))
        ||Bytes.Num()!=12+NX*NY*4||FMemory::Memcmp(Bytes.GetData(),"ALP1",4)!=0)return false;
    float Length; FMemory::Memcpy(&Length,Bytes.GetData()+8,4);
    if(!FMath::IsFinite(Length)||std::abs(Length-(alpin::Practice?alpin::Practice->xmax:alpin::Finish))>.01)return false;
    RasterLength=Length;
    Range=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_Range.M_Range"),nullptr,LOAD_NoWarn);
    if(DetailEnabled){
        if(auto* Relief=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_AlpineRelief.M_AlpineRelief"),nullptr,LOAD_NoWarn)){
            Range=Relief;
            UE_LOG(LogTemp,Display,TEXT("ALPINE_RELIEF material=AlpineRelief"));
        }
    }
    Timber=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_Lodge.M_Lodge"),nullptr,LOAD_NoWarn);
    if(!Range||!Timber)return false;
    FMemory::Memcpy(&Altitude,Bytes.GetData()+4,4);
    if(Altitude<=0||Altitude>5000)return false;
    Grid.SetNumUninitialized(NX*NY);
    FMemory::Memcpy(Grid.GetData(),Bytes.GetData()+12,NX*NY*4);
    return true;
}

FAlpineRegion::FSample FAlpineRegion::Sample(double X,double Y) const {
    if(DetailEnabled){
        // The source raster already follows the mapped run at Y=0. Remove
        // the plan-view offset before sampling to avoid applying bends twice.
        const double Station=FMath::Clamp(X,0.,alpin::Finish);
        const double Offset=alpin::center(Station);
        Y-=Offset*(1.-Fade(180.,1250.,std::abs(Y-Offset)));
        X+=Station*(RasterLength/alpin::Finish-1.);
    }
    const double A=FMath::Clamp(Axis(X,4800.),0.,NX-1.), B=FMath::Clamp(Axis(Y,400.),0.,NY-1.);
    const int32 U=FMath::Min(int32(A),NX-2),V=FMath::Min(int32(B),NY-2);
    const FCell* Cell=Grid.GetData()+U*NY+V;
    auto Get=[&](auto Field){
        auto Row=[&](int32 K){return FMath::Lerp(double(Cell[K].*Field),double(Cell[K+1].*Field),B-V);};
        return FMath::Lerp(Row(0),Row(NY),A-U);
    };
    return {Get(&FCell::Z)*.1,Get(&FCell::Woods)/255.,Get(&FCell::Town)/255.};
}

double FAlpineRegion::Height(double X,double Y) const {
    const double Station=FMath::Clamp(X,-120.,End);
    const double Center=alpin::center(Station),D=std::abs(Y-Center);
    const double Beyond=std::abs(Station-X);
    if(D<=19.&&Beyond==0.)return alpin::height(X,Y);
    const double Distance=FMath::Max(D-19.,Beyond);
    const double Z=Sample(X,Y).Z;
    if(Distance>=170.)return Z;
    const double Shoulder=alpin::height(Station,Center+(Y<Center?-19.:19.));
    const double Ref=alpin::height(Station,Center);
    const double Edge=D<19.?alpin::height(Station,Y):Shoulder;
    const double Lateral=FMath::Clamp(Z-Sample(Station,Center).Z,-Distance*.68,Distance*.68);
    double Swell=1.35*FMath::PerlinNoise2D(FVector2D(X*.043,Y*.057))+
        2.45*FMath::PerlinNoise2D(FVector2D(X*.017,Y*.018));
    if(DetailEnabled){
        const double Broad=FMath::PerlinNoise2D(FVector2D(X*.008,Y*.009));
        const double RidgeNoise=1.-std::abs(FMath::PerlinNoise2D(FVector2D(X*.021+Broad*.17,Y*.024-Broad*.13)));
        const double Facet=FMath::PerlinNoise2D(FVector2D(X*.064+Y*.018,Y*.073-X*.011));
        Swell=(2.1*FMath::PerlinNoise2D(FVector2D(X*.043,Y*.057))+
            3.8*FMath::PerlinNoise2D(FVector2D(X*.017,Y*.018))+
            5.2*FMath::Square(RidgeNoise)-2.4+1.15*Facet)*(1.-.94*Fade(alpin::Finish-220.,alpin::Finish-70.,X));
        // The 10 m valley grid cannot represent the short features beside
        // the nets. Band-limit the relief before their silhouettes break up
        // into individual triangular shadows in grazing sunlight.
        if(HasWinterSun())Swell=FMath::Lerp(Swell,3.8*Broad,Fade(36.,78.,D));
    }
    return FMath::Lerp(Edge,Ref+Lateral+Swell,Fade(0.,32.,Distance))*(1.-Fade(60.,170.,Distance))
        +Z*Fade(60.,170.,Distance);
}

double FAlpineRegion::Density(double X,double Y) const {
    const double D=Y-alpin::center(X);
    if(HasLodge&&std::abs(X-alpin::Finish-LodgeStation)<13.&&std::abs(D-LodgeOffset)<17.)return 0.;
    if(std::abs(D-37.5)<8.||std::abs(D)<21.||X>alpin::Finish-30.)return 0.;
    const auto Land=Sample(X,Y);
    const double Gap=FMath::PerlinNoise2D(FVector2D(X*.023,Y*.029));
    return FMath::Clamp(1.38*Land.Woods+.36*Gap-.08,0.,1.)*(1.-Land.Town);
}

// Fill gaps between the trackside trees and the mapped forest. The extra
// layer has its own stream so it never moves gates, saplings or existing trees.
void FAlpineRegion::FillForest(TArray<FTransform>& Instances) const {
    if(!Detailed()||Infill<=0.f)return;
    constexpr double Radius=3.6;
    auto Cell=[](const FVector2D& P){
        return FIntPoint(FMath::FloorToInt(P.X/Radius),FMath::FloorToInt(P.Y/Radius));
    };
    TMultiMap<FIntPoint,FVector2D> Roots;
    for(const FTransform& Tree:Instances){
        const FVector2D P=FVector2D(Tree.GetLocation())*.01;
        Roots.Add(Cell(P),P);
    }
    auto IsFree=[&](const FVector2D& P){
        const FIntPoint C=Cell(P);
        for(int I=-1;I<=1;++I)for(int J=-1;J<=1;++J)
            for(auto It=Roots.CreateConstKeyIterator(C+FIntPoint(I,J));It;++It)
                if((It.Value()-P).SizeSquared()<Radius*Radius)return false;
        return true;
    };
    const int32 Before=Instances.Num();
    FRandomStream Stream(DetailSeed^0x2a31b);
    for(int Side:{-1,1})for(double Row=12.;Row<alpin::Finish-85.;Row+=6.8){
        for(double Col=25.;Col<126.;Col+=7.3){
            const double X=Row+Stream.FRandRange(-2.8f,2.8f);
            const double D=Side*(Col+Stream.FRandRange(-2.7f,2.7f));
            const double Y=alpin::center(X)+D;
            // Keep the lift cut, finishing stadium and cultivated ground open.
            if(std::abs(D-37.5)<9.||X>alpin::Finish-90.)continue;
            const auto Ground=Sample(X,Y);
            if(Ground.Town>.14||Ground.Woods<.045)continue;
            const double Clump=FMath::PerlinNoise2D(FVector2D(X*.027,Y*.036));
            const double Probability=Infill*Fade(.04,.64,Ground.Woods+.24*Clump);
            const FVector2D P(X,Y);
            if(Stream.FRand()>=Probability||!IsFree(P))continue;
            const double Z=Height(X,Y);
            const double Rise=Height(X,Y+2.)-Height(X,Y-2.);
            if(std::abs(Rise)>3.6)continue;
            Roots.Add(Cell(P),P);
            const double Size=Stream.FRandRange(.68f,1.18f);
            Instances.Emplace(FRotator(0.,Stream.FRandRange(0.f,360.f),0.),
                FVector(X,Y,Z-.52)*100.,FVector(Size));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_INFILL added=%d total=%d"),Instances.Num()-Before,Instances.Num());
}

FVector FAlpineRegion::Seam(double X,int Side) const {
    // The outermost half-metre strip must coincide with the ten-metre triangles.
    const double A=10.*std::floor(X*.1);
    auto Point=[&](double T){
        const double Y=alpin::center(T)+Side*70.;
        return FVector(T,Y,Height(T,Y));
    };
    return FMath::Lerp(Point(A),Point(A+10.),(X-A)*.1);
}

void FAlpineRegion::Build(AActor* Owner,const TArray<double>& Offsets) const {
    const FVector ToSun=HasWinterSun()?-SunDirection().Vector():FVector(-.669,.743,.7);
    const FVector HorizonDir=ToSun.GetSafeNormal2D();
    const double SunSlope=ToSun.Z/FMath::Max(.001,ToSun.Size2D());
    // Match the exact outline of the racing mesh. Decimate only away from the corridor.
    TArray<double> Columns;
    for(int D=-8400;D< -400;D+=40)Columns.Add(D);
    for(int D=-400;D< -70;D+=10)Columns.Add(D);
    const int32 First=Columns.Num();
    Columns.Append(Offsets);
    const int32 Last=Columns.Num()-1;
    for(int D=80;D<400;D+=10)Columns.Add(D);
    for(int D=400;D<=8400;D+=40)Columns.Add(D);
    const int32 Stride=Columns.Num();
    FScenery Land,Canopy;
    FRandomStream Stand(643833);
    if(DetailEnabled)Stand.Initialize(DetailSeed);
    TArray<FTransform> WinterTrees;
    const bool WinterForest=DetailEnabled&&LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Alpine/Winter/SM_spruce0/SM_spruce0/StaticMeshes/SM_spruce0.SM_spruce0"),nullptr,LOAD_NoWarn);
    int32 Crowns=0;
    int32 Faces=0;
    for(int X=-8400;X<13200;){
        const int Next=X+(X< -400||X>=4800?40:10);
        if(Land.P.IsEmpty())Land.P.Reserve(65*Stride);
        for(int Row=Land.P.IsEmpty()?0:1;Row<=1;++Row){
            const double T=Row==0?X:Next;
            const double Station=FMath::Clamp(T,-120.,End);
            const double Center=alpin::center(Station);
            for(double D:Columns){
                const double Y=D+Center*(1.-Fade(70.,DetailEnabled?950.:350.,std::abs(D)));
                const double Z=Height(T,Y);
                const auto Data=Sample(T,Y);
                const double Step=FMath::Abs(D)<350.&&T>=-400.&&T<4800.?4.:15.;
                const FVector N=FVector(Height(T-Step,Y)-Height(T+Step,Y),Height(T,Y-Step)-Height(T,Y+Step),2.*Step).GetSafeNormal();
                const double Scatter=FMath::PerlinNoise2D(DetailEnabled?
                    FVector2D(T*.0029+Y*.0011,Y*.0026-T*.0013):FVector2D(T*.012,Y*.014));
                const double Border=Fade(70.,210.,FMath::Max(std::abs(D),std::abs(T-Station)));
                FLinearColor Tint;
                if(DetailEnabled){
                    // Coherent faces and gullies at the DEM scale. Do not sample
                    // metre-scale vegetation noise on a 40 m distant grid.
                    const double Level=Z+Altitude;
                    const double Slope=1.-N.Z;
                    const double Ridged=1.-std::abs(FMath::PerlinNoise2D(FVector2D(
                        T*.0018+Y*.0012+Scatter*.21,Y*.0072-T*.0021-Scatter*.13)));
                    const double Geology=.5+.5*FMath::PerlinNoise2D(FVector2D(
                        T*.00115-Y*.00072,Y*.0017+T*.00043));
                    const double SnowNoise=FMath::PerlinNoise2D(FVector2D(
                        T*.0047+Y*.0013,Y*.0041-T*.0018));
                    const double Snowline=Fade(1160.,2260.,Level+245.*SnowNoise-105.*N.Y);
                    const double Bare=Fade(.035,.205,Slope+.073*(Ridged-.5)+.035*Scatter);
                    const double Exposure=FMath::Clamp(.21+.48*Bare+.30*(1.-Snowline)+.12*(Geology-.5),0.,1.);
                    const double RockPatch=Border*FMath::Clamp(Exposure*(.66+.34*Ridged),0.,1.);
                    const double Wood=Border*Fade(.035,.70-.19*Infill,Data.Woods)*(.96+.04*Scatter);
                    const FLinearColor DarkRock(.033f,.038f,.041f),LightRock(.105f,.089f,.072f);
                    const FLinearColor Stone=FMath::Lerp(DarkRock,LightRock,float(Geology));
                    const FLinearColor Snow(.735f,.79f,.855f),Forest(.010f,.018f,.016f);
                    Tint=FMath::Lerp(Snow,Stone,float(RockPatch));
                    Tint=FMath::Lerp(Tint,Forest,float(Wood));
                    Tint=FMath::Lerp(Tint,FLinearColor(.125f,.105f,.082f),float(Data.Town*Border*.78));
                    // Keep the horizon approximation beyond the dynamic cascades.
                    // Inside them the actual relief already occludes direct light.
                    const double HorizonWeight=HasWinterSun()?Fade(3000.,3900.,FMath::Max(
                        std::abs(D),std::abs(T-Station))):Border;
                    if(HorizonWeight>0.){
                        double Horizon=-1.;
                        for(double R:{100.,270.,610.,1280.,2640.}){
                            const double H=Sample(T+HorizonDir.X*R,Y+HorizonDir.Y*R).Z;
                            Horizon=FMath::Max(Horizon,(H-Z)/R);
                        }
                        const float Occlusion=float(HorizonWeight*(HasWinterSun()?
                            Fade(SunSlope-.075,SunSlope+.075,Horizon):Fade(.34,.76,Horizon)));
                        Tint*=FLinearColor(1.f-.57f*Occlusion,1.f-.53f*Occlusion,1.f-.46f*Occlusion);
                    }
                    Tint.A=float(FMath::Clamp((.14+.84*FMath::Max(RockPatch,Wood))*(1.-.55*Wood),0.,1.));
                }else{
                    const double Trees=Border*FMath::Clamp(Data.Woods*1.15+.18*Scatter,0.,1.);
                    Tint=FMath::Lerp(FLinearColor(.78f,.84f,.90f),FLinearColor(.155f,.148f,.145f),float(Fade(.83,.57,N.Z+Scatter*.19)));
                    Tint=FMath::Lerp(Tint,FLinearColor(.035f,.058f,.057f),float(Trees));
                    Tint=FMath::Lerp(Tint,FLinearColor(.29f,.26f,.245f),float(Data.Town*Border*.72));
                }
                Land.P.Emplace(100.*T,100.*Y,100.*Z);
                Land.N.Add(N);Land.C.Add(Tint);
                if(DetailEnabled)Land.UV.Emplace((T+.33*Y+.71*Z)/184.,(Y-.29*T-.52*Z)/137.);
                else Land.UV.Emplace((T+.31*Z)/123.,(Y-.68*Z)/123.);
            }
        }
        const int32 RowStart=Land.P.Num()-2*Stride;
        for(int J=0;J<Stride-1;++J){
            if(X>=-120&&X<End&&J>=First&&J<Last)continue;
            const int32 K=RowStart+J;
            Land.I.Append({K,K+1,K+Stride,K+1,K+Stride+1,K+Stride});
            // Place the simplified crowns on the rendered triangles, including coarse cells.
            const double D=std::abs(Columns[J]);
            if(D<134.||D>1500.||X< -400||X>End+1550.)continue;
            const FVector& P=Land.P[K];
            const double Cover=Sample(P.X*.01,P.Y*.01).Woods;
            if(Cover<.29||Land.N[K].Z<.64)continue;
            // Keep the opposite slopes forested after the high-detail spruces cull.
            const bool DetailedStand=WinterForest&&D<360.&&X<End+360.;
            const double Area=(Next-X)*(Columns[J+1]-Columns[J]);
            const double Expected=Area/(DetailedStand?110.:170.);
            const int32 Attempts=FMath::FloorToInt(Expected);
            const int32 TreeAttempts=WinterForest?Attempts+(Stand.FRand()<Expected-Attempts?1:0):
                FMath::Max(1,int32(Area/125.));
            for(int32 Tree=0;Tree<TreeAttempts;++Tree){
                if(Stand.FRand()>Cover*.94)continue;
                const double U=Stand.FRand(),V=Stand.FRand();
                const FVector Base=U+V<=1.?P+(Land.P[K+1]-P)*U+(Land.P[K+Stride]-P)*V:
                    Land.P[K+Stride+1]*(U+V-1.)+Land.P[K+1]*(1.-V)+Land.P[K+Stride]*(1.-U);
                const double Size=Stand.FRandRange(.62f,1.3f);
                // Layer irregular, snow-tipped whorls close to the route. Use fewer
                // rings across the valley, retaining the silhouette at racing speed.
                const float Light=Stand.FRandRange(.60f,1.3f);
                const double Distance=FMath::Max(D,FMath::Max(0.,X-End));
                const int32 Tiers=WinterForest?2:(Distance<480.?4:Distance<850.?2:1);
                const int32 Sides=Tiers==4?6:4;
                const double Turn=Stand.FRandRange(0.f,6.28f);
                if(DetailedStand){
                    const float TreeScale=float(Size*Stand.FRandRange(.82f,1.16f));
                    WinterTrees.Emplace(FRotator(0,Stand.FRandRange(0.f,360.f),0),Base,FVector(TreeScale));
                    ++Crowns;
                    continue;
                }
                for(int Tier=0;Tier<Tiers;++Tier){
                    const double F=double(Tier)/Tiers;
                    const double R=Size*(325.-205.*F)*(1.+.23*Infill);
                    const int32 B=Canopy.P.Num();
                    const double Z=(Tier==0?-210.:F*1270.)*Size;
                    const double Peak=(F+(1.-F)*.46+.54/Tiers)*1390.*Size;
                    for(int J2=0;J2<Sides;++J2){
                        const double Angle=Turn+Tier*.69+J2*2.*alpin::Pi/Sides;
                        const FVector Dir(std::cos(Angle),std::sin(Angle),0.);
                        Canopy.P.Add(Base+Dir*(R*Stand.FRandRange(.82f,1.19f))+FVector(0,0,Z+Stand.FRandRange(-60.f,60.f)));
                        Canopy.N.Add((Dir+FVector(0,0,.29)).GetSafeNormal());
                        if(DetailEnabled)Canopy.C.Emplace(.012f*Light,.019f*Light,.016f*Light);
                        else Canopy.C.Emplace(.017f*Light,.046f*Light,.041f*Light);
                    }
                    Canopy.P.Add(Base+FVector(0,0,Peak));
                    Canopy.N.Add(FVector::UpVector);
                    const float Frost=DetailEnabled?.021f:(Tiers>1?.37f:.14f);
                    if(DetailEnabled)Canopy.C.Emplace(Frost*Light,(Frost+.008f)*Light,(Frost+.005f)*Light);
                    else Canopy.C.Emplace(Frost*Light,(Frost+.066f)*Light,(Frost+.07f)*Light);
                    for(int J2=0;J2<Sides;++J2)Canopy.I.Append({B+J2,B+Sides,B+(J2+1)%Sides});
                }
                ++Crowns;
            }
        }
        X=Next;
        if(Land.P.Num()>=65*Stride||X==13200){
            Faces+=Land.I.Num()/3;
            if(HasWinterSun())Land.SendTerrain(Owner,Range,Columns);
            else Land.Send(Owner,Range,false);
            Land=FScenery();
            Canopy.Send(Owner,Timber,false);
            Canopy=FScenery();
        }
    }

    if(WinterForest&&WinterTrees.Num())AlpineForest::Plant(Owner,WinterTrees,DetailSeed,true,Infill);

    if(DetailEnabled&&Course==TEXT("Stelvio")){
        auto MakeCliffGroup=[&](const TCHAR* Path,int32 CullStart,int32 CullEnd)->UHierarchicalInstancedStaticMeshComponent*{
            auto* Mesh=LoadObject<UStaticMesh>(nullptr,Path,nullptr,LOAD_NoWarn);
            if(!Mesh)return nullptr;
            auto* Group=NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner);
            Group->SetStaticMesh(Mesh);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetCanEverAffectNavigation(false);
            Group->SetCastShadow(false);
            Group->SetCullDistances(CullStart,CullEnd);
            Group->SetupAttachment(Owner->GetRootComponent());
            Group->RegisterComponent();
            return Group;
        };
        auto* CliffA=MakeCliffGroup(TEXT("/Game/Alpine/Cliffs/RockFace01/Mesh/rock_face_01_2k/StaticMeshes/rock_face_01_2k.rock_face_01_2k"),95000,135000);
        auto* CliffB=MakeCliffGroup(TEXT("/Game/Alpine/Cliffs/RockFace02/Mesh/rock_face_02_2k/StaticMeshes/rock_face_02_2k.rock_face_02_2k"),95000,135000);
        if(CliffA||CliffB){
            FRandomStream Outcrop(DetailSeed^0x5137A2);
            int32 Placed=0;
            for(int Side:{-1,1}){
                double X=Outcrop.FRandRange(90.f,160.f);
                while(X<alpin::Finish-140.){
                    const double D=Side*Outcrop.FRandRange(108.f,174.f),Y=alpin::center(X)+D;
                    const double Rise=Side*(Height(X,Y+6.)-Height(X,Y-6.))/12.;
                    const double Along=(Height(X+5.,Y)-Height(X-5.,Y))*.1;
                    const auto Ground=Sample(X,Y);
                    if(Rise>.23&&Ground.Woods<.88&&X>130.){
                        const FVector YAxis=FVector(0.,-Side,0.);
                        const FVector ZAxis=FVector(-Along,-Side*Rise,1.).GetSafeNormal();
                        const FQuat Rotation=FRotationMatrix::MakeFromYZ(YAxis,ZAxis).ToQuat();
                        const bool UseA=!CliffB|| (CliffA&&Outcrop.FRand()<.68f);
                        auto* Mesh=UseA?CliffA:CliffB;
                        UStaticMesh* Source=Mesh->GetStaticMesh();
                        const double Scale=Outcrop.FRandRange(2.15f,3.35f);
                        const FBoxSphereBounds Bounds=Source->GetBounds();
                        const FVector Ext=Bounds.BoxExtent*Scale,Center=Bounds.Origin*Scale;
                        const double RadiusZ=FMath::Abs(Rotation.GetAxisX().Z)*Ext.X+
                            FMath::Abs(Rotation.GetAxisY().Z)*Ext.Y+FMath::Abs(Rotation.GetAxisZ().Z)*Ext.Z;
                        const FVector Floor(100.*X,100.*Y,100.*Height(X,Y)-48.);
                        const FVector Location=Floor+FVector(0.,0.,RadiusZ)-Rotation.RotateVector(Center);
                        Mesh->AddInstance(FTransform(Rotation,Location,FVector(Scale)),true);
                        ++Placed;
                    }
                    X+=Outcrop.FRandRange(54.f,118.f);
                }
            }
            UE_LOG(LogTemp,Display,TEXT("ALPINE_STELVIO_ROCKFACES instances=%d face01=%d face02=%d"),
                Placed,CliffA?CliffA->GetInstanceCount():0,CliffB?CliffB->GetInstanceCount():0);
        }
    }

    FScenery Village;
    FBox2D District(ForceInit);
    if(DetailEnabled){
        const FString MapPath=FPaths::ProjectContentDir()/TEXT("Alpine/Data")/(Course+TEXT(".town"));
        District=BuildDistrict(Owner,Timber,MapPath,*this);
    }
    FRandomStream Lots(238017),Style(79231);
    int32 Count=0;
    const bool Town=Course.StartsWith(TEXT("Stelvio"));
    const bool Chalet=Course.StartsWith(TEXT("Lauberhorn"))||Course.StartsWith(TEXT("Streif"));
    for(double X=-60.;X<alpin::Finish+1750.;X+=DetailEnabled?Lots.FRandRange(24.f,48.f):30.)
    for(double Y=-1300.;Y<=1300.;Y+=DetailEnabled?Lots.FRandRange(22.f,44.f):29.){
        const double A=X+Lots.FRandRange(DetailEnabled?-12.f:-6.f,DetailEnabled?12.f:6.f);
        const double B=Y+Lots.FRandRange(DetailEnabled?-13.f:-5.f,DetailEnabled?13.f:5.f);
        if(DetailEnabled&&FMath::PerlinNoise2D(FVector2D(A*.0026,B*.0022))<-.08)continue;
        if(District.bIsValid&&District.IsInside(FVector2D(A,B)))continue;
        const auto Lot=Sample(A,B);
        const double D=std::abs(B-alpin::center(FMath::Clamp(A,-120.,End)));
        if((A<End&&D<78.)||Lot.Town<.115||Lot.Woods>.46||Lots.FRand()>Lot.Town*1.65)continue;
        const double Z=Height(A,B);
        const double Grade=std::hypot(Height(A-7,B)-Height(A+7,B),Height(A,B-7)-Height(A,B+7))/14.;
        if(Grade>.48)continue;
        const bool Barn=!Town&&Style.FRand()<.22;
        const double W=Lots.FRandRange(7.5,12.5),L=Lots.FRandRange(8.,14.);
        const double Aspect=FMath::RadiansToDegrees(std::atan2(Height(A,B-7)-Height(A,B+7),Height(A-7,B)-Height(A+7,B)));
        const double Yaw=Aspect+Style.FRandRange(DetailEnabled?-34.f:-17.f,DetailEnabled?34.f:17.f)+
            (Style.FRand()<(DetailEnabled?.52f:.45f)?90.:0.);
        const FRotator Heading(0,Yaw,0);
        const int32 Floors=Barn?1:Lots.RandRange(2,Town?5:3);
        const double H=Floors*2.85,Pitch=(Chalet?.52:.39)+Style.FRandRange(-.08f,.12f);
        const FVector Origin(A,B,Z);
        const FColor Wood=Lots.FRand()>.48?FColor(105,71,51):FColor(78,57,47);
        const FColor Facades[]={FColor(222,207,181),FColor(193,177,153),FColor(168,133,98),FColor(222,216,207),FColor(163,116,95)};
        const FColor Wall=Barn?Wood:Facades[Style.RandRange(0,4)];
        const FColor Snow(231,239,243),Glass(48,66,79);
        auto Box=[&](double U,double V,double Level,double DX,double DY,double DZ,FColor Color){
            Village.Block(Origin+Heading.RotateVector(FVector(U,V,Level)),FVector(DX,DY,DZ),Color,Heading);
        };
        Box(0,0,(H-5.)*.5,W,L,H+5.,Wall);
        if(!Town&&!Barn){
            const double Band=Style.FRand()>.5?2.85:1.04;
            Box(0,0,H-Band*.5,W+.22,L+.22,Band,Wood);
        }
        if(D<500.&&A<End+700.)Box(.15*W,-L*.5-.16,.93,1.35,.2,2.62,Wood);
        for(double S:{-1.,1.}){
            const double Half=W*.5+.9;
            const FRotator Rotation(-S*FMath::RadiansToDegrees(std::atan(Pitch)),Yaw,0.);
            const FVector Eave=Origin+Heading.RotateVector(FVector(S*Half*.5,0,H+Pitch*(W*.5-Half*.5)));
            const FVector Size(Half*std::sqrt(1.+Pitch*Pitch)+.06,L+1.9,.34);
            Village.Block(Eave,Size,Wood,Rotation);
            Village.Block(Eave+FVector(0,0,.33),Size,Snow,Rotation);
            const auto Gable=[&](double XLocal,double DH){
                return Origin+Heading.RotateVector(FVector(XLocal,S*L*.5,H+DH));
            };
            Village.Face(Gable(S*W*.5,0),Gable(-S*W*.5,0),Gable(0,Pitch*W*.5),Gable(0,Pitch*W*.5),Wood);
            if(D<500.&&A<End+700.){
                for(int Floor=0;Floor<Floors;++Floor){
                    const double F=Floor*2.85+1.52;
                    for(int J=-1;J<=1;++J){
                        Box(J*W*.3,S*(L*.5+.115),F,1.42,.14,1.4,Glass);
                        Box(S*(W*.5+.115),J*L*.3,F,.14,1.38,1.35,Glass);
                    }
                    if(Floor>0&&!Town){
                        Box(0,S*(L*.5+.55),F-1.3,W*.86,1.16,.25,Wood);
                        Box(0,S*(L*.5+1.08),F-.79,W*.86,.16,.79,Wood);
                    }
                }
            }
        }
        if(!Barn)Box(.26*W,-.22*L,H+1.5,.9,.95,3.8,FColor(125,110,99));
        ++Count;
        if(Count%50==0){Village.Send(Owner,Timber,true);Village=FScenery();}
    }
    Village.Send(Owner,Timber,true);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_LAND course=%s triangles=%d houses=%d crowns=%d mixed=%d"),*Course,Faces,Count,Crowns,WinterTrees.Num());
}

void FAlpineRegion::Cabins(AActor* Owner,const TArray<FTransform>& Supports) const {
    FScenery Lift;
    int Count=0;
    const FColor Dark(39,46,54),Glass(45,76,93),Roof(194,204,213);
    const FColor Skirt=Course.StartsWith(TEXT("Saslong"))?FColor(180,41,31):FColor(39,86,127);
    for(int K=1;K<Supports.Num();++K)for(double Side:{-322.,322.}){
        const FVector A=Supports[K-1].TransformPosition(FVector(0.,Side,1410.))*.01;
        const FVector B=Supports[K].TransformPosition(FVector(0.,Side,1410.))*.01;
        const double T=Side>0?.333333333333:.666666666667;
        const FVector Top=FMath::Lerp(A,B,T)-FVector(0,0,8.4*T*(1.-T));
        if(Top.Z-Height(Top.X,Top.Y)<6.5)continue;
        const FRotator Rot(0,(B-A).Rotation().Yaw,0);
        auto Part=[&](double X,double Y,double Z,double W,double L,double H,FColor C){
            Lift.Block(Top+Rot.RotateVector(FVector(X,Y,-Z)),FVector(W,L,H),C,Rot);
        };
        Part(0,0,.08,.75,.22,.21,Dark);
        Part(0,0,.87,.13,.14,1.68,Dark);
        Part(0,0,1.71,2.37,1.94,.18,Roof);
        Part(0,0,2.40,2.25,1.85,1.25,Glass);
        Part(0,0,3.26,2.33,1.92,.59,Skirt);
        Part(0,0,3.61,2.12,1.71,.15,Dark);
        for(double S:{-1.,1.})for(double X:{-1.09,0.,1.09})Part(X,S*.93,2.39,.085,.08,1.23,Dark);
        ++Count;
    }
    Lift.Send(Owner,Timber,true);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_CABINS count=%d"),Count);
}
