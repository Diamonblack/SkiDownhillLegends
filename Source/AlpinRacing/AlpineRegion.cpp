#include "AlpineRegion.h"
#include "AlpineForest.h"
#include "Core/RaceSim.h"
#include "Core/StelvioLifts.h"
#include "Core/StelvioVenue.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/TextRenderComponent.h"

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
            const bool Flat=X>=alpin::Finish-355.&&X<alpin::Finish+120.&&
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
#include "RaceFixtures.inl"
#include "StelvioFixtures.inl"
}

bool FAlpineRegion::Load(const FString& Key,double Runout){
    Course=Key; End=Runout;
    MassifHeights.Reset();MassifWeights.Reset();MassifNX=MassifNY=0;MassifStep=0.f;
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
    WallRise=0.f;
    if(DetailEnabled&&GConfig->GetFloat(*Section,TEXT("WallX"),WallX,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("WallY"),WallY,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("WallRun"),WallRun,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("WallSkew"),WallSkew,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("WallRise"),WallRise,GGameIni)
        &&FMath::IsFinite(WallX)&&FMath::IsFinite(WallY)&&FMath::IsFinite(WallSkew)
        &&WallRun>0.f&&WallRun<=8000.f&&WallRise>0.f&&WallRise<=350.f){
        UE_LOG(LogTemp,Display,TEXT("ALPINE_WALL centre=%.0f,%.0f rise=%.0f"),WallX,WallY,WallRise);
    }else WallRise=0.f;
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
    // Optional venue-specific georeferenced winter cover. No network access
    // during the race. Keep the existing relief material for unbuilt venues.
    if(DetailEnabled&&WallRise>0.f){
        const FString Map=FString::Printf(TEXT("/Game/Alpine/Backdrop/M_%s.M_%s"),*Key,*Key);
        if(auto* Cover=LoadObject<UMaterialInterface>(nullptr,*Map,nullptr,LOAD_NoWarn)){
            Range=Cover;
            UE_LOG(LogTemp,Display,TEXT("ALPINE_BACKDROP material=%s"),*Map);
        }
    }
    Timber=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_Lodge.M_Lodge"),nullptr,LOAD_NoWarn);
    if(!Range||!Timber)return false;
    FMemory::Memcpy(&Altitude,Bytes.GetData()+4,4);
    if(Altitude<=0||Altitude>5000)return false;
    Grid.SetNumUninitialized(NX*NY);
    FMemory::Memcpy(Grid.GetData(),Bytes.GetData()+12,NX*NY*4);
    if(DetailEnabled&&WallRise>0.f){
        TArray<uint8> ReliefBytes;
        const FString ReliefPath=FPaths::ProjectContentDir()/TEXT("Alpine/Data")/(Key+TEXT("Massif.dtm"));
        constexpr int32 HeaderBytes=28,ReliefCells=2048*2048;
        if(FFileHelper::LoadFileToArray(ReliefBytes,*ReliefPath)&&ReliefBytes.Num()==HeaderBytes+ReliefCells*8&&
           FMemory::Memcmp(ReliefBytes.GetData(),"SMD1",4)==0){
            int32 W=0,H=0;FMemory::Memcpy(&W,ReliefBytes.GetData()+4,4);FMemory::Memcpy(&H,ReliefBytes.GetData()+8,4);
            FMemory::Memcpy(&MassifX0,ReliefBytes.GetData()+12,4);FMemory::Memcpy(&MassifY0,ReliefBytes.GetData()+16,4);
            FMemory::Memcpy(&MassifStep,ReliefBytes.GetData()+20,4);FMemory::Memcpy(&MassifMean,ReliefBytes.GetData()+24,4);
            if(W==2048&&H==2048&&MassifStep==5.f&&FMath::IsFinite(MassifMean)){
                MassifNX=W;MassifNY=H;MassifHeights.SetNumUninitialized(ReliefCells);MassifWeights.SetNumUninitialized(ReliefCells);
                FMemory::Memcpy(MassifHeights.GetData(),ReliefBytes.GetData()+HeaderBytes,ReliefCells*4);
                FMemory::Memcpy(MassifWeights.GetData(),ReliefBytes.GetData()+HeaderBytes+ReliefCells*4,ReliefCells*4);
                // Emphasise measured spurs and channels at the visible mesh scale.
                // Work in raster coordinates before projection and interpolation.
                // The input grid, the race corridor and the town remain untouched.
                const TArray<float> Raw=MassifHeights;
                constexpr int32 Radius=12; // 60 metres on the 5 m grid.
                int32 Detailed=0;
                for(int32 J=Radius;J<H-Radius;++J){
                    const double Y=MassifY0+(J+.5)*MassifStep;
                    for(int32 I=Radius;I<W-Radius;++I){
                        const int32 K=J*W+I;
                        if(!(Raw[K]>1430.f)||MassifWeights[K]<.02f)continue;
                        const double X=MassifX0+(I+.5)*MassifStep;
                        const double Beyond=FMath::Max(-X,X-RasterLength);
                        const double Far=Fade(1150.,1750.,FMath::Max(Beyond,std::abs(Y)));
                        if(Far<=0.)continue;
                        auto Curve=[&](int32 R){
                            const double Average=.25*(Raw[K-R]+Raw[K+R]+Raw[K-R*W]+Raw[K+R*W]);
                            return FMath::IsFinite(Average)?Raw[K]-Average:0.;
                        };
                        const double DX=Raw[K+4]-Raw[K-4],DY=Raw[K+4*W]-Raw[K-4*W];
                        const double Grade=std::hypot(DX,DY)/40.;
                        if(!FMath::IsFinite(Grade)||Grade<.22)continue;
                        const double Blend=Far*Fade(1430.,1630.,Raw[K])*Fade(.22,.62,Grade);
                        const double Change=FMath::Clamp(.80*Curve(Radius)+1.15*Curve(5),-12.,10.);
                        MassifHeights[K]+=float(Blend*Change);
                        ++Detailed;
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("STELVIO_DTM ridge_samples=%d"),Detailed);
                UE_LOG(LogTemp,Display,TEXT("STELVIO_DTM loaded=%dx%d step=%.1fm mean=%.1fm"),W,H,MassifStep,MassifMean);
            }
        }
    }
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

bool FAlpineRegion::MassifSample(double X,double Y,double& Z,double& Weight) const {
    if(MassifNX<=1||MassifNY<=1)return false;
    const double LocalX=X,LocalY=Y;
    const double Station=FMath::Clamp(X,0.,alpin::Finish);
    const double Offset=alpin::center(Station);
    Y-=Offset*(1.-Fade(180.,1250.,std::abs(Y-Offset)));
    X+=Station*(RasterLength/alpin::Finish-1.);
    const double A=(X-MassifX0)/MassifStep-.5,B=(Y-MassifY0)/MassifStep-.5;
    if(A<0.||B<0.||A>=MassifNX-1||B>=MassifNY-1)return false;
    const int32 U=FMath::FloorToInt(A),V=FMath::FloorToInt(B),K=V*MassifNX+U;
    auto LerpCell=[&](const TArray<float>& Values){
        const double U0=FMath::Lerp(double(Values[K]),double(Values[K+1]),A-U);
        const double U1=FMath::Lerp(double(Values[K+MassifNX]),double(Values[K+MassifNX+1]),A-U);
        return FMath::Lerp(U0,U1,B-V);
    };
    const double Absolute=LerpCell(MassifHeights);
    const double Center=alpin::center(FMath::Clamp(LocalX,-120.,End));
    const double Distance=FMath::Max(FMath::Abs(LocalY-Center)-19.,FMath::Abs(FMath::Clamp(LocalX,-120.,End)-LocalX));
    Weight=FMath::Clamp(LerpCell(MassifWeights),0.,1.)*Fade(170.,450.,Distance);
    if(!FMath::IsFinite(Absolute)||!FMath::IsFinite(Weight)||Weight<=0.)return false;
    Z=Absolute-Altitude;
    return true;
}

// Sculpt a continuous rock step into the DEM. Ribs run down the fall line,
// with a broken rim, ravines and a long blend onto the original upper slope.
double FAlpineRegion::WallHeight(double X,double Y) const {
    const double Along=Y-WallY;
    if(WallRise<=0.f||std::abs(Along)>=WallRun)return 0.;
    const double Across=X-WallX-WallSkew*Along;
    if(Across< -600.||Across>1650.)return 0.;
    // Break the old broad, noise-softened step into long alpine buttresses.
    // Distort the fall-line coordinate at two scales so channels converge
    // naturally instead of reading as parallel stripes across the backdrop.
    const double Macro=FMath::PerlinNoise2D(FVector2D(Along*.00125,Across*.00032+4.27));
    const double Bend=Macro+.31*FMath::PerlinNoise2D(FVector2D(Along*.0031,Across*.0008+8.1));
    const double U=Along+.22*Across+175.*Bend;
    const double Channel=FMath::PerlinNoise2D(FVector2D(U*.00265,Across*.00082+2.35));
    const double Rib=FMath::PerlinNoise2D(FVector2D(U*.0078+Channel*.94,Across*.0019+6.32));
    const double Fine=FMath::PerlinNoise2D(FVector2D(U*.018+Rib*.24,Across*.0042+1.6));
    // Narrower incisions cut through distinct ribs instead of rounding into
    // broad hummocks. Fine noise only breaks the crest and ravine edges.
    const double Ravine=FMath::Abs(Channel+.27*Rib+.10*Fine);
    const double Incision=FMath::Square(FMath::Max(0.,1.-Ravine/.185));
    const double RibFace=FMath::Max(0.,1.-FMath::Abs(Channel+.22*Rib-.12)/.34);
    const double Face=Across+374.*Bend+176.*Channel+78.*Rib;
    // Two rock bands separated by a sloping ledge. Vary the ledge height
    // along the face and taper both bands together at the valley margins.
    const double Shelf=FMath::Clamp(.33+.19*Macro+.11*Rib,.16,.56);
    const double Foot=Fade(-186.,-106.,Face+38.*Rib);
    const double Head=Fade(-59.,10.,Face+29.*Fine);
    const double Rim=FMath::Lerp(Head,Foot,Shelf)*(1.-Fade(72.,925.,Face));
    const double Bench=Fade(-.30,.48,Macro+.28*Channel);
    const double Buttress=(.57+.51*Bench+.18*Rib+.08*Fine)*(1.-.88*Incision);
    const double RockRibs=1.+.39*RibFace+.12*Fine;
    const double Ends=Fade(-600.,-440.,Across)*(1.-Fade(1450.,1650.,Across));
    return WallRise*Rim*Buttress*RockRibs*Ends*(1.-Fade(.72,1.,std::abs(Along)/WallRun));
}

double FAlpineRegion::Height(double X,double Y) const {
    const double Station=FMath::Clamp(X,-120.,End);
    const double Center=alpin::center(Station),D=std::abs(Y-Center);
    const double Beyond=std::abs(Station-X);
    if(D<=19.&&Beyond==0.)return alpin::height(X,Y);
    const double Distance=FMath::Max(D-19.,Beyond);
    const double Z=Sample(X,Y).Z;
    auto ApplyMassif=[&](double Base){
        double DtmZ=0.,Weight=0.;
        if(!MassifSample(X,Y,DtmZ,Weight))return Base;
        return FMath::Lerp(Base,DtmZ,Weight);
    };
    if(Distance>=170.){
        if(WallRise<=0.f||Distance<=450.)return ApplyMassif(Z);
        // The narrow escarpment is art directed in venue coordinates. Apply
        // it to the blended surface, tapering out above the inhabited floor.
        const double Ground=ApplyMassif(Z);
        const double Mask=Fade(950.,1480.,Distance)*Fade(1360.,1510.,Ground+Altitude);
        return Ground+(Mask>0.?Mask*WallHeight(X,Y):0.);
    }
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
    return ApplyMassif(FMath::Lerp(Edge,Ref+Lateral+Swell,Fade(0.,32.,Distance))*(1.-Fade(60.,170.,Distance))
        +Z*Fade(60.,170.,Distance));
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
    const bool StelvioForest=Course==TEXT("Stelvio")&&Detailed()&&WallRise>0.f;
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
    const double RowStep=StelvioForest?5.2:6.8,ColStep=StelvioForest?5.9:7.3;
    for(int Side:{-1,1})for(double Row=12.;Row<alpin::Finish-85.;Row+=RowStep){
        for(double Col=StelvioForest?22.:25.;Col<(StelvioForest?158.:126.);Col+=ColStep){
            const double RowJitter=StelvioForest?2.55:2.8,ColJitter=StelvioForest?2.9:2.7;
            const double X=Row+Stream.FRandRange(float(-RowJitter),float(RowJitter));
            const double D=Side*(Col+Stream.FRandRange(float(-ColJitter),float(ColJitter)));
            const double Y=alpin::center(X)+D;
            // Keep the lift cut, finishing stadium and cultivated ground open.
            if((StelvioForest?(std::abs(D)<26.||std::abs(std::abs(D)-37.5)<9.):std::abs(D-37.5)<9.)
                ||X>alpin::Finish-90.)continue;
            const auto Ground=Sample(X,Y);
            if(Ground.Town>.14||Ground.Woods<.045)continue;
            const double Clump=FMath::PerlinNoise2D(FVector2D(X*.031,Y*.038));
            const double Macro=StelvioForest?
                FMath::PerlinNoise2D(FVector2D(X*.0091+Y*.0027,Y*.0104-X*.0031)):0.;
            // Follow mapped forest edges and form irregular stands with gaps.
            // The higher-frequency term varies individual roots inside each stand.
            const double Probability=StelvioForest?
                Infill*Fade(.08,.70,Ground.Woods+.39*Macro+.19*Clump)*
                    FMath::Clamp(.80+.43*Macro+.23*Clump,.18,1.34):
                Infill*Fade(.04,.64,Ground.Woods+.24*Clump);
            const FVector2D P(X,Y);
            if(Stream.FRand()>=Probability||!IsFree(P)||(StelvioForest&&alpin::stelvio::liftCorridor(X,Y)))continue;
            const double Z=Height(X,Y);
            const double Rise=Height(X,Y+2.)-Height(X,Y-2.);
            if(std::abs(Rise)>3.6)continue;
            Roots.Add(Cell(P),P);
            const double Size=StelvioForest?Stream.FRandRange(.62f,1.24f)*(1.+.13*Macro):
                Stream.FRandRange(.68f,1.18f);
            Instances.Emplace(FRotator(0.,Stream.FRandRange(0.f,360.f),0.),
                FVector(X,Y,Z-.52)*100.,FVector(Size));
        }
    }
    if(StelvioForest){
        // Append the darker stands last to preserve existing planting and species.
        FRandomStream Margin(DetailSeed^0x5468ab);
        for(const auto& Stand:alpin::stelvio::ForestShoulder){
            for(int32 I=0;I<112;++I){
                const double X=Stand.x+Margin.FRandRange(-13.f,13.f);
                const double D=Stand.y+Margin.FRandRange(-10.f,10.f);
                const double Y=alpin::center(X)+D;
                const FVector2D P(X,Y);
                if(std::abs(D)<27.||!IsFree(P)||alpin::stelvio::liftCorridor(X,Y))continue;
                if(std::abs(Height(X,Y-2.)-Height(X,Y+2.))>3.6)continue;
                Roots.Add(Cell(P),P);
                const float Size=Margin.FRandRange(1.02f,1.48f);
                Instances.Emplace(FRotator(0.,Margin.FRandRange(0.f,360.f),0.),
                    FVector(X,Y,Height(X,Y)-.52)*100.,FVector(Size));
            }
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
    const bool StelvioForest=Course==TEXT("Stelvio")&&Detailed()&&WallRise>0.f;
    const FVector ToSun=HasWinterSun()?-SunDirection().Vector():FVector(-.669,.743,.7);
    const FVector HorizonDir=ToSun.GetSafeNormal2D();
    const double SunSlope=ToSun.Z/FMath::Max(.001,ToSun.Size2D());
    // Match the exact outline of the racing mesh. Decimate only away from the corridor.
    TArray<double> Columns;
    if(MassifNX>0){
        for(int D=-8400;D< -5120;D+=40)Columns.Add(D);
        for(int D=-5140;D< -400;D+=20)Columns.Add(D);
    }else for(int D=-8400;D< -400;D+=40)Columns.Add(D);
    for(int D=-400;D< -70;D+=10)Columns.Add(D);
    const int32 First=Columns.Num();
    Columns.Append(Offsets);
    const int32 Last=Columns.Num()-1;
    for(int D=80;D<400;D+=10)Columns.Add(D);
    if(MassifNX>0){
        for(int D=400;D<=5140;D+=20)Columns.Add(D);
        for(int D=5160;D<=8400;D+=40)Columns.Add(D);
    }else for(int D=400;D<=8400;D+=40)Columns.Add(D);
    const int32 Stride=Columns.Num();
    FScenery Land;
    // Keep crown triangles in narrow strips so a distant hillside can be
    // culled independently of the visible side of the valley.
    const bool SplitCrowns=StelvioForest&&!FParse::Param(FCommandLine::Get(),TEXT("StelvioForestBaseline"));
    TArray<FScenery> CrownBands;
    constexpr int32 BandCount=4;
    constexpr double BandWidth=3000./BandCount;
    const int32 ChunksPerBatch=SplitCrowns?3:1;
    int32 LandscapeChunks=0;
    CrownBands.SetNum(SplitCrowns?BandCount:1);
    if(StelvioForest)UE_LOG(LogTemp,Display,TEXT("ALPINE_CROWN_BANDS count=%d chunks=%d"),CrownBands.Num(),ChunksPerBatch);
    FRandomStream Stand(643833);
    if(DetailEnabled)Stand.Initialize(DetailSeed);
    auto FarForestCover=[this](double X,double Y){
        // Warp the coarse land-cover edge with a low-frequency field so
        // clearing margins form broad, connected coves instead of grid lines.
        const double A=FMath::PerlinNoise2D(FVector2D(X*.0019+Y*.00055,Y*.0023-X*.00042));
        const double B=FMath::PerlinNoise2D(FVector2D(X*.00135-Y*.00048,Y*.0017+X*.00031));
        const double QueryX=X+68.*A+24.*B;
        const double QueryY=Y+61.*B-19.*A;
        const double Broad=FMath::PerlinNoise2D(FVector2D(X*.00115+Y*.00028,Y*.00102-X*.00024));
        const double Fine=FMath::PerlinNoise2D(FVector2D(X*.0036-Y*.00071,Y*.00315+X*.00052));
        const double Island=Fade(-.38,.25,.72*Broad+.28*Fine);
        return FMath::Clamp(Sample(QueryX,QueryY).Woods*(.12+.88*Island),0.,1.);
    };
    TArray<FTransform> WinterTrees;
    // Keep the distant tree line independent of trackside species, their
    // random stream and the culling distance of the close spruce meshes.
    FRandomStream Distant(DetailSeed^0x73561);
    FScenery Canopy;
    int32 RidgeTrees=0,MeadowTrees=0;
    auto PlantDistant=[&](const FVector& Base,bool Meadow){
        const double Scale=Distant.FRandRange(.59f,1.28f);
        const double H=Scale*(Meadow?1350.:1430.);
        const double W=H*Distant.FRandRange(.177f,.294f);
        const double Spin=Distant.FRandRange(0.f,6.28f);
        const float Tone=Distant.FRandRange(.58f,1.55f);
        const float Larch=Distant.FRand()<.22f?1.f:0.f;
        const FLinearColor Leaf((.012f+.016f*Larch)*Tone,(.023f+.003f*Larch)*Tone,.019f*Tone);
        // Split the silhouettes of tall specimens visible through the lift
        // corridor. Keep short background crowns at five triangles each.
        const bool Layered=Meadow||(Scale>1.02&&Larch==0.f);
        for(int32 Tier=0;Tier<(Layered?2:1);++Tier){
            const int32 FirstPoint=Canopy.P.Num();
            for(int32 S=0;S<5;++S){
                const double A=Spin+Tier*.69+S*2.*alpin::Pi/5.;
                const FVector Dir(std::cos(A),std::sin(A),0.);
                Canopy.P.Add(Base+Dir*(W*(Tier?.64:1.)*Distant.FRandRange(.78f,1.16f))+
                    FVector(0.,0.,(Tier?.32*H:-185.)+Distant.FRandRange(-50.f,50.f)));
                Canopy.N.Add((Dir+FVector(0,0,.32)).GetSafeNormal());
                Canopy.C.Add(Leaf);
            }
            Canopy.P.Add(Base+FVector(.12*W*std::cos(Spin),.12*W*std::sin(Spin),H*(Layered&&!Tier?.69:1.)));
            Canopy.N.Add(FVector::UpVector);
            Canopy.C.Add(Leaf*1.52f);
            for(int32 S=0;S<5;++S)Canopy.I.Append({FirstPoint+S,FirstPoint+5,FirstPoint+(S+1)%5});
        }
    };
    const bool WinterForest=DetailEnabled&&LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Alpine/Winter/SM_spruce0/SM_spruce0/StaticMeshes/SM_spruce0.SM_spruce0"),nullptr,LOAD_NoWarn);
    int32 Crowns=0;
    int32 Faces=0;
    for(int X=-8400;X<13200;){
        const bool DtmRows=MassifNX>0&&((X>=-1280&&X< -400)||(X>=4800&&X<8800));
        const int Next=X+(DtmRows?20:(X< -400||X>=4800?40:10));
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
                    const double ForestPatch=StelvioForest?FMath::PerlinNoise2D(FVector2D(
                        T*.0054+Y*.0021+Scatter*.19,Y*.0068-T*.0014)):0.;
                    const double Wood=StelvioForest?
                        Border*Fade(.035,.70-.15*Infill,Data.Woods+.14*ForestPatch)*
                            FMath::Clamp(.80+.27*ForestPatch,.58,1.08):
                        Border*Fade(.035,.70-.19*Infill,Data.Woods)*(.96+.04*Scatter);
                    const FLinearColor DarkRock(.033f,.038f,.041f),LightRock(.105f,.089f,.072f);
                    const FLinearColor Stone=FMath::Lerp(DarkRock,LightRock,float(Geology));
                    const FLinearColor Snow(.735f,.79f,.855f),Forest(.010f,.018f,.016f);
                    Tint=FMath::Lerp(Snow,Stone,float(RockPatch));
                    Tint=FMath::Lerp(Tint,Forest,float(Wood));
                    Tint=FMath::Lerp(Tint,FLinearColor(.125f,.105f,.082f),float(Data.Town*Border*.78));
                    if(WallRise>0.f){
                        // Shaded ravines, sunlit rock ribs and patches of exposed
                        // winter grass below the snowline. Keep the race area intact.
                        const double Far=Fade(500.,1250.,FMath::Max(std::abs(D),std::abs(T-Station)));
                        if(Far>0.){
                            const double Flute=FMath::PerlinNoise2D(FVector2D(
                                (Y+.17*T)*.0107+Scatter*.41,T*.0033+Z*.003));
                            const double Grain=FMath::PerlinNoise2D(FVector2D(
                                T*.013+Y*.006,Y*.014-Z*.008));
                            const double Crag=Fade(.09,.32,Slope+.124*Flute+.083*Grain);
                            const double Basin=1.-Fade(1230.,1680.,Level+210.*SnowNoise+96.*Grain);
                            const double Woods=Fade(.04,.64,Data.Woods+(StelvioForest?.29*Grain+.13*Flute:.26*Grain))*(1.-.87*Crag);
                            const double Drifts=Fade(.30,.70,SnowNoise+.38*Grain-.27*Crag);
                            const FLinearColor Heath(.18f,.128f,.066f);
                            const FLinearColor Cliff=FMath::Lerp(FLinearColor(.012f,.014f,.023f),
                                FLinearColor(.095f,.076f,.063f),float(Fade(-.62,.65,Flute+.41*Grain+.35*N.Y)));
                            FLinearColor Cover=FMath::Lerp(Tint,Heath,float(.91*Basin*(1.-Drifts)));
                            Cover=FMath::Lerp(Cover,Cliff,float(Crag*(1.-.78*Drifts)));
                            Cover=FMath::Lerp(Cover,Forest,float(.96*Woods));
                            Cover*=float(FMath::Clamp(.92+.65*Grain+.43*Flute,.32,1.42));
                            Tint=FMath::Lerp(Tint,Cover,float(Far));
                        }
                    }
                    // Keep the horizon approximation beyond the dynamic cascades.
                    // Inside them the actual relief already occludes direct light.
                    const double HorizonWeight=HasWinterSun()?Fade(3000.,3900.,FMath::Max(
                        std::abs(D),std::abs(T-Station))):Border;
                    if(HorizonWeight>0.){
                        double Horizon=-1.;
                        for(double R:{100.,270.,610.,1280.,2640.}){
                            const double HX=T+HorizonDir.X*R,HY=Y+HorizonDir.Y*R;
                            const double H=WallRise>0.f?Height(HX,HY):Sample(HX,HY).Z;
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
            if(StelvioForest&&MassifNX>0){
                const FVector& Corner=Land.P[K];
                const double WorldY=Corner.Y*.01;
                const double Level=Corner.Z*.01+Altitude;
                const double FaceDistance=std::abs(X-WallX-WallSkew*(WorldY-WallY));
                const double AlongWall=std::abs(WorldY-WallY);
                const bool Ridge=D>1500.&&AlongWall<WallRun+440.&&
                    FaceDistance<1750.&&Level>1300.&&Level<2400.;
                const bool Meadow=WorldY< -200.&&WorldY> -980.&&X>455&&X<1180;
                if((Ridge||Meadow)&&Land.N[K].Z>.59){
                    const auto Cell=Sample(X,WorldY);
                    const double Group=FMath::PerlinNoise2D(FVector2D(X*.010+WorldY*.002,WorldY*.014-X*.003));
                    const double Fringe=FMath::PerlinNoise2D(FVector2D(X*.037,WorldY*.031));
                    // Feather the upper edge in altitude and along both axes.
                    // A fixed last row outlines the terrain tile in telephoto shots.
                    const double Drift=240.*Group+105.*Fringe;
                    const double Edge=Ridge?Fade(1300.,1440.,Level)*(1.-Fade(1930.,2280.,Level-Drift*.55))*
                        Fade(1500.,1730.,D)*Fade(.59,.79,Land.N[K].Z)*
                        (1.-Fade(860.,1550.,FaceDistance+Drift))*(1.-Fade(WallRun-340.,WallRun+310.,AlongWall-Drift)):
                        Fade(455.,560.,X)*(1.-Fade(960.,1180.,X))*Fade(200.,340.,D)*(1.-Fade(790.,980.,D));
                    const double Pattern=Ridge?Fade(.005,.63,Cell.Woods+.33*Group+.125*Fringe+
                        .24*Fade(.69,.88,Land.N[K].Z)):
                        Fade(-.08,.38,Group+.37*Fringe)*(1.-.56*Cell.Woods);
                    const double Area=(Next-X)*(Columns[J+1]-Columns[J]);
                    const double Count=Area*Edge*Pattern*(1.-Fade(.035,.24,Cell.Town))/(Meadow?24.:88.);
                    const int32 Amount=FMath::FloorToInt(Count+Distant.FRand());
                    for(int32 T=0;T<Amount;++T){
                        const double U=Distant.FRand(),V=Distant.FRand();
                        const FVector Base=U+V<=1.?Corner+(Land.P[K+1]-Corner)*U+(Land.P[K+Stride]-Corner)*V:
                            Land.P[K+Stride+1]*(U+V-1.)+Land.P[K+1]*(1.-V)+Land.P[K+Stride]*(1.-U);
                        if(alpin::stelvio::liftCorridor(Base.X*.01,Base.Y*.01))continue;
                        PlantDistant(Base,Meadow);
                        if(Meadow)++MeadowTrees;else ++RidgeTrees;
                    }
                }
            }
            if(D<134.||D>1500.||X< -400||X>End+1550.)continue;
            const FVector& P=Land.P[K];
            // A straight transition between culled meshes and persistent
            // crowns leaves a cut line across the meadow from the start.
            // Switch whole groups together along an irregular forest edge.
            double StandLimit=360.;
            if(StelvioForest&&D>=190.&&D<=460.){
                const double Grove=FMath::PerlinNoise2D(FVector2D(P.X*.000079,P.Y*.000051));
                const double Fold=FMath::PerlinNoise2D(FVector2D(P.X*.000216,P.Y*.000183));
                StandLimit=FMath::Clamp(312.+143.*Grove+55.*Fold,205.,450.);
            }
            const bool FarStand=StelvioForest&&(D>=StandLimit||X>=End+360.);
            const double Cover=FarStand?FarForestCover(P.X*.01,P.Y*.01):Sample(P.X*.01,P.Y*.01).Woods;
            if(Cover<(FarStand?.18:.29)||Land.N[K].Z<.64)continue;
            // Keep the opposite slopes forested after the high-detail spruces cull.
            const bool DetailedStand=WinterForest&&D<StandLimit&&X<End+360.;
            const double Area=(Next-X)*(Columns[J+1]-Columns[J]);
            const double Expected=Area/(StelvioForest?(DetailedStand?98.:145.):(DetailedStand?110.:170.));
            const int32 Attempts=FMath::FloorToInt(Expected);
            const int32 TreeAttempts=WinterForest?Attempts+(Stand.FRand()<Expected-Attempts?1:0):
                FMath::Max(1,int32(Area/125.));
            for(int32 Tree=0;Tree<TreeAttempts;++Tree){
                // Preserve the established random stream exactly for every
                // non-far stand, including candidate acceptance before jitter.
                if(!FarStand&&Stand.FRand()>Cover*.94)continue;
                const double U=Stand.FRand(),V=Stand.FRand();
                const FVector Base=U+V<=1.?P+(Land.P[K+1]-P)*U+(Land.P[K+Stride]-P)*V:
                    Land.P[K+Stride+1]*(U+V-1.)+Land.P[K+1]*(1.-V)+Land.P[K+Stride]*(1.-U);
                if(StelvioForest&&alpin::stelvio::liftCorridor(Base.X*.01,Base.Y*.01))continue;
                const double LocalCover=FarStand?FarForestCover(Base.X*.01,Base.Y*.01):Cover;
                if(FarStand&&Stand.FRand()>LocalCover*.94)continue;
                const double HeightPatch=FarStand?FMath::PerlinNoise2D(FVector2D(
                    Base.X*.000021+Base.Y*.000005,Base.Y*.000024-Base.X*.000004)):0.;
                const double Size=Stand.FRandRange(.62f,1.3f)*(FarStand?FMath::Clamp(1.+.17*HeightPatch,.80,1.20):1.);
                // Layer irregular, snow-tipped whorls close to the route. Use fewer
                // rings across the valley, retaining the silhouette at racing speed.
                const float Light=Stand.FRandRange(.60f,1.3f);
                const double Distance=FMath::Max(D,FMath::Max(0.,X-End));
                const int32 Tiers=StelvioForest?(WinterForest?3:(Distance<480.?4:Distance<850.?2:1)):
                    (WinterForest?2:(Distance<480.?4:Distance<850.?2:1));
                const int32 Sides=StelvioForest?(Tiers>=3?6:5):(Tiers==4?6:4);
                const double Turn=Stand.FRandRange(0.f,6.28f);
                if(DetailedStand){
                    const float TreeScale=float(Size*Stand.FRandRange(.82f,1.16f));
                    WinterTrees.Emplace(FRotator(0,Stand.FRandRange(0.f,360.f),0),Base,FVector(TreeScale));
                    ++Crowns;
                    continue;
                }
                const int32 BandIndex=FMath::Clamp(FMath::FloorToInt((Columns[J]+1500.)/BandWidth),0,CrownBands.Num()-1);
                FScenery& CrownMesh=CrownBands[BandIndex];
                for(int Tier=0;Tier<Tiers;++Tier){
                    const double F=double(Tier)/Tiers;
                    const double R=Size*(325.-205.*F)*(1.+.23*Infill);
                    const int32 B=CrownMesh.P.Num();
                    const double Z=(Tier==0?(StelvioForest?-170.:-210.):F*(StelvioForest?1180.:1270.))*Size;
                    const double Peak=(F+(1.-F)*(StelvioForest?.48:.46)+(StelvioForest?.52:.54)/Tiers)*
                        (StelvioForest?1360.:1390.)*Size;
                    for(int J2=0;J2<Sides;++J2){
                        const double Angle=Turn+Tier*.69+J2*2.*alpin::Pi/Sides;
                        const FVector Dir(std::cos(Angle),std::sin(Angle),0.);
                        CrownMesh.P.Add(Base+Dir*(R*Stand.FRandRange(.82f,1.19f))+FVector(0,0,Z+Stand.FRandRange(-60.f,60.f)));
                        CrownMesh.N.Add((Dir+FVector(0,0,.29)).GetSafeNormal());
                        if(DetailEnabled)CrownMesh.C.Emplace(.012f*Light,.019f*Light,.016f*Light);
                        else CrownMesh.C.Emplace(.017f*Light,.046f*Light,.041f*Light);
                    }
                    CrownMesh.P.Add(Base+FVector(0,0,Peak));
                    CrownMesh.N.Add(FVector::UpVector);
                    const float Frost=DetailEnabled?.021f:(Tiers>1?.37f:.14f);
                    if(DetailEnabled)CrownMesh.C.Emplace(Frost*Light,(Frost+.008f)*Light,(Frost+.005f)*Light);
                    else CrownMesh.C.Emplace(Frost*Light,(Frost+.066f)*Light,(Frost+.07f)*Light);
                    for(int J2=0;J2<Sides;++J2)CrownMesh.I.Append({B+J2,B+Sides,B+(J2+1)%Sides});
                }
                ++Crowns;
            }
        }
        X=Next;
        if(Land.P.Num()>=65*Stride||X==13200){
            const bool FlushCrowns=(++LandscapeChunks%ChunksPerBatch==0)||X==13200;
            Faces+=Land.I.Num()/3;
            if(HasWinterSun())Land.SendTerrain(Owner,Range,Columns);
            else Land.Send(Owner,Range,false);
            Land=FScenery();
            if(FlushCrowns){
                for(FScenery& Band:CrownBands){Band.Send(Owner,Timber,false);Band=FScenery();}
                if(!Canopy.P.IsEmpty()){Canopy.Send(Owner,Timber,false);Canopy=FScenery();}
            }
        }
    }

    if(StelvioForest)UE_LOG(LogTemp,Display,TEXT("STELVIO_GROVES ridge=%d meadow=%d"),RidgeTrees,MeadowTrees);
    if(WinterForest&&StelvioForest){
        // Taper the existing conifer stand into the far edge of the finish village.
        FRandomStream Wedge(DetailSeed^0x73C1A9);
        for(int32 I=0;I<15;++I){
            const double X=alpin::Finish-255.+I*17.;
            const double Y=alpin::center(X)+174.+Wedge.FRandRange(-1.f,1.f)*(16.-I);
            const FVector Base(100.*X,100.*Y,100.*Height(X,Y));
            const float Scale=Wedge.FRandRange(.82f,1.16f);
            WinterTrees.Emplace(FRotator(0,Wedge.FRandRange(0.f,360.f),0.),Base,FVector(Scale));
            ++Crowns;
        }
    }
    if(WinterForest&&WinterTrees.Num())AlpineForest::Plant(Owner,WinterTrees,DetailSeed,true,Infill);
    if(DetailEnabled&&Course==TEXT("Stelvio")){
        BuildStelvioFixtures(Owner,*this,Timber);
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
