#include "AlpinMode.h"
#include "RacingMode.h"
#include "ModernCourse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"

// SCWORLD3 is produced by Tools/ImportSC16World.py. Neither the PMC nor
// its LOD selection participates in the skier vs obstacle calculation.
namespace SCScene {
using alpin::tracks::Reader;
using alpin::sc::Vec;
using PMC = UProceduralMeshComponent;
struct Vertex {
    Vec Position,Normal,Tangent;
    float Sign,U,V,S,T;
    FLinearColor Color;
};
struct Part {
    uint32 Group,Level,Kind,Material[3],Cols,Rows,Variants;
    float PeriodOrCutoff,Radius; // seconds for animated spectators or alpha cutoff for trees
};
struct Environment {
    FLinearColor Ambient,Fog;
    float Start,End,Strength;
};
struct Light {
    Vec Forward;
    FLinearColor Color;
    float Intensity;
    uint32 Shadow,Layers,Cast;
    float Strength;
};
struct Tree {
    Vec Position;
    float Scale,Yaw;
    FLinearColor Color;
};
struct Snow {
    uint32 Count,Seed;
    Vec Offset;
    float Qx,Qy,Qz,Qw;
    Vec Box;
    float Life,Size,Stretch,Length;
    Vec Slow,Fast;
};
static_assert(sizeof(Vertex)==72&&sizeof(Part)==44&&sizeof(Environment)==44);
static_assert(sizeof(Light)==48&&sizeof(Tree)==36&&sizeof(Snow)==88);
FVector Axis(Vec V){return {V.z,V.x,V.y};}
bool Name(Reader& In,FString& Out){
    uint32 Len;
    char Buffer[512]{};
    if(!In.one(Len)||Len>=sizeof(Buffer)||!In.copy(Buffer,Len))return false;
    Out=UTF8_TO_TCHAR(Buffer);
    return Out.Len()==int32(Len);
}
bool ReadGeometry(Reader& In,FProcMeshSection& Section,bool Card=false){
    std::vector<Vertex> Data;
    std::vector<alpin::tracks::Triangle> Tris;
    if(!In.list(Data,1000000)||!In.list(Tris,2000000))return false;
    Section.ProcVertexBuffer.Reserve(int32(Data.size()));
    for(const Vertex& V:Data){
        auto& A=Section.ProcVertexBuffer.AddDefaulted_GetRef();
        A.Position=Axis(V.Position)*100.;
        A.Normal=Axis(V.Normal);
        if(A.Position.ContainsNaN()||A.Normal.ContainsNaN())return false;
        A.Tangent=FProcMeshTangent(Axis(V.Tangent),V.Sign>0);
        A.UV0={V.U,1.-V.V};
        A.UV1=Card?FVector2D(V.S*100.,V.T*100.):FVector2D(V.S,1.-V.T);
        A.UV2=FVector2D(V.Sign,V.Normal.z);
        A.UV3=FVector2D(V.Normal.x,V.Normal.y);
        A.Color=V.Color.ToFColor(false);
        Section.SectionLocalBox+=A.Position;
    }
    if(Card)Section.SectionLocalBox=Section.SectionLocalBox.ExpandBy(6000.);
    Section.ProcIndexBuffer.Reserve(int32(Tris.size()*3));
    for(auto T:Tris){
        if(FMath::Max3(T.a,T.b,T.c)>=Data.size())return false;
        Section.ProcIndexBuffer.Add(T.a);
        Section.ProcIndexBuffer.Add(T.b);
        Section.ProcIndexBuffer.Add(T.c);
    }
    return true;
}
PMC* NewMesh(AActor* Owner,UMaterialInterface* Material,bool Shadows){
    auto* M=NewObject<PMC>(Owner);
    M->SetupAttachment(Owner->GetRootComponent());
    M->SetCanEverAffectNavigation(false);
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetCastShadow(Shadows);
    M->SetMaterial(0,Material);
    return M;
}
// Use the source LOD group IDs from the scene manifest. Section indices
// are not stable when a batched renderer contains several submeshes.
struct Replacements {
    TSet<uint32> Flags,Cats,Guns;
    UInstancedStaticMeshComponent* Groomers=nullptr;
    UInstancedStaticMeshComponent* Cannons=nullptr;
    bool Read(const FString& Path,const FString& Code,uint32 Count){
        FString Json;
        TSharedPtr<FJsonObject> Root;
        if(!FFileHelper::LoadFileToString(Json,*FPaths::ChangeExtension(Path,TEXT("json")))||
           !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root)||!Root.IsValid())return false;
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        FString Course;
        if(!Root->TryGetStringField(TEXT("code"),Course)||Course!=Code||!Root->TryGetArrayField(TEXT("renderers"),Rows))return false;
        for(const auto& Row:*Rows){
            const TArray<TSharedPtr<FJsonValue>>* Fields=nullptr;
            FString Name;
            uint32 Group;
            if(!Row->TryGetArray(Fields)||Fields->Num()!=7||!(*Fields)[1]->TryGetString(Name)||
               !(*Fields)[5]->TryGetNumber(Group)||Group>Count)return false;
            if(!Group)continue;
            if(Name.Contains(TEXT("/flag_prefabs/"))||Name.Contains(TEXT("/flags/")))Flags.Add(Group);
            else if(Name.Contains(TEXT("/snowCats/"))||Name.Contains(TEXT("/snowCat/")))Cats.Add(Group);
            else if(Name.Contains(TEXT("/snowGuns/")))Guns.Add(Group);
        }
        return Flags.Num()==2*alpin::GateCount;
    }
    bool Replace(const Part& P,const FProcMeshSection& Section) const{
        if(Flags.Contains(P.Group))return true;
        auto* Component=Cats.Contains(P.Group)?Groomers:Guns.Contains(P.Group)?Cannons:nullptr;
        if(!Component)return false;
        if(P.Level!=0)return true;
        const FBox& Bounds=Section.SectionLocalBox;
        const FVector Center=Bounds.GetCenter();
        // Keep the source footprint and ground contact even on steep slopes.
        double XX=0,XY=0,YY=0;
        for(const auto& V:Section.ProcVertexBuffer){
            const FVector D=V.Position-Center;
            XX+=D.X*D.X;XY+=D.X*D.Y;YY+=D.Y*D.Y;
        }
        const double Angle=.5*std::atan2(2.*XY,XX-YY);
        const auto Box=Component->GetStaticMesh()->GetBoundingBox();
        const double Scale=FMath::Clamp(Bounds.GetSize().Z/FMath::Max(1.,Box.GetSize().Z),.65,1.35);
        const FVector Foot(Center.X,Center.Y,Bounds.Min.Z-Box.Min.Z*Scale);
        Component->AddInstance(FTransform(FRotator(0,FMath::RadiansToDegrees(Angle),0),Foot,FVector(Scale)),true);
        return true;
    }
};
struct LOD {
    FBox Bounds{ForceInit};
    std::vector<float> Limit;
    TArray<TArray<PMC*>> Levels;
    int32 Current=-1;
    void Finish(){
        if(!Bounds.IsValid)return;
        for(float& V:Limit)if(V>0)V=FMath::Square(V*100.f+float(Bounds.GetExtent().Size()));
    }
    void Tick(const FVector& Eye,float RelativeFov){
        const double Distance=FVector::DistSquared(Eye,Bounds.GetCenter())*RelativeFov;
        int32 Next=0;
        while(Next<Levels.Num()&&Distance>=Limit[Next])++Next;
        if(Next==Current)return;
        if(Levels.IsValidIndex(Current))for(PMC* M:Levels[Current])M->SetVisibility(false);
        if(Levels.IsValidIndex(Next))for(PMC* M:Levels[Next])M->SetVisibility(true);
        Current=Next;
    }
};
struct Grove {
    FProcMeshSection Model;
    std::vector<Tree> Trees;
    UStaticMesh* Pine=nullptr;
    double HeightScale=1.;
    TArray<USceneComponent*> Pool;
    UMaterialInterface* Material=nullptr;
    float Radius=0;
    void Tick(AActor* Owner,const FVector& Eye){
        int32 Used=0;
        // Uniform mesh scale is the stored Y scale, including when X and Z
        // differ. The cards use the same positions and camera distance.
        for(const Tree& T:Trees){
            const FVector Base=Axis(T.Position)*100.;
            if(FVector::DistSquared2D(Eye,Base)>FMath::Square(Radius*100.))continue;
            if(Used==Pool.Num()){
                if(Pine){
                    auto* Mesh=NewObject<UStaticMeshComponent>(Owner);
                    Mesh->SetupAttachment(Owner->GetRootComponent());
                    Mesh->SetStaticMesh(Pine);
                    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Mesh->SetCanEverAffectNavigation(false);
                    Mesh->RegisterComponent();
                    Pool.Add(Mesh);
                }else{
                    PMC* Mesh=NewMesh(Owner,Material,true);
                    Mesh->SetProcMeshSection(0,Model);
                    Mesh->RegisterComponent();
                    Pool.Add(Mesh);
                }
            }
            auto* M=Pool[Used++];
            M->SetRelativeTransform(FTransform(FRotator(0.,T.Yaw,0.),Base,FVector(T.Scale*HeightScale)));
            if(!M->IsVisible())M->SetVisibility(true);
        }
        for(int32 I=Used;I<Pool.Num();++I)if(Pool[I]->IsVisible())Pool[I]->SetVisibility(false);
    }
};
// Environment sources are grouped by their serialized SoundEmitter. The
// native audio handles own playback and linear spatial attenuation.
struct SoundSource {
    uint32 Key;
    Vec Position;
    float Min,Max,Pitch;
};
struct SoundConfig {
    Vec Position;
    float Distance,Volume,MinDelay,MaxDelay;
    uint32 Parallel;
};
static_assert(sizeof(SoundConfig)==32&&sizeof(SoundSource)==28);
struct Emitter {
    SoundConfig Settings;
    std::vector<SoundSource> Clips;
    TArray<int32> Available;
    TArray<TWeakObjectPtr<UAudioComponent>> Playing;
    float Left=0;
};
struct Soundscape {
    TArray<Emitter> Groups;
    TMap<uint32,TStrongObjectPtr<USoundWave>> Library;
    FRandomStream Random{0};
    bool Paused=false;
    bool Read(Reader& In){
        uint32 Count=0;
        if(!In.one(Count)||Count>256)return false;
        for(uint32 I=0;I<Count;++I){
            auto& E=Groups.AddDefaulted_GetRef();
            if(!In.one(E.Settings)||!In.list(E.Clips,128)||!E.Settings.Parallel)return false;
            for(const auto& Clip:E.Clips){
                if(Clip.Min<0||Clip.Max<=Clip.Min||Clip.Pitch<=0)return false;
                if(Library.Contains(Clip.Key))continue;
                FString Name=FString::Printf(TEXT("SW_SC16_%u"),Clip.Key);
                const FString Object=TEXT("/Game/SC16/Scene/Audio/")+Name+TEXT(".")+Name;
                USoundWave* Wave=LoadObject<USoundWave>(nullptr,*Object);
                if(!Wave)return false;
                Library.Add(Clip.Key,TStrongObjectPtr<USoundWave>(Wave));
            }
        }
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_AUDIO emitters=%d waves=%d"),Groups.Num(),Library.Num());
        return true;
    }
    void Tick(AActor* Owner,const FVector& Eye,float Dt,bool Pause){
        if(Pause!=Paused){
            Paused=Pause;
            for(auto& E:Groups)for(auto Weak:E.Playing)if(auto* A=Weak.Get())A->SetPaused(Pause);
        }
        if(Pause||Dt<=0||!Owner->GetWorld()->AllowAudioPlayback())return;
        for(auto& E:Groups){
            const auto& S=E.Settings;
            E.Left-=Dt;
            if(E.Left>0.f||FVector::DistSquared(Eye,Axis(S.Position)*100.)>FMath::Square(S.Distance*100.))continue;
            E.Playing.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& Ref){
                return !Ref.IsValid()||!Ref->IsPlaying();
            });
            if(uint32(E.Playing.Num())>=S.Parallel)continue;
            if(!E.Available.Num())for(int32 I=0;I<int32(E.Clips.size());++I)E.Available.Add(I);
            const int32 Pick=Random.RandRange(0,E.Available.Num()-1);
            const auto& Src=E.Clips[E.Available[Pick]];
            E.Available.RemoveAt(Pick);
            const auto& Wave=Library.FindChecked(Src.Key);
            // Do not start a second copy of an already looping stadium bed.
            if(Wave->bLooping&&E.Playing.Num())continue;
            auto* A=NewObject<UAudioComponent>(Owner);
            A->SetAutoActivate(false);
            A->bAutoDestroy=true;
            A->SetupAttachment(Owner->GetRootComponent());
            A->SetRelativeLocation(Axis(Src.Position)*100.);
            A->SetSound(Wave.Get());
            A->SetVolumeMultiplier(S.Volume);
            A->SetPitchMultiplier(Src.Pitch);
            FSoundAttenuationSettings Falloff;
            Falloff.bAttenuate=true;
            Falloff.bSpatialize=true;
            Falloff.DistanceAlgorithm=EAttenuationDistanceModel::Linear;
            Falloff.AttenuationShapeExtents=FVector(Src.Min*100.,0.,0.);
            Falloff.FalloffDistance=(Src.Max-Src.Min)*100.f;
            A->AdjustAttenuation(Falloff);
            A->RegisterComponent();
            A->Play();
            E.Playing.Add(A);
            // Preserve the original expression, including the final subtraction.
            E.Left=S.MinDelay+Random.FRand()*FMath::Max(S.MinDelay,S.MaxDelay)-S.MinDelay;
        }
    }
};
struct WeatherMesh {
    PMC* Mesh;
    Part Definition;
};
struct Animation {
    UMaterialInstanceDynamic* Sheet;
    Part Definition;
    float Left;
    uint32 Frame;
    void Tick(float Dt){
        if(Dt<=0.f)return;
        if(Left>0.f){Left-=Dt;return;}
        Left=Definition.PeriodOrCutoff;
        const uint32 Columns=Definition.Cols;
        const float U=float(Frame%Columns)/Columns;
        const float V=float(Frame/Columns)/(Definition.Variants*Definition.Rows);
        Sheet->SetVectorParameterValue(TEXT("P_MainTex_ST"),FLinearColor(1.f,1.f,U,1.f-V));
        Sheet->SetScalarParameterValue(TEXT("U"),U);
        Sheet->SetScalarParameterValue(TEXT("V"),V);
        Frame=(Frame+1)%(Columns*Definition.Rows);
    }
};
struct Snowfall {
    struct Flake { FVector Position,Velocity;float Life; };
    Snow Source{};
    PMC* Mesh=nullptr;
    FRandomStream Random;
    TArray<Flake> Flakes;
    TArray<FVector> Vertices;
    FVector LastEye=FVector::ZeroVector;
    bool Read(Reader& In,AActor* Owner,UMaterialInterface* Material){
        if(!In.one(Source)||!Source.Count||Source.Count>20000||!(Source.Life>0))return false;
        Mesh=NewMesh(Owner,Material,false);
        Mesh->SetVisibility(false);
        Random.Initialize(int32(Source.Seed));
        TArray<int32> Indices;
        TArray<FVector2D> UV;
        Vertices.SetNumZeroed(Source.Count*4);
        for(int32 I=0;I<Vertices.Num();I+=4){
            Indices.Append({I,I+1,I+2,I+2,I+1,I+3});
            UV.Append({FVector2D(0,1),FVector2D(1,1),FVector2D(0,0),FVector2D(1,0)});
        }
        Mesh->CreateMeshSection(0,Vertices,Indices,{},UV,{},{},false);
        Mesh->RegisterComponent();
        return true;
    }
    void Tick(const UCameraComponent* Camera,float Dt,bool On){
        if(!Mesh)return;
        if(!On){
            if(Mesh->IsVisible())Mesh->SetVisibility(false);
            Flakes.Reset();
            return;
        }
        const FVector Eye=Camera->GetComponentLocation();
        const FQuat View=Camera->GetComponentQuat();
        const FVector Center=Eye+View.RotateVector(Axis(Source.Offset)*100.);
        const FQuat Basis=View*FQuat(Source.Qz,Source.Qx,Source.Qy,Source.Qw).GetNormalized();
        const FVector Right=View.GetRightVector()*Source.Size*50.;
        const FVector Up=View.GetUpVector()*Source.Size*50.*Source.Length;
        const bool Start=!Flakes.Num()||FVector::DistSquared(Eye,LastEye)>FMath::Square(6000.);
        const FVector Motion=Start?FVector::ZeroVector:(Eye-LastEye)/FMath::Max(.001f,Dt);
        LastEye=Eye;
        if(Start)Flakes.SetNum(Source.Count);
        for(int32 I=0;I<Flakes.Num();++I){
            Flake& F=Flakes[I];
            if(Start||(F.Life-=Dt)<=0.f){
                auto Rand=[this](){return FVector(Random.FRand(),Random.FRand(),Random.FRand());};
                F.Life=Start?Random.FRand()*Source.Life:Source.Life;
                F.Position=Center+Basis.RotateVector((Rand()-FVector(.5))*Axis(Source.Box)*100.);
                F.Velocity=Basis.RotateVector((Axis(Source.Slow)+Rand()*Axis(Source.Fast-Source.Slow))*100.);
                F.Position+=F.Velocity*(Source.Life-F.Life);
            }else F.Position+=F.Velocity*Dt;
            const FVector Stretch=Up+(F.Velocity-Motion)*(.5*Source.Stretch);
            Vertices[4*I]=F.Position-Right-Stretch;
            Vertices[4*I+1]=F.Position+Right-Stretch;
            Vertices[4*I+2]=F.Position-Right+Stretch;
            Vertices[4*I+3]=F.Position+Right+Stretch;
        }
        Mesh->UpdateMeshSection(0,Vertices,{},{},{},{});
        if(!Mesh->IsVisible())Mesh->SetVisibility(true);
    }
};
} // namespace SCScene

#include "SC16Session.h"
#include "SC16FallEquipment.h"
struct FAlpinOriginalWorld {
    TUniquePtr<SCScene::Session> Solver;
    bool UseHardcodedColors=false;
    int32 FallPreview=0;
    TArray<SCScene::LOD> Groups;
    TArray<SCScene::Grove> Groves;
    TArray<SCScene::WeatherMesh> Switches;
    TArray<SCScene::Animation> Animations;
    TMap<uint32,UMaterialInstanceDynamic*> Programs;
    TArray<SCScene::Light> Lights;
    TArray<UDirectionalLightComponent*> Shadows;
    USkyLightComponent* Sky=nullptr;
    UMaterialInstanceDynamic* Fog=nullptr;
    SCScene::Soundscape Sounds;
    SCScene::Snowfall Flurry;
    SCScene::Environment Climate[3]{};
    int32 Active=-1;
    void Weather(int32 Index,const TArray<TObjectPtr<UMaterialInterface>>& Materials){
        if(Index==3)Index=1;
        if(Active==Index)return;
        Active=Index;
        const auto& Env=Climate[Index];
        // WeatherSwitcher stores Sun/Snow/Ice, the UE menu uses Sun/Ice/Snow.
        static const FLinearColor SnowBright[]={{.79f,.82f,.88f},{.79f,.81f,.85f},{.84f,.85f,.87f}};
        static const FLinearColor SnowDark[]={{.4f,.48f,.57f},{.48f,.5f,.52f},{.66f,.71f,.76f}};
        static const FLinearColor IceBright[]={{.82f,.86f,.97f},{.79f,.82f,.9f},{.82f,.86f,.97f}};
        static const FLinearColor IceDark[]={{.34f,.44f,.58f},{.43f,.44f,.46f},{.34f,.44f,.58f}};
        static const float Lightmap[]={.84f,.73f,.25f};
        static const float Bias[]={.125f,-.1f,0.f},Gain[]={1.f,1.27f,1.f};
        FLinearColor Add=FLinearColor::White*Bias[Index],Mul=FLinearColor::White*Gain[Index];
        FLinearColor Bright=SnowBright[Index],Dark=SnowDark[Index],Factor=FLinearColor::White*Lightmap[Index];
        if(!UseHardcodedColors){
            for(const auto& Switch:Switches){
                auto* Program=Programs.FindRef(Switch.Definition.Material[Index]);
                FLinearColor Ice;
                if(!Program||!Program->GetVectorParameterValue(FName(TEXT("P_IceBright")),Ice))continue;
                Program->GetVectorParameterValue(FName(TEXT("P_SnowBright")),Bright);
                Program->GetVectorParameterValue(FName(TEXT("P_SnowDark")),Dark);
                Program->GetVectorParameterValue(FName(TEXT("P_LightmapFactor")),Factor);
                Program->GetVectorParameterValue(FName(TEXT("P_LightmapAdd")),Add);
                Program->GetVectorParameterValue(FName(TEXT("P_LightmapMul")),Mul);
                break;
            }
        }
        for(auto& Switch:Switches){
            if(auto* Program=Programs.FindRef(Switch.Definition.Material[Index])){
                Program->SetVectorParameterValue(TEXT("P_SnowBright"),Bright);
                Program->SetVectorParameterValue(TEXT("P_SnowDark"),Dark);
                Program->SetVectorParameterValue(TEXT("P_LightmapFactor"),Factor);
                Program->SetVectorParameterValue(TEXT("P_LightmapAdd"),Add);
                Program->SetVectorParameterValue(TEXT("P_LightmapMul"),Mul);
                if(UseHardcodedColors){
                    Program->SetVectorParameterValue(TEXT("P_IceBright"),IceBright[Index]);
                    Program->SetVectorParameterValue(TEXT("P_IceDark"),IceDark[Index]);
                }
            }
            auto* Material=Materials[Switch.Definition.Material[Index]].Get();
            if(Material)Switch.Mesh->SetMaterial(0,Material);
            if(!Switch.Definition.Group)Switch.Mesh->SetVisibility(Material!=nullptr);
        }
        for(auto* Sun:Shadows)Sun->SetShadowAmount(Env.Strength);
        for(auto& Item:Programs)Item.Value->SetVectorParameterValue(TEXT("Ambient"),Env.Ambient);
        Sky->SetLightColor(Env.Ambient);
        Fog->SetScalarParameterValue(TEXT("NoSky"),Index==2?1.f:0.f);
        Fog->SetScalarParameterValue(TEXT("StartCm"),Env.Start*100.f);
        Fog->SetScalarParameterValue(TEXT("InvSpan"),.01f/(Env.End-Env.Start));
        Fog->SetVectorParameterValue(TEXT("FogColor"),Env.Fog);
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_WEATHER index=%d fog_m=%.1f..%.1f"),Index,Env.Start,Env.End);
    }
};

bool AAlpinRacer::BuildSC16World(){
    using namespace SCScene;
    const FString Key=UTF8_TO_TCHAR(alpin::Practice->key);
    const FString Path=FPaths::ProjectSavedDir()/TEXT("SC16World")/(Key+TEXT(".world"));
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*Path))return false;
    Reader In{{Bytes.GetData(),size_t(Bytes.Num())}};
    char Tag[8];
    FString Code;
    uint32 Count=0;
    if(!In.one(Tag)||std::memcmp(Tag,"SCWORLD3",8)!=0||!Name(In,Code)||Code!=Key.Mid(4)
       ||!In.one(Count)||Count>1024||!Count)return false;
    OriginalWorld=MakeShared<FAlpinOriginalWorld>();
    auto& World=*OriginalWorld;
    World.UseHardcodedColors=Code!=TEXT("Wen");
    const bool Test=FParse::Param(FCommandLine::Get(),TEXT("SC16ImpactTest"));
    if(RacingMode::Legacy()||Test||FParse::Param(FCommandLine::Get(),TEXT("SC16Native"))){
        World.Solver=MakeUnique<Session>();
        if(!World.Solver->Launch(Code))return false;
        if(FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture")))
            FParse::Value(FCommandLine::Get(),TEXT("SC16FallFrame="),World.FallPreview);
    }
    SceneMaterials.Reset();
    SceneMaterials.Add(nullptr);
    for(uint32 I=0;I<Count;++I){
        FString Asset;
        FLinearColor Solid;
        if(!Name(In,Asset)||!In.one(Solid))return false;
        UMaterialInterface* Mat=nullptr;
        if(Asset.IsEmpty()){
            auto* Instance=UMaterialInstanceDynamic::Create(BaseMaterial,this);
            Instance->SetVectorParameterValue(TEXT("Color"),Solid);
            Mat=Instance;
        }else{
            const bool Desktop=Asset.StartsWith(TEXT("/Game/SC16/Scene/PC/I_"));
            if((!Desktop&&!Asset.StartsWith(TEXT("/Game/SC16/Materials/")))||Asset.Contains(TEXT("..")))return false;
            const FString Object=Asset+TEXT(".")+FPaths::GetCleanFilename(Asset);
            Mat=LoadObject<UMaterialInterface>(nullptr,*Object);
            if(Mat&&Desktop){
                auto* Program=UMaterialInstanceDynamic::Create(Mat,this);
                World.Programs.Add(I+1,Program);
                Mat=Program;
            }
        }
        if(!Mat)return false;
        SceneMaterials.Add(Mat);
    }
    auto Valid=[Count](uint32 I){return I<=Count;};
    auto* Card=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16/Scene/M_SC16Card.M_SC16Card"));
    auto* Post=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/SC16/Scene/M_SC16Fog.M_SC16Fog"));
    if(!Card||!Post||!In.one(World.Climate))return false;
    if(World.Programs.Num()){
        auto& PostFx=Camera->PostProcessSettings;
        PostFx.bOverride_AutoExposureBias=true;PostFx.AutoExposureBias=0.f;
        PostFx.bOverride_ToneCurveAmount=true;PostFx.ToneCurveAmount=0.f;
        PostFx.bOverride_ExpandGamut=true;PostFx.ExpandGamut=0.f;
        PostFx.bOverride_BloomIntensity=true;PostFx.BloomIntensity=0.f;
    }
    World.Fog=UMaterialInstanceDynamic::Create(Post,this);
    Camera->AddOrUpdateBlendable(World.Fog);
    SceneMaterials.Add(World.Fog);
    if(!In.one(Count)||Count>16)return false;
    for(uint32 I=0;I<Count;++I){
        Light L;
        if(!In.one(L))return false;
        World.Lights.Add(L);
        auto* Sun=NewObject<UDirectionalLightComponent>(this);
        Sun->SetMobility(EComponentMobility::Movable);
        Sun->SetupAttachment(GetRootComponent());
        Sun->SetRelativeRotation(Axis(L.Forward).Rotation());
        Sun->SetLightColor(L.Color);
        // Unity directional intensity is dimensionless. UE uses lux.
        Sun->SetIntensity(L.Intensity*2.f*PI);
        Sun->SetForwardShadingPriority(L.Shadow?10:int32(I));
        Sun->SetCastShadows(L.Cast!=0);
        Sun->SetShadowAmount(L.Strength);
        // All 32 source layers fall into three equivalence classes under the
        // masks used by the desktop scenes. Channel 0 also covers the rider.
        if(L.Layers!=531u&&L.Layers!=1057792u&&L.Layers!=0xffffffffu)return false;
        Sun->SetLightingChannels((L.Layers&531u)!=0,(L.Layers&1057792u)!=0,L.Layers==0xffffffffu);
        Sun->DynamicShadowDistanceMovableLight=22000.f;
        if(L.Shadow)World.Shadows.Add(Sun);
        Sun->RegisterComponent();
    }
    auto BindLight=[&](uint32 Material,uint32 Layer){
        auto** Found=World.Programs.Find(Material);
        if(!Found)return;
        const Light* Main=nullptr;
        for(auto& L:World.Lights)if((L.Layers & (1u<<Layer)) && (!Main||L.Intensity>Main->Intensity))Main=&L;
        if(!Main)return;
        (*Found)->SetVectorParameterValue(TEXT("Sun"),FLinearColor(-Main->Forward.x,-Main->Forward.y,-Main->Forward.z,0.f));
        (*Found)->SetVectorParameterValue(TEXT("LightRGB"),Main->Color*Main->Intensity);
    };
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_PROGRAMS desktop=%d"),World.Programs.Num());
    World.Sky=NewObject<USkyLightComponent>(this);
    World.Sky->SetMobility(EComponentMobility::Movable);
    World.Sky->SetupAttachment(GetRootComponent());
    World.Sky->SetIntensity(1.f);
    World.Sky->RegisterComponent();
    uint32 SnowId=0;
    if(!In.one(SnowId)||!Valid(SnowId))return false;
    if(SnowId&&!World.Flurry.Read(In,this,SceneMaterials[SnowId]))return false;
    if(!In.one(Count)||Count>10000)return false;
    World.Groups.SetNum(int32(Count));
    for(auto& Group:World.Groups){
        if(!In.list(Group.Limit,16))return false;
        Group.Levels.SetNum(int32(Group.Limit.size()));
    }
    Replacements Props;
    ModernCourse::Projection CourseUV;
    ModernCourse::Snow Surface;
    if(ModernCourse::Enabled()){
        Surface.Load(this,Selection.weather);
        CourseSurface=Surface.Race;
        if(CourseSurface)CourseUV.Init(*alpin::Original);
        if(Props.Read(Path,Code,Count)){
            if(!BuildOriginalGates())Props.Flags.Reset();
            if(Props.Cats.Num())Props.Groomers=ModernCourse::Instances(this,TEXT("Resort"),TEXT("SM_Groomer_2027"),130000);
            if(Props.Guns.Num())Props.Cannons=ModernCourse::Instances(this,TEXT("Resort"),TEXT("SM_SnowCannon_2027"),115000);
        }else{
            Props={};
            UE_LOG(LogTemp,Warning,TEXT("SC16 scene manifest mismatch, retaining original props"));
        }
    }
    int32 RaceParts=0,SlopeParts=0,WorldParts=0,ModernTrees=0;
    uint32 Sections=0;
    int32 Triangles=0,Trees=0,Fans=0;
    if(!In.one(Sections)||Sections>50000||!Sections)return false;
    for(uint32 I=0;I<Sections;++I){
        Part P;
        FProcMeshSection Section;
        if(!In.one(P))return false;
        const uint32 Layer=P.Kind>>8;
        P.Kind&=255;
        if(Layer>31||P.Kind>4||P.Group>uint32(World.Groups.Num())
           ||!Valid(P.Material[0])||!Valid(P.Material[1])||!Valid(P.Material[2])
           ||!P.Material[0]||!ReadGeometry(In,Section,P.Kind>=2))return false;
        // The scene integrity check counts imported triangles, including replaced LODs.
        Triangles+=Section.ProcIndexBuffer.Num()/3;
        if(P.Group&&Props.Replace(P,Section))continue;
        if(P.Cols==0x4c4d5354u){
            // Preserve the original terrain-mask coordinate alongside the
            // renderer-specific lightmap scale and offset (Unity UV1).
            float S,T;
            FMemory::Memcpy(&S,&P.Rows,4);FMemory::Memcpy(&T,&P.Variants,4);
            for(auto& V:Section.ProcVertexBuffer){
                V.UV3={V.UV1.X,1.-V.UV1.Y};
                V.UV1={V.UV3.X*S+P.PeriodOrCutoff,1.-(V.UV3.Y*T+P.Radius)};
            }
        }
        UMaterialInterface* Mat=SceneMaterials[P.Material[0]].Get();
        for(uint32 Id:P.Material)BindLight(Id,Layer);
        if(auto** Native=World.Programs.Find(P.Material[0]);Native&&P.Kind>=2){
            if(P.Kind==4)Trees+=Section.ProcVertexBuffer.Num()/4;
            else{
                Fans+=Section.ProcVertexBuffer.Num()/4;
                if(P.Kind==3){
                    if(!P.Cols||!P.Rows||!P.Variants||!(P.PeriodOrCutoff>0))return false;
                    World.Animations.Add(Animation{*Native,P,P.PeriodOrCutoff,0});
                }
            }
        }else if(P.Kind>=2){
            UTexture* Sheet=nullptr;
            UTexture* Extra=nullptr;
            if(!Mat->GetTextureParameterValue(FName(TEXT("_MainTex")),Sheet)||!Sheet)return false;
            auto* Dyn=UMaterialInstanceDynamic::Create(Card,this);
            Dyn->SetTextureParameterValue(TEXT("Sheet"),Sheet);
            if(P.Kind==4){
                if(!P.Cols||!P.Rows)return false;
                Dyn->SetScalarParameterValue(TEXT("IsTree"),1.f);
                Dyn->SetScalarParameterValue(TEXT("Cols"),float(P.Cols));
                Dyn->SetScalarParameterValue(TEXT("InvCols"),1.f/P.Cols);
                Dyn->SetScalarParameterValue(TEXT("InvRows"),1.f/P.Rows);
                Dyn->SetScalarParameterValue(TEXT("ClipOffset"),.42f-P.PeriodOrCutoff);
                Trees+=Section.ProcVertexBuffer.Num()/4;
                if(P.Radius>0)Dyn->SetScalarParameterValue(TEXT("RadiusCm"),P.Radius*100.f);
            }else{
                Fans+=Section.ProcVertexBuffer.Num()/4;
                const FName Mask(P.Kind==2?TEXT("_MainTexAlpha"):TEXT("_MaskTex"));
                if(!Mat->GetTextureParameterValue(Mask,Extra)||!Extra)return false;
                Dyn->SetTextureParameterValue(TEXT("Extra"),Extra);
                Dyn->SetScalarParameterValue(TEXT("Separate"),P.Kind==2?1.f:0.f);
                if(P.Kind==3){
                    if(!P.Cols||!P.Rows||!P.Variants||!(P.PeriodOrCutoff>0))return false;
                    Dyn->SetScalarParameterValue(TEXT("Tint"),1.f);
                    Dyn->SetScalarParameterValue(TEXT("Colored"),1.f);
                    World.Animations.Add(Animation{Dyn,P,P.PeriodOrCutoff,0});
                }
            }
            Mat=Dyn;
        }
        bool FixedSurface=false;
        if(CourseSurface&&P.Kind<2){
            const FString Shader=Mat->GetMaterial()->GetName();
            const bool Race=Shader.EndsWith(TEXT("_sc16_track"));
            const bool Slope=Shader.EndsWith(TEXT("_sc16_slopeshader"));
            if(Race||Slope){
                for(auto& V:Section.ProcVertexBuffer){
                    FVector Tangent;
                    V.UV0=CourseUV.UV(V.Position,Tangent);
                    V.Tangent=FProcMeshTangent(FVector::VectorPlaneProject(Tangent,V.Normal).GetSafeNormal(),false);
                }
                if(Race){Mat=Surface.Race;++RaceParts;}
                else{Mat=Surface.Rough;++SlopeParts;}
                FixedSurface=true;
            }else if(Shader.EndsWith(TEXT("_Sc_World_Shader"))){
                Mat=Surface.Side;
                ++WorldParts;
                FixedSurface=true;
            }
        }
        auto* Mesh=NewMesh(this,Mat,P.Kind==1);
        const uint32 Bit=1u<<Layer;
        Mesh->SetLightingChannels((Bit&531u)!=0,(Bit&1057792u)!=0,(Bit&(531u|1057792u))==0);
        if(!P.Material[2]&&P.Material[1])Mesh->SetRenderCustomDepth(true);
        Mesh->SetProcMeshSection(0,Section);
        if(World.Solver&&P.Cols==0x47415445u)World.Solver->Register(Mesh,P,Section);
        if(P.Group){
            auto& Group=World.Groups[P.Group-1];
            if(!Group.Levels.IsValidIndex(P.Level))return false;
            Group.Levels[P.Level].Add(Mesh);
            if(P.Level==0)Group.Bounds+=Section.SectionLocalBox;
            Mesh->SetVisibility(false);
        }
        if(!FixedSurface&&(P.Material[0]!=P.Material[1]||P.Material[0]!=P.Material[2]))
            World.Switches.Add(WeatherMesh{Mesh,P});
        Mesh->RegisterComponent();
    }
    for(auto& Group:World.Groups)Group.Finish();
    if(!In.one(Count)||Count>64)return false;
    for(uint32 I=0;I<Count;++I){
        uint32 Id;
        auto& Grove=World.Groves.AddDefaulted_GetRef();
        if(!In.one(Id)||!Id||!Valid(Id)||!In.one(Grove.Radius)||!ReadGeometry(In,Grove.Model)
           ||!In.list(Grove.Trees,16250))return false;
        BindLight(Id,0);
        Grove.Material=SceneMaterials[Id];
        if(ModernCourse::Enabled()){
            const auto* PathName=ModernCourse::Pines2027[I%UE_ARRAY_COUNT(ModernCourse::Pines2027)];
            if(auto* Pine=LoadObject<UStaticMesh>(nullptr,PathName,nullptr,LOAD_NoWarn)){
                Grove.Pine=Pine;
                CourseTrees.Add(Pine);
                Grove.HeightScale=Grove.Model.SectionLocalBox.GetSize().Z/FMath::Max(1.,Pine->GetBoundingBox().GetSize().Z);
                ModernTrees+=int32(Grove.Trees.size());
            }
        }
    }
    if(ModernCourse::Enabled()){
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_MODERN race=%d slope=%d world=%d trees=%d wings=%d groomers=%d cannons=%d"),
            RaceParts,SlopeParts,WorldParts,ModernTrees,GateWings.Num(),Props.Groomers?Props.Groomers->GetInstanceCount():0,
            Props.Cannons?Props.Cannons->GetInstanceCount():0);
    }
    if(!World.Sounds.Read(In)||!In.bytes.empty())return false;
    if(World.Solver&&!World.Solver->Ready(this,Test))return false;
    World.Weather(Selection.weather,SceneMaterials);
    UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_SCENE course=%s parts=%u triangles=%d lod=%d trees=%d crowd=%d switches=%d"),
        *Key,Sections,Triangles,World.Groups.Num(),Trees,Fans,World.Switches.Num());
    return true;
}

bool AAlpinRacer::StartLegacyDriver(){
    if(!alpin::Original)return false;
    if(!OriginalWorld){
        // The stripped comparison view still has the same physical skier,
        // ground, gates and return logic as the full legacy scene.
        OriginalWorld=MakeShared<FAlpinOriginalWorld>();
        auto& Session=OriginalWorld->Solver;
        Session=MakeUnique<SCScene::Session>();
        const FString Key=UTF8_TO_TCHAR(alpin::Practice->key);
        if(!Session->Launch(Key.Mid(4))||!Session->Ready(this,false,true))return false;
    }
    if(!OriginalWorld->Solver)return false;
    Driver=OriginalWorld->Solver->Driver(Live);
    return true;
}

bool AAlpinRacer::CaptureLegacyFall(const alpin::State& State){
    return OriginalWorld&&OriginalWorld->Solver&&OriginalWorld->Solver->CaptureTick(this,State);
}

void AAlpinRacer::UpdateSC16World(float DeltaSeconds){
    auto& World=*OriginalWorld;
    // For visual tests a single reference frame can be rendered under each
    // weather preset without changing the saved race or its input tape.
    const bool Preview=CaptureRun&&FParse::Param(FCommandLine::Get(),TEXT("SC16WeatherCapture"));
    if(World.Sky)World.Weather(Preview?Selection.weather:Shown.weather,SceneMaterials);
    if(World.Solver){
        const bool Muted=Mode==Phase::Paused||Mode==Phase::Ready||ReplayPaused;
        const bool PreviewFall=CaptureRun&&World.FallPreview>0;
        if(RacingMode::Legacy()&&(Shown.crashed||PreviewFall)&&Athlete){
            const auto Pivot=Athlete->GetSocketLocation(TEXT("bkn_c"));
            FTransform Equipment[4];
            int32 Count=1;
            const bool Movie=PreviewFall&&FParse::Value(FCommandLine::Get(),TEXT("AlpinFrames="),Count)&&Count>1;
            const int32 Rate=Movie&&FParse::Param(FCommandLine::Get(),TEXT("Alpin60"))?60:30;
            const int32 End=FMath::Min(World.FallPreview,220);
            const int32 Step=Movie?FMath::Max(0,CaptureFrame-159)*alpin::Hz/Rate:2*CaptureFrame+1;
            const int32 Age=PreviewFall?FMath::Min(Step,End):-1;
            const bool FinalSample=PreviewFall&&CaptureFrame>=159&&(Age==End||CaptureFrame>=158+Count);
            if(!World.Solver->Fall(this,Athlete,Shown,Mode==Phase::Replay,Age,CaptureFrame,FinalSample,Equipment)){
                UE_LOG(LogTemp,Error,TEXT("ALPIN_LEGACY_FALL missing pose at tick %d"),Shown.tick);
                if(CaptureRun)FPlatformMisc::RequestExit(false);
                return;
            }
            SCScene::PlaceFallEquipment(RaceSkis,LegacyPoleParts,Equipment);
            const FVector Pelvis=Athlete->GetSocketLocation(TEXT("bkn_c"));
            Camera->AddWorldOffset(Pelvis-Pivot);
            if(Movie){
                Camera->SetWorldRotation((Pelvis-Camera->GetComponentLocation()).Rotation());
                Camera->SetFieldOfView(57.f);
            }
        }else if((Shown.crashed||PreviewFall)&&Athlete&&Athlete->GetBoneIndex(TEXT("bkn_c"))!=INDEX_NONE){
            // Preserve the mount offsets chosen by the active visual model. The
            // separate meshes move with the feet and hands during a fall.
            // Legacy poles have separate shafts and baskets. Both must follow
            // the same hand when the animated rider switches to the fall pose.
            const FName Socket[]={TEXT("frs_l"),TEXT("frs_r"),TEXT("ctrl_stk_l"),TEXT("ctrl_stk_r"),
                                  TEXT("ctrl_stk_l"),TEXT("ctrl_stk_r")};
            const bool Split=LegacyPoleParts.Num()==4;
            UStaticMeshComponent* Equipment[]={RaceSkis.Num()>=2?RaceSkis[0].Get():nullptr,
                RaceSkis.Num()>=2?RaceSkis[1].Get():nullptr,
                Split?LegacyPoleParts[0].Get():RacePoles.Num()>=2?RacePoles[0].Get():nullptr,
                Split?LegacyPoleParts[2].Get():RacePoles.Num()>=2?RacePoles[1].Get():nullptr,
                Split?LegacyPoleParts[1].Get():nullptr,Split?LegacyPoleParts[3].Get():nullptr};
            FTransform Relative[UE_ARRAY_COUNT(Socket)];
            static_assert(UE_ARRAY_COUNT(Equipment)==UE_ARRAY_COUNT(Socket));
            for(int32 I=0;I<UE_ARRAY_COUNT(Equipment);++I){
                if(Athlete->GetBoneIndex(Socket[I])==INDEX_NONE)Equipment[I]=nullptr;
                if(Equipment[I])Relative[I]=Equipment[I]->GetComponentTransform().GetRelativeTransform(Athlete->GetSocketTransform(Socket[I]));
            }
            const FVector Pivot=Athlete->GetSocketLocation(TEXT("bkn_c"));
            if(PreviewFall&&!Shown.crashed){
                // Offscreen inspection only. Keep the replay tape and Shown unchanged.
                auto Sample=Shown;
                if(CaptureFrame==0)World.Solver->Update(this,Athlete,Sample,true);
                alpin::crash(Sample);
                Sample.tick+=FMath::Clamp(CaptureFrame+1,1,FMath::Clamp(World.FallPreview,1,220));
                World.Solver->Update(this,Athlete,Sample,true);
            }else World.Solver->Update(this,Athlete,Shown,Muted);
            for(int32 I=0;I<UE_ARRAY_COUNT(Equipment);++I)if(Equipment[I])
                Equipment[I]->SetWorldTransform(Relative[I]*Athlete->GetSocketTransform(Socket[I]));
            const FVector Travel=Athlete->GetSocketLocation(TEXT("bkn_c"))-Pivot;
            Camera->AddWorldOffset(Travel);
            if(PreviewFall&&CaptureFrame==159)
                UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_FALL frames=%d pelvis_cm=%.3f mounted=%d"),World.FallPreview,Travel.Size(),
                    int32(Equipment[0]!=nullptr)+int32(Equipment[1]!=nullptr)+int32(Equipment[2]!=nullptr)+int32(Equipment[3]!=nullptr));
        }else World.Solver->Update(this,Athlete,Shown,Muted);
    }
    if(!World.Sky)return;
    const FVector Eye=Camera->GetComponentLocation();
    const float Vertical=2.f*FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5f))
        /Camera->AspectRatio);
    const float Ratio=FMath::RadiansToDegrees(Vertical)/60.f;
    for(auto& Group:World.Groups)Group.Tick(Eye,Ratio);
    for(auto& Grove:World.Groves)Grove.Tick(this,Eye);
    const float Dt=Mode==Phase::Paused?0.f:DeltaSeconds;
    for(auto& Anim:World.Animations)Anim.Tick(Dt);
    World.Flurry.Tick(Camera,Dt,World.Active==2);
    World.Sounds.Tick(this,Eye,Dt,Mode==Phase::Paused||Mode==Phase::Ready||ReplayPaused);
}
