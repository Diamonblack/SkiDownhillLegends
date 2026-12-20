#include "AlpinMode.h"
#include "RiderStudio.h"
#include "Core/StelvioChairlift.h"
#include "Misc/App.h"
#include "RacingMode.h"
#include "Core/SC16Pilot.h"
#include "Core/TrainingPilot.h"
#include "ProceduralMeshComponent.h"
#include "Core/RaceInput.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Core/RaceTV.h"
#include "Core/StelvioRunout.h"
#include "Components/PoseableMeshComponent.h"
#include "SkiVisual.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "AlpineLightStudy.h"
#endif
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

namespace {
struct FTrackChoice {const char* Key;const TCHAR* Label;};
constexpr FTrackChoice OriginalTracks[]={
    {"SC16Bcr",TEXT("Beaver Creek")},{"SC16Gro",TEXT("Gröden")},{"SC16Bor",TEXT("Bormio")},
    {"SC16Wen",TEXT("Wengen")},{"SC16Kiz",TEXT("Kitzbühel")},{"SC16Gar",TEXT("Garmisch")},
    {"SC16Mor",TEXT("St. Moritz")},{"SC16Soc",TEXT("Sochi")},{"SC16Schl",TEXT("Schladming")},
    {"SC16Vdi",TEXT("Val d’Isère")}
};
// Same single-course lifetime as alpin::Practice. Keep all four maps alive
// during replays and weather changes, but only one course in memory.
TUniquePtr<alpin::tracks::Track> ActiveTrack;
FString OriginalName;
class FAlpinRaceInputProcessor final : public IInputProcessor {
public:
    explicit FAlpinRaceInputProcessor(alpin::TimedInput& Input):Controls(Input){}
    void Tick(float,FSlateApplication&,TSharedRef<ICursor>) override{}
    bool HandleKeyDownEvent(FSlateApplication&,const FKeyEvent& Event) override{
        if(!Event.IsRepeat())Read(Event,Event.GetKey(),1.f);
        return false;
    }
    bool HandleKeyUpEvent(FSlateApplication&,const FKeyEvent& Event) override{
        Read(Event,Event.GetKey(),0.f);
        return false;
    }
    bool HandleAnalogInputEvent(FSlateApplication&,const FAnalogInputEvent& Event) override{
        Read(Event,Event.GetKey(),Event.GetAnalogValue());
        return false;
    }
private:
    alpin::TimedInput& Controls;
    void Read(const FInputEvent& Event,const FKey& Key,float Value){
        using C=alpin::TimedInput;
        static const FKey Keys[C::Count]={EKeys::Left,EKeys::Right,EKeys::Up,EKeys::Down,
            EKeys::A,EKeys::D,EKeys::W,EKeys::S,EKeys::SpaceBar,EKeys::Gamepad_FaceButton_Left,
            EKeys::Gamepad_LeftX,EKeys::Gamepad_LeftY,EKeys::Gamepad_RightTriggerAxis,EKeys::Gamepad_LeftTriggerAxis};
        for(int32 I=0;I<C::Count;++I)if(Key==Keys[I]){
            Controls.push(FPlatformTime::ToSeconds64(Event.GetEventTimestamp()),C::Channel(I),Value);
            break;
        }
    }
};
}
void AAlpinRacer::OnApplicationFocusChanged(bool Active){
    RaceInputFocused=Active;
    LastRaceFrame=0;
    TimedControls.releaseAll();
    if(!Active){
        if(Mode==Phase::Running)Mode=Phase::Paused;
        if(Mode==Phase::Ready)Countdown=0;
    }
}
void AAlpinRacer::RemoveTimedInput(){
    if(FSlateApplication::IsInitialized()){
        FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ApplicationFocusHandle);
        if(RaceInputProcessor.IsValid())FSlateApplication::Get().UnregisterInputPreProcessor(RaceInputProcessor);
    }
    ApplicationFocusHandle.Reset();RaceInputProcessor.Reset();TimedControls.releaseAll();
}
namespace {
bool OpenOriginal(const FString& Requested){
    for(const auto& Choice:OriginalTracks){
        if(!Requested.Equals(UTF8_TO_TCHAR(Choice.Key),ESearchCase::IgnoreCase))continue;
        const FString File=FPaths::ProjectSavedDir()/TEXT("SC16Tracks")/(FString(UTF8_TO_TCHAR(Choice.Key))+TEXT(".bin"));
        TArray<uint8> Bytes;
        ActiveTrack=MakeUnique<alpin::tracks::Track>();
        if(!FFileHelper::LoadFileToArray(Bytes,*File)||
           !ActiveTrack->load(Choice.Key,{Bytes.GetData(),size_t(Bytes.Num())}))return false;
        alpin::selectOriginal(*ActiveTrack);
        OriginalName=Choice.Label;
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16 course=%s terrain=%d obstacles=%d parts=%d start=%.2f finish=%.0f"),
            *Requested,int32(ActiveTrack->piste.triangles.size()),int32(ActiveTrack->obstacles.triangles.size()),
            int32(ActiveTrack->scenery.size()),ActiveTrack->start,alpin::Finish);
        return true;
    }
    return false;
}
FString TimeText(double Seconds){
    int32 Ms=FMath::RoundToInt(Seconds*1000.);
    return FString::Printf(TEXT("%02d:%02d.%03d"),Ms/60000,(Ms/1000)%60,Ms%1000);
}
FString RecordFile(bool Daily){
    if(RacingMode::Legacy()&&alpin::Practice)
        return FPaths::ProjectSavedDir()/(FString(UTF8_TO_TCHAR(alpin::Practice->key))+TEXT("-legacy-v1.run"));
    const FString Name=alpin::Practice?FString(UTF8_TO_TCHAR(alpin::Practice->key))+UTF8_TO_TCHAR(alpin::courseRevision())+TEXT("-sc8.run"):
        Daily?TEXT("sonnenjoch-daily-sc8.run"):TEXT("sonnenjoch-open-sc8.run");
    return FPaths::Combine(FPaths::ProjectSavedDir(),Name);
}
bool TechniqueDemo(){
    return alpin::Practice&&!alpin::Original&&!RacingMode::Legacy()&&FParse::Param(FCommandLine::Get(),TEXT("AlpinTechnique"));
}
FString ReferenceFile(bool LateLine=false){
    if(TechniqueDemo()){
        const FString Key=UTF8_TO_TCHAR(alpin::Practice->key);
        const FString Prefix=Key+UTF8_TO_TCHAR(alpin::courseRevision());
        return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Test"),Prefix+(LateLine?TEXT("-late-sc8.run"):TEXT("-cut-press-sc8.run")));
    }
    return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Test"),
        alpin::Practice?FPaths::GetCleanFilename(RecordFile(false)):FString(TEXT("reference-sc8.run")));
}
// The public build has no saved tapes. Drive with normal inputs, then replay
// them independently so the demo and smoke test exercise the same simulation.
bool CreateTrainingReference(std::vector<alpin::State>& Frames){
    alpin::State Run;
    const alpin::test::Pilot Pilot;
    auto Tape=alpin::header(Run);
    while(!Run.done&&!Run.dnf&&!Run.misses&&!Run.contacts){
        const auto Input=alpin::keyboard(Pilot(Run));
        alpin::record(Tape,Input);
        alpin::step(Run,Input);
    }
    alpin::State End;
    if(!Run.done||Run.misses||Run.contacts||!alpin::replay(Tape,End,&Frames)||
       Run.tick!=End.tick||Run.time!=End.time||Run.y!=End.y||End.contacts||End.misses){
        Frames.clear();
        UE_LOG(LogTemp,Error,TEXT("Training reference failed at step %d, gate %d"),Run.tick,Run.next);
        return false;
    }
    if(alpin::isStelvio()&&!TechniqueDemo()){
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReferenceFile()),true);
        if(!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Tape.c_str()),*ReferenceFile(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp,Warning,TEXT("Cannot write profiled training replay"));
    }
    return true;
}
// Never run the modern recording through the desktop physics or vice versa.
// Build a missing test tape from controls, verify a second independent run,
// then put it under Saved/Test. This cannot replace a personal best.
bool CreateLegacyReference(alpin::MotionDriver Driver,std::vector<alpin::State>& Frames){
    alpin::State Run({1,0});
    auto Tape=alpin::header(Run,Driver);
    while(!Run.done&&!Run.dnf&&!Run.misses&&!Run.contacts){
        const auto Keys=alpin::test::sc16Pilot(Run,.67,.22,.7,27.);
        const auto Input=alpin::keyboard(Keys);
        alpin::record(Tape,Input);
        alpin::step(Run,Input,Driver);
    }
    alpin::State End;
    if(!Run.done||Run.contacts||Run.misses||!alpin::replay(Tape,End,&Frames,Driver)||
       Run.tick!=End.tick||Run.time!=End.time||(Run.body.position-End.body.position).length()!=0.f){
        Frames.clear();
        UE_LOG(LogTemp,Error,TEXT("ALPIN_LEGACY_REFERENCE_FAILED gates=%d step=%d misses=%d contacts=%d dnf=%d repeated=%d"),
            Run.next,Run.tick,Run.misses,Run.contacts,int32(Run.dnf),End.tick);
        return false;
    }
    if(!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Tape.c_str()),*ReferenceFile(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        UE_LOG(LogTemp,Warning,TEXT("Legacy reference only available in memory"));
    UE_LOG(LogTemp,Display,TEXT("ALPIN_LEGACY_REFERENCE gates=%d steps=%d ms=%d repeat=1"),Run.next,Run.tick,alpin::millis(Run));
    return true;
}
}
AAlpinMode::AAlpinMode(){
    DefaultPawnClass=AAlpinRacer::StaticClass();
    HUDClass=AAlpinHUD::StaticClass();
}
void AAlpinMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer){
    if(NewPlayer && !NewPlayer->GetPawn()){
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(auto* Racer=GetWorld()->SpawnActor<AAlpinRacer>(FVector::ZeroVector,FRotator::ZeroRotator,Params)){
            NewPlayer->Possess(Racer);
            NewPlayer->SetViewTarget(Racer);
        }
    }
}
AAlpinRacer::AAlpinRacer(){
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CourseRoot")));
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("RaceCamera"));
    Camera->SetupAttachment(GetRootComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> B(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> S(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> T(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Box=B.Object;Ball=S.Object;Tube=T.Object;BaseMaterial=M.Object;
}
void AAlpinRacer::BeginPlay(){
    Super::BeginPlay();
    FString Requested;
    alpin::selectLayout(nullptr);
    ActiveTrack.Reset();
    if(FParse::Value(FCommandLine::Get(),TEXT("Piste="),Requested)){
        if(Requested.StartsWith(TEXT("SC16"))){
            if(!OpenOriginal(Requested)){
                UE_LOG(LogTemp,Error,TEXT("SC16 track missing or invalid (%s). Rebuild with python Tools/ImportSC16.py"),*Requested);
                SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
            }
            Daily=false;Selection.ski=1;
        }
        for(int32 I=0;I<UE_ARRAY_COUNT(alpin::Layouts);++I){
            const auto& P=alpin::Layouts[I];
            if(Requested.Equals(UTF8_TO_TCHAR(P.key),ESearchCase::IgnoreCase)){
                alpin::selectLayout(&P);
                Daily=false;Selection.ski=TechniqueDemo()?0:1;
                break;
            }
        }
    }
    if(RacingMode::Legacy()&&!alpin::Original){
        UE_LOG(LogTemp,Error,TEXT("Legacy requires an original SC16 course"));
        SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
    }
    FString WeatherName;
    if(FParse::Value(FCommandLine::Get(),TEXT("SkiWeather="),WeatherName)){
        if(WeatherName.Equals(TEXT("Ice"),ESearchCase::IgnoreCase))Selection.weather=1;
        if(WeatherName.Equals(TEXT("Snow"),ESearchCase::IgnoreCase))Selection.weather=2;
        if(WeatherName.Equals(TEXT("ExtremeIce"),ESearchCase::IgnoreCase)){Selection.weather=3;Selection.ski=4;}
        if(Selection.weather)Daily=false;
    }
    FString Values;
    if(FParse::Value(FCommandLine::Get(),TEXT("SkiSetup="),Values)){
        TArray<FString> Parts;Values.ParseIntoArray(Parts,TEXT("-"),false);
        if(Parts.Num()==3){
            alpin::sc::Ski Custom{};
            if(LexTryParseString(Custom.turn,*Parts[0])&&LexTryParseString(Custom.edge,*Parts[1])&&
               LexTryParseString(Custom.glide,*Parts[2])&&Custom.valid()){
                Selection.ski=5;Selection.custom=Custom;CustomSki=Custom;HasCustom=true;Daily=false;
            }
        }
    }
    Url=TEXT("https://cup.mellowhome.net");Alias=TEXT("Gast");
    GConfig->GetString(TEXT("AlpinCup"),TEXT("Url"),Url,GGameIni);
    GConfig->GetString(TEXT("AlpinCup"),TEXT("Name"),Alias,GGameIni);
    FParse::Value(FCommandLine::Get(),TEXT("Racer="),Alias);
    LoadCup();
    const auto Chosen=Selection.values();
    UE_LOG(LogTemp,Display,TEXT("ALPIN_PHYSICS %s hz=%d ski=%d-%d-%d weather=%d daily=%d"),
        RacingMode::Legacy()?TEXT("L16"):TEXT("SC8"),alpin::Hz,Chosen.turn,Chosen.edge,Chosen.glide,Selection.weather,int32(Daily));
    BuildMountain();
    if(alpin::Original&&!SnowReady)return;
    if(RacingMode::Legacy()&&!StartLegacyDriver()){
        UE_LOG(LogTemp,Error,TEXT("The SC16 desktop physics session could not be started."));
        SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
    }
    BuildRacers();
    if(RacingMode::Remaster()&&(!Athlete||RaceSkis.Num()!=4||RacePoles.Num()!=2||Motions.Num()!=10)){
        UE_LOG(LogTemp,Error,TEXT("Incomplete 2027 racer, animations or equipment"));
        SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
    }
    if(RacingMode::Legacy()&&(!Athlete||RaceSkis.Num()!=4||Motions.Num()!=10)){
        UE_LOG(LogTemp,Error,TEXT("Missing isolated legacy rider or equipment"));
        SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPIN_MODE %s physics=%s rider_slots=%d ski=%s record=%s"),
        RacingMode::Legacy()?TEXT("Legacy"):TEXT("Modern"),Driver?TEXT("SC16.Dn.N"):TEXT("C++"),
        Athlete?Athlete->GetNumMaterials():0,RaceSkis.Num()?*GetPathNameSafe(RaceSkis[0]->GetStaticMesh()):TEXT("none"),*RecordFile(Daily));
    LoadBest();
    FString File;
    const bool Smoke=FParse::Param(FCommandLine::Get(),TEXT("AlpinSmoke"));
    if(TechniqueDemo()){
        const auto LoadLine=[&](bool LateLine,std::vector<alpin::State>& Frames){
            alpin::State End;
            return FFileHelper::LoadFileToString(File,*ReferenceFile(LateLine))&&File.Len()<=alpin::MaxTape&&
                alpin::replay(TCHAR_TO_UTF8(*File),End,&Frames)&&End.daily()&&!End.misses&&!End.contacts;
        };
        if(!LoadLine(false,ReferenceFrames)||!LoadLine(true,DemoRival)||ReferenceFrames.back().time>=DemoRival.back().time){
            UE_LOG(LogTemp,Error,TEXT("Technique comparison failed. Regenerate both runs with Tools/PhysicsTest.ps1"));
            SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
        }
        const auto Comparison=alpin::review(DemoRival,ReferenceFrames);
        if(Comparison.sector<0||Comparison.through<Comparison.sector){
            UE_LOG(LogTemp,Error,TEXT("Technique split comparison failed"));
            SetActorTickEnabled(false);FPlatformMisc::RequestExit(false);return;
        }
        UE_LOG(LogTemp,Display,TEXT("ALPIN_REVIEW_OK sector=%d through=%d loss_ms=%.3f exit_ms=%.3f"),
            Comparison.sector+1,Comparison.through+1,1000.*Comparison.loss,1000.*Comparison.throughLoss);
        Simulated=true;
        Online=ReferenceFrames;
        UE_LOG(LogTemp,Display,TEXT("ALPIN_TECHNIQUE_OK gates=%d late_ms=%d fast_ms=%d"),
            alpin::GateCount,alpin::millis(DemoRival.back()),alpin::millis(ReferenceFrames.back()));
    }else if(RacingMode::SourceOnly()){
        if((alpin::Practice||Smoke)&&CreateTrainingReference(ReferenceFrames)&&alpin::Practice)
            Online=ReferenceFrames;
    }else if(alpin::Practice){
        alpin::State Final;
        const bool Loaded=FFileHelper::LoadFileToString(File,*ReferenceFile())&&File.Len()<=alpin::MaxTape&&
            alpin::replay(TCHAR_TO_UTF8(*File),Final,&ReferenceFrames,Driver);
        if(Loaded||(Driver&&CreateLegacyReference(Driver,ReferenceFrames))||
           (!Driver&&alpin::isStelvio()&&CreateTrainingReference(ReferenceFrames)))Online=ReferenceFrames;
        else ReferenceFrames.clear();
    }
    ResetRun();
    if(alpin::Practice&&FParse::Param(FCommandLine::Get(),TEXT("AlpinDemo"))){
        if(!ReferenceFrames.empty()){
            Mode=Phase::Replay;ReferenceReplay=true;ReplayFrame=0;
#if !UE_BUILD_SHIPPING
            if(FParse::Param(FCommandLine::Get(),TEXT("AlpinAudioTest")))Countdown=2.5;
#endif
        }else Message=TEXT("Referenzlauf fehlt");
    }
    ShowGround=FParse::Param(FCommandLine::Get(),TEXT("AlpinGroundInfo"));
    CaptureRun=FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture"));
    if(!Driver&&!CaptureRun&&FSlateApplication::IsInitialized()){
        auto& Slate=FSlateApplication::Get();
        RaceInputProcessor=MakeShared<FAlpinRaceInputProcessor>(TimedControls);
        if(Slate.RegisterInputPreProcessor(RaceInputProcessor,EInputPreProcessorType::PreGame)){
            ApplicationFocusHandle=Slate.OnApplicationActivationStateChanged().AddUObject(this,&AAlpinRacer::OnApplicationFocusChanged);
        }else RaceInputProcessor.Reset();
    }
    TV=!CaptureRun||FParse::Param(FCommandLine::Get(),TEXT("RaceTV"));
    if(!RacingMode::Legacy()&&!alpin::Original)Lines=FParse::Param(FCommandLine::Get(),TEXT("AlpinTechnique"));
    Shot=Mode==Phase::Replay?3:0;
    FParse::Value(FCommandLine::Get(),TEXT("TVShot="),Shot);
    Shot=FMath::Clamp(Shot,0,4);
    if(CaptureRun && FParse::Param(FCommandLine::Get(),TEXT("AlpinClose")))Shot=1;
    NearCam=Shot==1;
    if(!RacingMode::Legacy()&&Athlete){
        PrepareStudio();
#if !UE_BUILD_SHIPPING
        if(Smoke&&FParse::Param(FCommandLine::Get(),TEXT("RiderStudioTest"))&&!TestStudio(ReferenceFile())){
            UE_LOG(LogTemp,Error,TEXT("RIDER_STUDIO_TEST failed"));
            FPlatformMisc::RequestExit(false);return;
        }
#endif
    }
    if(Smoke&&FParse::Param(FCommandLine::Get(),TEXT("AlpinBrakeTest"))){
        // Compare from the same start, including the three automatic seconds.
        // Each legacy trial must initialise its own desktop solver at tick zero.
        auto Trial=[&](bool Brake){
            alpin::State Run(Selection);
            const auto Keys=alpin::raceControl(false,false,true,Brake,false,0,0,0,0);
            for(int32 I=0;I<480;++I)alpin::step(Run,Keys,Driver);
            return Run;
        };
        const auto Tucked=Trial(false),Braked=Trial(true);
        bool Valid=!Braked.dnf&&!Braked.contacts&&!Tucked.dnf&&!Tucked.contacts&&Braked.brakeHeld
            &&Braked.brake>.99&&Braked.grounded&&Braked.measuredSpeed()<Tucked.measuredSpeed();
        if(Athlete&&Athlete->GetBoneIndex(TEXT("frs_l"))!=INDEX_NONE&&RaceSkis.Num()>=2){
            FSkiChecks SkiChecks;
            auto Measure=[&](const alpin::State& Frame){
                PlaceRacer(0,&Frame);
                SkiChecks.Sample(Athlete,Frame,RaceSkis[0],RaceSkis[1]);
                auto Joint=[&](const TCHAR* Name){return Athlete->GetSocketTransform(FName(Name),RTS_Component).GetLocation();};
                const double Height=Joint(TEXT("hls_1_c")).Z-.5*(Joint(TEXT("frs_l")).Z+Joint(TEXT("frs_r")).Z);
                return FVector2D(Height,FVector::Dist(Joint(TEXT("ctrl_stk_l")),Joint(TEXT("ctrl_stk_r"))));
            };
            auto Glide=Braked;Glide.brake=0.;
            const FVector2D Base=Measure(Glide),Full=Measure(Braked);
            UE_LOG(LogTemp,Display,TEXT("ALPIN_BRAKE_POSE neck_cm=%.1f->%.1f hands_cm=%.1f->%.1f"),Base.X,Full.X,Base.Y,Full.Y);
            Valid=Valid&&Full.X>Base.X+10.&&Full.Y>Base.Y+15.&&SkiChecks.Valid();
        }else Valid=false;
        UE_LOG(LogTemp,Display,TEXT("ALPIN_BRAKE_TEST pass=%d tuck_kmh=%.3f brake_kmh=%.3f posture=%.3f"),
            int32(Valid),Tucked.measuredSpeed()*3.6,Braked.measuredSpeed()*3.6,Braked.body.posture);
        if(!Valid){FPlatformMisc::RequestExit(false);return;}
    }
    if(Smoke&&RacingMode::SourceOnly()){
        TInlineComponentArray<UProceduralMeshComponent*> Terrain(this);
        const bool Remaster=RacingMode::Remaster();
        bool Valid=Box&&Ball&&Tube&&BaseMaterial&&Body.Num()==58
            &&(Remaster?Athlete&&Athlete->GetNumMaterials()==13&&Athlete->GetNumBones()==55:!Athlete&&RaceSkis.IsEmpty())
            &&!ReferenceFrames.empty()&&Terrain.Num()>0;
        for(auto* Mesh:Terrain){
            if(Mesh==SkiTracksMesh.Get())continue; // Empty until the first turn.
            const auto* Section=Mesh->GetProcMeshSection(0);
            Valid=Valid&&Section&&Section->ProcIndexBuffer.Num()>=3&&Mesh->GetMaterial(0);
        }
        if(Valid){
            FSkiChecks SkiChecks;
            for(const auto Index:{size_t(0),ReferenceFrames.size()/2,ReferenceFrames.size()-1}){
                PlaceRacer(0,&ReferenceFrames[Index]);
                if(Remaster){
                    Valid=Valid&&Athlete->IsVisible()&&Athlete->GetComponentTransform().IsValid();
                    for(const auto& Ski:RaceSkis)Valid=Valid&&Ski->GetStaticMesh();
                    for(const auto& Pole:RacePoles)Valid=Valid&&Pole->GetStaticMesh()&&Pole->IsVisible();
                    SkiChecks.Sample(Athlete,ReferenceFrames[Index],RaceSkis[0],RaceSkis[1]);
                }
                for(int32 I=0;I<29;++I){
                    const auto* Part=Body[I].Get();
                    Valid=Valid&&(Part->IsVisible()!=Remaster)&&Part->GetStaticMesh()&&Part->GetMaterial(0)
                        &&Part->GetComponentTransform().IsValid();
                }
            }
            if(Remaster)Valid=SkiChecks.Valid()&&Valid;
        }
        if(Valid){
            const auto& End=ReferenceFrames.back();
            UE_LOG(LogTemp,Display,TEXT("ALPIN_PROCEDURAL_OK meshes=%d frames=%d flights=%d"),Terrain.Num(),int32(ReferenceFrames.size()),End.flights);
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SMOKE_OK gates=%d ms=%d course=%s"),End.next,alpin::millis(End),UTF8_TO_TCHAR(alpin::Practice?alpin::Practice->key:alpin::Course));
        }else UE_LOG(LogTemp,Error,TEXT("Procedural race validation failed"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(CaptureRun||Smoke){
        if(alpin::Original){
            // The impact check exercises the live muscle rig, while ordinary
            // reference replays only need the driving integrator.
            alpin::State Offline(Selection);
            const bool TestFall=Driver&&!CaptureRun&&FParse::Param(FCommandLine::Get(),TEXT("SC16ImpactTest"));
            auto& Probe=TestFall?Live:Offline;
            for(int I=0;I<300;++I)alpin::step(Probe,alpin::sc::Control{},Driver);
            if(Probe.dnf||Probe.contacts||Probe.station<=alpin::Original->start||alpin::Maps!=&alpin::Original->maps){
                UE_LOG(LogTemp,Error,TEXT("SC16 start or ground check failed"));
                FPlatformMisc::RequestExit(false);return;
            }
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_START weather=%d at=%.2f glide=%.8f"),Probe.weather,Probe.station,Probe.tuning.glide);
            if(Driver&&!CaptureRun){
                // Exercise the playable path, including a return and fresh run.
                const auto Straight=Probe.body.position;
                for(int I=0;I<38;++I)alpin::step(Probe,alpin::keyboard(alpin::Right|alpin::Tuck),Driver);
                const auto Right=Probe.body.position;
                const float At=Probe.station;
                alpin::crash(Probe);
                int WaitSteps=0;
                while(Probe.crashed&&!Probe.dnf&&WaitSteps<225){
                    if(TestFall&&!CaptureLegacyFall(Probe)){FPlatformMisc::RequestExit(false);return;}
                    alpin::step(Probe,alpin::sc::Control{},Driver);
                    ++WaitSteps;
                }
                const auto ReturnedAt=Probe.station;
                const auto ReturnSpeed=Probe.measuredSpeed();
                const bool Reset=WaitSteps==221&&!Probe.dnf&&!Probe.crashed&&ReturnedAt<At&&ReturnSpeed>0.;
                alpin::step(Probe,alpin::sc::Control{},Driver);
                const bool Returned=Reset&&!Probe.crashed&&!Probe.dnf&&Probe.measuredSpeed()>0.;
                UE_LOG(LogTemp,Display,TEXT("ALPIN_LEGACY_RETURN steps=%d from=%.7f at=%.7f speed=%.7f next=%.7f speedNext=%.7f crashed=%d contacts=%d dnf=%d"),
                    WaitSteps,At,ReturnedAt,ReturnSpeed,Probe.station,Probe.measuredSpeed(),int32(Probe.crashed),Probe.contacts,int32(Probe.dnf));
                Probe=alpin::State(Selection);
                for(int I=0;I<300;++I)alpin::step(Probe,alpin::sc::Control{},Driver);
                const bool Repeated=(Straight-Probe.body.position).length()==0.f;
                for(int I=0;I<38;++I)alpin::step(Probe,alpin::keyboard(alpin::Left|alpin::Tuck),Driver);
                const float Spread=(Right-Probe.body.position).length();
                if(!Returned||!Repeated||!(Spread>0.f)||Probe.dnf||Probe.contacts){
                    UE_LOG(LogTemp,Error,TEXT("ALPIN_LEGACY_FAIL reset=%d repeat=%d spread=%f"),Returned,Repeated,Spread);
                    FPlatformMisc::RequestExit(false);return;
                }
                UE_LOG(LogTemp,Display,TEXT("ALPIN_LEGACY_OK reset=1 repeat=1 spread_m=%.5f"),Spread);
            }
        }
        if(Driver){
            auto LegacyTape=alpin::header(Selection,Driver);
            auto ModernTape=alpin::header(Selection);
            const alpin::sc::Control Analog{.6f,0.f,.3f,true};
            alpin::record(LegacyTape,Analog);alpin::record(ModernTape,Analog);
            alpin::State Check;
            std::vector<alpin::State> Frames;
            alpin::replay(ModernTape,Check,&Frames,Driver);
            const bool RejectedModern=Frames.empty();
            alpin::replay(LegacyTape,Check,&Frames);
            const bool RejectedLegacy=Frames.empty();
            alpin::replay(LegacyTape,Check,&Frames,Driver);
            if(!RejectedModern||!RejectedLegacy||Frames.size()!=2||Check.tick!=1||Check.dnf){
                UE_LOG(LogTemp,Error,TEXT("Replay format or driver mismatch"));
                FPlatformMisc::RequestExit(false);return;
            }
        }
        const FString Sample=ReferenceFile();
        FString TapeText;
        alpin::State Result;
        if(Body.Num()==58 && RaceSkis.Num()==4 && Box && Ball && Tube && BaseMaterial && Athlete && SnowReady && Motions.Num()==10
            && FFileHelper::LoadFileToString(TapeText,*Sample)
            && alpin::replay(TCHAR_TO_UTF8(*TapeText),Result,nullptr,Driver) && Result.misses==0 && Result.contacts==0
            && Result.done && Result.next==alpin::GateCount && Result.time>0 && Result.time<660){
            if(CaptureRun){
                ReferenceReplay=alpin::Practice!=nullptr;
                if(alpin::Practice)Previous=ReferenceFrames;
                else alpin::replay(TCHAR_TO_UTF8(*TapeText),Result,&Previous);
                Mode=Phase::Replay;
                ReplayFrame=1640;
                FParse::Value(FCommandLine::Get(),TEXT("AlpinFrame="),ReplayFrame);
                ReplayFrame=FMath::Clamp(ReplayFrame,0,int32(Previous.size())-1);
                if(FParse::Param(FCommandLine::Get(),TEXT("AlpinAir"))){
                    for(int32 I=0;I<int32(Previous.size());++I)
                        if(Previous[I].clearance()>Previous[ReplayFrame].clearance())ReplayFrame=I;
                }
                if(FParse::Param(FCommandLine::Get(),TEXT("GateCam")) && !alpin::Original){
                    // Fixed shader clock for matched wake-on / wake-off captures.
                    FApp::SetFixedDeltaTime(1./(FParse::Param(FCommandLine::Get(),TEXT("Alpin60"))?60.:30.));
                    FApp::SetUseFixedTimeStep(true);
                    double BestGap=1.e6;
                    int32 Pass=0;
                    for(int32 N=0;N<alpin::GateCount;++N){
                        const auto G=alpin::gate(N);
                        for(int32 K=180;K+160<int32(Previous.size());++K){
                            const auto& R=Previous[K];
                            if(R.x<G.x || Previous[K-1].x>=G.x || !R.grounded || R.measuredSpeed()<27.)continue;
                            const double Side=R.y<G.y?-1.:1.;
                            const double Gap=G.half-std::abs(R.y-G.y);
                            if(Gap<.3 || Gap>=BestGap)continue;
                            BestGap=Gap;Pass=K;
                            GateViewPoint=FVector(G.x,G.y+Side*G.half,Side);
                        }
                    }
                    if(Pass){
                        ReplayFrame=Pass-160;
                        if(FParse::Param(FCommandLine::Get(),TEXT("GateClosePass"))){
                            // Offset the private replay copy only. Preserve ski clearance over banked snow.
                            ReferenceReplay=false;
                            const double TargetGap=FParse::Param(FCommandLine::Get(),TEXT("GateOuterTest"))?-1.48:
                                FParse::Param(FCommandLine::Get(),TEXT("GateContactTest"))?.08:.90;
                            const double Offset=GateViewPoint.Z*(BestGap-TargetGap);
                            for(auto& R:Previous){
                                const double OldH=alpin::height(R.x,R.y);
                                R.y+=Offset;
                                R.z+=alpin::height(R.x,R.y)-OldH;
                            }
                            BestGap=TargetGap;
                        }
                        UE_LOG(LogTemp,Display,TEXT("GATE_CAM pass=%d gap=%.3f speed=%.2f"),Pass,BestGap,Previous[Pass].measuredSpeed());
                    }
                }
                return;
            }
            PlaceRacer(0,&Result);
            if(alpin::Practice){
                int32 Jumps=0;
                FSkiChecks SkiChecks;
                for(int32 I=1;I<int32(ReferenceFrames.size());++I){
                    const auto& Frame=ReferenceFrames[I];
                    const bool Transition=Frame.grounded!=ReferenceFrames[I-1].grounded;
                    if(Transition || I%12==0){
                        PlaceRacer(0,&Frame);
                        SkiChecks.Sample(Athlete,Frame,RaceSkis[0],RaceSkis[1]);
                        if(Transition && !Frame.grounded)++Jumps;
                    }
                }
                if(!SkiChecks.Valid()||ReferenceFrames.empty()||Jumps!=Result.flights||alpin::millis(ReferenceFrames.back())!=alpin::millis(Result)){
                    FPlatformMisc::RequestExit(false);return;
                }
                UE_LOG(LogTemp,Display,TEXT("ALPIN_PREVIEW_OK frames=%d flights=%d"),int32(ReferenceFrames.size()),Jumps);
            }
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SMOKE_OK gates=%d ms=%d course=%s"),Result.next,alpin::millis(Result),UTF8_TO_TCHAR(alpin::Practice?alpin::Practice->key:alpin::Course));
        }
        FPlatformMisc::RequestExit(false);
    }
}
UMaterialInterface* AAlpinRacer::ColorMaterial(FColor Color){
    if(auto* Found=Paint.Find(Color))return Found->Get();
    auto* Dyn=UMaterialInstanceDynamic::Create(BaseMaterial,this);
    if(!Dyn)return BaseMaterial;
    Dyn->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(Color));
    Paint.Add(Color,Dyn);
    return Dyn;
}
void AAlpinRacer::LoadBest(){
    Best.clear();
    FString File;
    if(FFileHelper::LoadFileToString(File,*RecordFile(Daily))&&File.Len()<=alpin::MaxTape){
        alpin::State Final;
        if(!alpin::replay(TCHAR_TO_UTF8(*File),Final,&Best,Driver)||(Daily&&!Final.daily()))Best.clear();
        else UE_LOG(LogTemp,Display,TEXT("ALPIN_BEST_LOAD gates=%d ms=%d"),Final.next,alpin::millis(Final));
    }
}
void AAlpinRacer::ResetRun(){
    ++EventSerial;CupTicket.Empty();MarkedBytes=PendingMarks=0;Submitting=QueueSubmit=false;
    TimedControls.sync();LastRaceFrame=0;
    Live=alpin::State(Selection);Shown=Live;Tape=alpin::header(Selection,Driver);
    Carry=0;Countdown=0;StickX=0;StickY=0;
    Mode=Phase::Ready;HasRecord=false;Message.Empty();BoardVisible=false;
    ReplayPaused=false;ReferenceReplay=false;Slow=false;RadioSplit=0;ReplayTurn={};
    if(Shot==3)Shot=0;
    LiveTrail.clear();LiveTrail.push_back(Live);
    PlaceRacer(0,&Live);PlaceRacer(1,nullptr);
}
void AAlpinRacer::FinishRace(){
    Mode=Phase::Result;
    alpin::State Check;
    HasRecord=false;
    Analysis={};
    if(Live.done&&Driver){Check=Live;Previous=LiveTrail;}
    if(Live.done&&!Driver&&(!alpin::replay(Tape,Check,&Previous)||
       Check.time!=Live.time||Check.tick!=Live.tick||Check.y!=Live.y)){
        Previous.clear();
        Tape.clear();
        Message=TEXT("Zeit nicht bestätigt · Wiederholung weicht ab");
        return;
    }
    if(Live.done){
        if(!Driver && TV && Shot==0 && Athlete && Athlete->GetBoneIndex(TEXT("kfr_c"))!=INDEX_NONE)
            Shot=3;
        // Preserve the actual opponent even when this run replaces the PB.
        ReviewRival=Online.empty()?Best:Online;
        ReviewName=Online.empty()?TEXT("BESTZEIT"):CupGhostName.IsEmpty()?FString(TEXT("REFERENZ")):CupGhostName;
        Analysis=alpin::review(Previous,ReviewRival);
        HasRecord=Best.empty()||alpin::millis(Check)<alpin::millis(Best.back());
        if(HasRecord){
            Best=Previous;
            if(!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Tape.c_str()),*RecordFile(Daily),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                Message=TEXT("Bestzeit nur im Arbeitsspeicher");
        }
    }
}
void AAlpinRacer::Tick(float DeltaSeconds){
    Super::Tick(DeltaSeconds);
    auto* PC=Cast<APlayerController>(GetController());if(!PC)return;
#if !UE_BUILD_SHIPPING
    // Include the normal start-house cues when recording an automated demo.
    if(Mode==Phase::Replay && ReferenceReplay && Countdown>0){
        Mode=Phase::Ready;
        UpdateRaceAudio();
        Mode=Phase::Replay;
        Countdown=FMath::Max(0.,Countdown-DeltaSeconds);
        return;
    }
#endif
    if(Studio&&Mode==Phase::Ready&&Countdown==0.&&EditRider(PC))return;
    const bool TimedRaceInput=RaceInputProcessor.IsValid();
    const auto Hit=[PC](FKey Key){return PC->WasInputKeyJustPressed(Key);};
    const auto Held=[PC](FKey Key){return PC->IsInputKeyDown(Key);};
    if(Hit(EKeys::R)||Hit(EKeys::Gamepad_FaceButton_Right)){ResetRun();Countdown=.8;}
    if(Hit(EKeys::G))ShowGhost=!ShowGhost;
    if(Hit(EKeys::B))ShowGround=!ShowGround;
    if(Hit(EKeys::C)){
        Shot=(Shot+1)%5;
        const bool FinishView=Mode==Phase::Result && Live.done && !Driver && Athlete &&
            Athlete->GetBoneIndex(TEXT("kfr_c"))!=INDEX_NONE;
        if(Shot==3&&Mode!=Phase::Replay&&!FinishView)Shot=4;
        NearCam=Shot==1;
    }
    if(Hit(EKeys::H))TV=!TV;
    if(Hit(EKeys::F8)){ClassicTV=!ClassicTV;TV=true;}
    if(Hit(EKeys::I))Lines=!Lines;
    if(Hit(EKeys::M))Radio=!Radio;
    if(alpin::Practice&&!Driver&&!alpin::Original&&Hit(EKeys::F10)){
        TechniqueFeedbackEnabled=!TechniqueFeedbackEnabled;
        Message=TechniqueFeedbackEnabled?TEXT("Fahrfeedback an"):TEXT("Fahrfeedback aus");
    }
    if(Hit(EKeys::Y)&&Mode==Phase::Replay)Slow=!Slow;
    if(Hit(EKeys::P)){
        if(Mode==Phase::Paused)Mode=Phase::Running;
        else if(Mode==Phase::Running)Mode=Phase::Paused;
        else if(Mode==Phase::Replay){
            if(ReplayPaused&&Shown.done&&(!alpin::stelvio::canCoast(Shown)||RunoutFrame>=alpin::stelvio::RunoutTicks)){ReplayFrame=0;RunoutFrame=0;Carry=0;}
            ReplayPaused=!ReplayPaused;
        }
    }
    if(alpin::Practice&&Hit(EKeys::Tab)){
        CupGhostName.Empty();
        if(Online.empty()||Best.empty()){
            if(!ReferenceFrames.empty()){
                Online=ReferenceFrames;
                Message=TEXT("Referenzgeist aktiv");
            }
            else {Online.clear();Message=TEXT("Referenzlauf fehlt");}
        }else if(!Best.empty()){Online.clear();Message=TEXT("Eigener Bestlauf aktiv");}
        else Message=TEXT("Zuerst einen eigenen Lauf beenden");
    }
    if(!alpin::Practice&&Hit(EKeys::Tab)&&(Mode==Phase::Ready||Mode==Phase::Result)){
        CupGhostName.Empty();Daily=!Daily;BoardVisible=false;Online.clear();Message.Empty();
        if(Daily)Selection={};
        LoadBest();
        ResetRun();
    }
    if(Hit(EKeys::K)&&Mode==Phase::Ready&&!Countdown){
        if(!Daily){
            Selection.ski=(Selection.ski+1)%(HasCustom?6:5);
            if(Selection.ski==5)Selection.custom=CustomSki;
            if(Selection.ski==4)Selection.weather=3;
            else if(Selection.weather==3)Selection.weather=0;
            ResetRun();
        }
        else Message=TEXT("TAB für offene Klasse, K für Skiwahl");
    }
    if(!Daily&&Hit(EKeys::N)&&Mode==Phase::Ready&&!Countdown){
        Selection.weather=(Selection.weather+1)%4;
        ResetRun();
    }
    if(Hit(EKeys::L)){if(BoardVisible)BoardVisible=false;else Cup(TEXT("board"));}
    if(Hit(EKeys::O))Cup(TEXT("ghost"));
    if(Hit(EKeys::F6))Cup(TEXT("ghost/me"));
    if(Hit(EKeys::U)&&Mode==Phase::Result)Cup(TEXT("run"));
    const bool ModernReview=!Driver&&!alpin::Original;
    const bool Inspect=Hit(EKeys::F)&&ModernReview&&Mode==Phase::Replay;
    const bool Review=Hit(EKeys::F)&&!Inspect&&Analysis.sector>=0&&!Previous.empty();
    const bool Demo=alpin::Practice && (Hit(EKeys::T)||(Hit(EKeys::V)&&Previous.empty()));
    if((Hit(EKeys::V)||Review||Demo)&&Mode!=Phase::Running&&Mode!=Phase::Paused){
        if(Demo? !ReferenceFrames.empty():!Previous.empty()){
            Mode=Phase::Replay;ReferenceReplay=Demo;ReplayPaused=false;Slow=false;
            if(TV){Shot=3;NearCam=false;}
            ReplayFrame=Review&&!Demo?Analysis.seekFrame:0;Carry=0;BoardVisible=false;Countdown=0;
            ReplayTurn=ModernReview&&Review&&!Demo?Analysis:alpin::SectorReview{};
            Message=!ModernReview&&Review&&!Demo?FString::Printf(TEXT("Abschnitt %d   ·   +%.3f s"),Analysis.sector+1,Analysis.loss):FString();
        }else if(Demo)Message=TEXT("Referenzlauf fehlt");
    }
    const auto& FramesToPlay=ReferenceReplay?ReferenceFrames:Previous;
    if(ModernReview&&Mode==Phase::Replay){
        const int Move=int(Hit(EKeys::PageDown))-int(Hit(EKeys::PageUp));
        if(Inspect&&ReplayTurn.sector>=0)ReplayTurn={};
        else if(Inspect||Move){
            FString Name;
            const auto& Competitor=TVOpponent(Name);
            const int At=ReplayTurn.sector<0?Shown.next:ReplayTurn.sector;
            ReplayTurn=alpin::reviewSection(FramesToPlay,Competitor,FMath::Clamp(At+Move,0,alpin::GateCount));
            if(ReplayTurn.sector>=0){
                Message.Empty();BoardVisible=false;
                if(Move){ReplayFrame=ReplayTurn.seekFrame;Carry=0;}
            }else Message=TEXT("Für den Vergleich fehlt ein zweiter Lauf");
        }
    }
    if(Mode==Phase::Replay&&Hit(EKeys::J)){
        ReplayTurn={};
        int32 I=ReplayFrame+1;
        const int32 Count=int32(FramesToPlay.size());
        while(I<Count&&!FramesToPlay[I].grounded)++I;
        while(I<Count){
            while(I<Count&&FramesToPlay[I].grounded)++I;
            int32 End=I;
            while(End<Count&&!FramesToPlay[End].grounded&&FramesToPlay[End].body.flightLength<10.f)++End;
            if(End<Count&&!FramesToPlay[End].grounded)break;
            I=End;
        }
        if(I<Count){ReplayFrame=I;Carry=0;Message.Empty();}
        else Message=TEXT("Kein weiterer Sprung");
    }
    if((Hit(EKeys::Enter)||Hit(EKeys::Gamepad_FaceButton_Bottom))&&(Mode==Phase::Ready||Mode==Phase::Result||Mode==Phase::Replay)){
        ResetRun();Countdown=2.5;
    }
    int32 Steps=0;
    const bool ModernLive=!Driver&&(Mode==Phase::Running||(Mode==Phase::Ready&&Countdown>0));
    const double FrameEnd=FPlatformTime::ToSeconds64(FPlatformTime::Cycles64());
    if(!ModernLive){
        LastRaceFrame=0;
        TimedControls.sync(); // discard paused transitions, preserve held inputs
    }
    if(ModernLive&&!CaptureRun){
        const double Elapsed=TimedRaceInput&&LastRaceFrame>0?FrameEnd-LastRaceFrame:double(DeltaSeconds);
        LastRaceFrame=FrameEnd;
        Steps=alpin::raceSteps(Elapsed,Countdown,Carry);
        if(Countdown==0.&&Mode==Phase::Ready){Mode=Phase::Running;Cup(TEXT("start"));}
    }else if(Countdown>0&&Mode==Phase::Ready){
        Countdown-=DeltaSeconds;
        if(Countdown<=0){Countdown=0;Mode=Phase::Running;}
    }
    const bool Tuck=Held(EKeys::Up)||Held(EKeys::W);
    const bool Brake=Held(EKeys::Down)||Held(EKeys::S);
    const float LeftTrigger=PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
    const float RightTrigger=PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis);
    const float PadY=PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    alpin::sc::Control Input;
    if(!Driver&&!TimedRaceInput){
        Input=alpin::raceControl(
            Held(EKeys::Left)||Held(EKeys::A),Held(EKeys::Right)||Held(EKeys::D),
            Tuck,Brake,Held(EKeys::SpaceBar)||Held(EKeys::Gamepad_FaceButton_Left),
            PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),PadY,RightTrigger,LeftTrigger);
    }else if(Driver){
        // Keep the original axis sampling and digital steering priority.
        auto Axis=[](float AxisValue,float& Last){
            AxisValue=FMath::Clamp(AxisValue,-1.f,1.f);
            if(!AxisValue||FMath::Abs(double(AxisValue-Last))>=.05)Last=AxisValue;
            return Last;
        };
        if(Held(EKeys::Left)||Held(EKeys::A))Input.digital=-1.f;
        else if(Held(EKeys::Right)||Held(EKeys::D))Input.digital=1.f;
        else Input.analog=Axis(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),StickX);
        const float Posture=alpin::raceThrottle(Tuck,Brake,PadY,
            RightTrigger>.05f?RightTrigger:0.f,LeftTrigger>.05f?LeftTrigger:0.f);
        Input.throttle=FMath::Abs(Posture)==1.f?Posture:Axis(Posture,StickY);
        Input.press=Held(EKeys::SpaceBar)||Held(EKeys::Gamepad_FaceButton_Left);
    }
    if(Mode!=Phase::Replay||ReplayFrame+1<int32(FramesToPlay.size()))RunoutFrame=0;
    if(!CaptureRun&&(Mode==Phase::Running||(Mode==Phase::Replay&&!ReplayPaused))){
        if(!ModernLive){
            Carry+=FMath::Min(.25f,DeltaSeconds)*((Mode==Phase::Replay&&Slow)?.25:1.);
            while(Carry>=alpin::Dt){Carry-=alpin::Dt;++Steps;}
        }
        for(int32 I=0;I<Steps;++I){
            if(Mode==Phase::Replay){
                if(ReplayFrame+1>=int32(FramesToPlay.size())){
                    if(alpin::stelvio::canCoast(FramesToPlay.back())){
                        if(RunoutFrame<alpin::stelvio::RunoutTicks){++RunoutFrame;continue;}
                        ReplayPaused=true;Carry=0;break;
                    }
                    if(TV){ReplayPaused=true;Carry=0;}
                    else {Mode=Live.done?Phase::Result:Phase::Ready;ReferenceReplay=false;}
                    Message.Empty();break;
                }
                ++ReplayFrame;
            }else{
                if(TimedRaceInput)Input=TimedControls.sampleThrough(alpin::stepBoundary(FrameEnd,Carry,Steps,I));
                alpin::record(Tape,Input);alpin::step(Live,Input,Driver);
                if(Driver&&(Live.crashed||Live.done)&&!CaptureLegacyFall(Live))Live.dnf=true;
                if(!Driver&&!Live.dnf&&(Live.done||Live.tick%1500==0))Cup(TEXT("mark"));
                LiveTrail.push_back(Live);
                // Keep all 100 Hz samples for split crossings and TV replay.
                if(Live.done||Live.dnf){FinishRace();break;}
            }
        }
    }
#if WITH_EDITOR
    FAlpineLightStudy* Study=nullptr;
    if(CaptureRun&&ReferenceReplay&&alpin::Practice&&!alpin::Original&&!RacingMode::Legacy()&&
       FParse::Param(FCommandLine::Get(),TEXT("AlpinLightStudy"))){
        static FAlpineLightStudy Session(FramesToPlay);
        Study=&Session;
        if(!Study->Seek(ReplayFrame)){
            if(!FScreenshotRequest::IsScreenshotRequested())FPlatformMisc::RequestExit(false);
            return;
        }
        const int32 LastFrame=int32(FramesToPlay.size())-1;
        RunoutFrame=FMath::Max(0,ReplayFrame-LastFrame);
        ReplayFrame=FMath::Min(ReplayFrame,LastFrame);
    }
#endif
    ResultSeconds=Mode==Phase::Result?ResultSeconds+DeltaSeconds:0.;
    Shown=Mode==Phase::Replay?FramesToPlay[ReplayFrame]:Live;
    if((Mode==Phase::Result||Mode==Phase::Replay)&&alpin::stelvio::canCoast(Shown))
        Shown=alpin::stelvio::runout(Shown,Mode==Phase::Replay?RunoutFrame*alpin::Dt:ResultSeconds);
    if(!StelvioChairLines.IsEmpty()){
        double LiftTime=Mode==Phase::Result?Live.time+ResultSeconds:Shown.time;
        if(Mode==Phase::Replay)LiftTime+=RunoutFrame*alpin::Dt;
        for(const auto& Line : StelvioChairLines)Line->SetSimulationSeconds(LiftTime);
    }
    if(Mode==Phase::Replay&&ReferenceReplay&&TV&&Best.empty()&&!Simulated)PrepareDuel();
    UpdateRaceAudio();
    TeamRadio();
    PlaceRacer(0,&Shown);
    const auto& Ghost=Online.empty()?Best:Online;
    const bool Compare=ShowGhost&&(Mode==Phase::Running||Mode==Phase::Paused)&&Shown.tick<int32(Ghost.size())&&
        (std::abs(Ghost[Shown.tick].y-Shown.y)+std::abs(Ghost[Shown.tick].x-Shown.x)>.55);
    PlaceRacer(1,Compare?&Ghost[Shown.tick]:nullptr);
    const double X=Shown.x,Y=Shown.y;
    const bool Alpine=RacingMode::SourceOnly()&&!alpin::Original;
    const double Back=Alpine?(NearCam?3.88:5.15):(NearCam?3.4:5.7);
    const double Forward=alpin::Original?std::cos(Shown.yaw):1.;
    const double CamX=X-Back*Forward,CamY=Y-Back*std::sin(Shown.yaw)*(alpin::Original?1.:.77);
    double CamZ=FMath::Max(Shown.z+2.35,alpin::height(CamX,CamY)+(NearCam?1.36:2.08));
    if(Alpine)CamZ=FMath::Max(Shown.z+1.79,alpin::height(CamX,CamY)+(NearCam?1.24:1.61));
    // Phase 4 Camera Feel: deterministic subtle carving roll + icy high-speed micro-tremor + landing dip
    const double SpeedKmh=Shown.measuredSpeed()*3.6;
    const double ChatterFac=Shown.grounded?alpin::clamp((SpeedKmh-92.)/50.,0.,1.):0.;
    const double ImpactDip=Shown.grounded?-0.08*alpin::clamp(Shown.impact*2.2,0.,1.):0.;
    const double MicroZ=0.011*ChatterFac*std::sin(Shown.x*5.2)+ImpactDip;
    CamZ+=MicroZ;
    const FVector Cam(CamX*100,CamY*100,CamZ*100);
    const double LookX=X+7*Forward,LookY=Y+std::sin(Shown.yaw)*(alpin::Original?7.:6.5);
    const double Surface=alpin::height(LookX,LookY);
    const double LookZ=alpin::Original&&Surface< -90000.?Shown.z:Surface;
    const FVector Aim(LookX*100,LookY*100,100*(LookZ+(Alpine?(NearCam?1.96:2.17):1.12)+Shown.clearance()*.59));
    FRotator CamRot=(Aim-Cam).Rotation();
    const double CarveRoll=alpin::clamp(Shown.steer*3.6,-3.8,3.8)*(Shown.grounded?1.:0.35);
    const double MicroRoll=0.18*ChatterFac*std::cos(Shown.x*7.1);
    CamRot.Roll+=float(CarveRoll+MicroRoll);
    Camera->SetWorldLocationAndRotation(Cam,CamRot);
    const float SpeedBoost=FMath::Clamp(float((SpeedKmh-105.)/45.),0.f,1.f)*2.8f;
    Camera->SetFieldOfView((Alpine?(NearCam?72.f:77.f):(NearCam?76.f:84.f))+float(Shown.speed)*.27f+SpeedBoost);
    if(Shot==3 && (Mode==Phase::Replay||Mode==Phase::Result) && alpin::stelvio::canCoast(Shown)){
        const FVector Eye(alpin::Finish+80.,alpin::center(alpin::Finish)-21.,
            alpin::height(alpin::Finish,alpin::center(alpin::Finish))+11.5);
        const FVector Focus(Shown.x,Shown.y,Shown.z+.9);
        Camera->SetWorldLocationAndRotation(Eye*100.,(Focus-Eye).Rotation());
        Camera->SetFieldOfView(46.f);
    }else if(Shot==3 && Mode==Phase::Result && Shown.done && !Driver && Athlete){
        // Front three-quarter TV shot. Keep the lower third clear for the clock.
        const FVector Head=Athlete->GetSocketLocation(TEXT("hls_1_c"));
        const FVector Fwd(std::cos(Shown.yaw),std::sin(Shown.yaw),0.);
        const FVector Side(-Fwd.Y,Fwd.X,0.);
        const FVector Focus=Head+Fwd*7.-FVector::UpVector*4.;
        const FVector Eye=Focus+Fwd*171.+Side*55.+FVector::UpVector*18.;
        Camera->SetWorldLocationAndRotation(Eye,(Focus-Eye).Rotation());
        Camera->SetFieldOfView(39.f);
    }else if(Shot>=2)TVCamera();
    if(CaptureRun){
        // Optional fixed camera for repeatable comparisons with a broadcast.
        // X is a station in metres, Y a centreline offset, Z above local snow.
        if(FParse::Param(FCommandLine::Get(),TEXT("AlpinReferenceView"))){
            float Station=0,Offset=0,Height=2,Pitch=-20,Yaw=0,Fov=64;
            FParse::Value(FCommandLine::Get(),TEXT("RefStation="),Station);
            FParse::Value(FCommandLine::Get(),TEXT("RefOffset="),Offset);
            FParse::Value(FCommandLine::Get(),TEXT("RefHeight="),Height);
            FParse::Value(FCommandLine::Get(),TEXT("RefPitch="),Pitch);
            FParse::Value(FCommandLine::Get(),TEXT("RefYaw="),Yaw);
            FParse::Value(FCommandLine::Get(),TEXT("RefFov="),Fov);
            const double LateralPosition=alpin::center(Station)+Offset;
            const FVector ReferenceEye(Station,LateralPosition,alpin::height(Station,LateralPosition)+Height);
            Camera->SetWorldLocationAndRotation(ReferenceEye*100.,FRotator(Pitch,Yaw,0.));
            Camera->SetFieldOfView(FMath::Clamp(Fov,5.f,120.f));
        }
        static const bool InspectBindings=FParse::Param(FCommandLine::Get(),TEXT("AlpinSkiCam"));
        if(InspectBindings && RaceSkis.Num()>=2){
            const auto SkiFrame=RaceSkis[0]->GetComponentTransform();
            const auto Centre=(RaceSkis[0]->GetComponentLocation()+RaceSkis[1]->GetComponentLocation())*.5;
            const auto Front=SkiFrame.GetUnitAxis(EAxis::Y);
            const auto Lateral=FVector(-std::sin(Shown.yaw),std::cos(Shown.yaw),0);
            const auto Normal=FVector::CrossProduct(Front,Lateral).GetSafeNormal();
            const auto Focus=Centre+Front*12.+Normal*16.;
            const auto Eye=Centre-Front*127.-Lateral*162.+Normal*93.;
            Camera->SetWorldLocationAndRotation(Eye,(Focus-Eye).Rotation());
            Camera->SetFieldOfView(53.f);
        }
    }
    if(OriginalWorld)UpdateSC16World(DeltaSeconds);
    {
        const std::vector<alpin::State>* Hist=Mode==Phase::Replay?&FramesToPlay:&LiveTrail;
        const int32 HistIdx=Mode==Phase::Replay?ReplayFrame:int32(LiveTrail.size())-1;
        if(!RacingMode::Legacy())UpdateRiderFX(Shown,Hist,HistIdx);
    }
    if(CaptureRun && GateViewPoint.Z!=0.){
        const double GX=GateViewPoint.X,GY=GateViewPoint.Y,Side=GateViewPoint.Z;
        const double Slope=std::atan2(alpin::center(GX+6.)-alpin::center(GX-6.),12.);
        const FVector Along(std::cos(Slope),std::sin(Slope),0.);
        const FVector Out=Side*FVector(-Along.Y,Along.X,0.);
        const FVector Pole(GX*100.,GY*100.,alpin::height(GX,GY)*100.);
        const FVector Eye=Pole+Along*320.+Out*396.+FVector(0,0,168.);
        const FVector Focus=Pole+Out*20.+FVector(0,0,116.);
        Camera->SetWorldLocationAndRotation(Eye,(Focus-Eye).Rotation());
        Camera->SetFieldOfView(46.f);
    }
    if(CaptureRun){
        // A single screenshot remains the default. For animation checks, record
        // at 30 or 60 fps, stepping the 100 Hz replay independently of GPU time.
        static const int32 Count=[](){
            int32 N=1;
            FParse::Value(FCommandLine::Get(),TEXT("AlpinFrames="),N);
            return FMath::Clamp(N,1,600);
        }();
#if WITH_EDITOR
        // Cold DDC runs can still be building the tree distance fields and shaders.
        // Wait only in the deterministic recording mode, then warm up temporal AA.
        if(CaptureFrame==20)FAssetCompilingManager::Get().FinishAllCompilation();
        if(Study){++CaptureFrame;Study->Capture(Camera,Shown);return;}
#endif
        if(FScreenshotRequest::IsScreenshotRequested())return;
        ++CaptureFrame;
        static const int32 CaptureRate=FParse::Param(FCommandLine::Get(),TEXT("Alpin60"))?60:30;
        const int32 Frame=CaptureFrame-160;
        if(Frame>=0 && Frame<Count){
            const FString Key=alpin::Practice?UTF8_TO_TCHAR(alpin::Practice->key):TEXT("Sonnenjoch");
            int32 CrashEnd=0;
            const bool FallMovie=Count>1&&Driver&&FParse::Value(FCommandLine::Get(),TEXT("SC16FallFrame="),CrashEnd)&&CrashEnd>0;
            const FString File=(TV?FString(TEXT("TV-")):FString())+(FallMovie?FString::Printf(TEXT("%s-fall-%04d.png"),*Key,Frame):Count==1?FString::Printf(TEXT("%s-v2-%d.png"),*Key,ReplayFrame):
                GateViewPoint.Z!=0.?FString::Printf(TEXT("%s-gate-%04d.png"),*Key,Frame):FString::Printf(TEXT("%s-clip-%04d.png"),*Key,Frame));
            if(Frame==0 || Frame==Count-1){
                UE_LOG(LogTemp,Display,TEXT("ALPIN_CAPTURE %s speed=%.1f clearance=%.3f"),*File,Shown.measuredSpeed()*3.6,Shown.clearance());
            }
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Test")/File),!FallMovie,false);
            if(Frame+1<Count&&!FallMovie){
                const int32 Stride=(Frame+1)*alpin::Hz/CaptureRate-Frame*alpin::Hz/CaptureRate;
                ReplayFrame=FMath::Min(ReplayFrame+Stride,int32(FramesToPlay.size())-1);
            }
        }
        if(Frame>Count+14)FPlatformMisc::RequestExit(false);
    }
}
void AAlpinHUD::DrawHUD(){
    Super::DrawHUD();
    if(FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture"))&&
       (FParse::Param(FCommandLine::Get(),TEXT("AlpinReferenceView"))||
        FParse::Param(FCommandLine::Get(),TEXT("AlpinLightStudy"))))return;
    if(FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture")) && FParse::Param(FCommandLine::Get(),TEXT("GateCam")))return;
    if(!Canvas||!PlayerOwner)return;
    const auto* R=Cast<AAlpinRacer>(PlayerOwner->GetPawn());if(!R)return;
    if(R->Studio&&R->Studio->Open){DrawStudio(*R->Studio);return;}
    using P=AAlpinRacer::Phase;
    const auto& S=R->Shown;
    const float K=FMath::Min(Canvas->SizeX/1440.f,Canvas->SizeY/860.f);
    const float Width=Canvas->SizeX/K,Height=Canvas->SizeY/K;
    const FLinearColor Ink(.008f,.022f,.05f,.89f),Snow=FLinearColor::White,Cyan(.08f,.86f,.86f),Gold(1.f,.43f,.12f);
    auto Panel=[&](float X,float Y,float W,float H){DrawRect(Ink,K*X,K*Y,K*W,K*H);};
    auto Label=[&](const FString& Text,float X,float Y,float Size,FLinearColor Color){
        DrawText(Text,Color,X*K,Y*K,GEngine->GetLargeFont(),K*Size*1.35f,false);
    };

    const auto* Layout=alpin::Practice;
    const FString Heading=alpin::Original?TEXT("SC16    /    ")+OriginalName.ToUpper():Layout?FString(UTF8_TO_TCHAR(Layout->key)).ToUpper()+TEXT("    /    TRAINING"):
        TEXT("SONNENJOCH    /    ")+(R->Daily?FString(TEXT("TAGESCUP UTC")):FString(TEXT("OFFEN")));
    const FString Edition=RacingMode::Legacy()?TEXT("LEGACY"):TEXT("MODERN");
    const bool TVFinish=R->TV&&R->ClassicTV&&R->Mode==P::Result&&S.done&&!R->BoardVisible
        &&!RacingMode::Legacy()&&!alpin::Original;
    const bool Broadcast=TVFinish||(R->TV&&(R->Mode==P::Running||R->Mode==P::Replay));
    if(Broadcast)DrawBroadcast(*R,Heading);
    else {
        Panel(32,32,418,114);Panel(Width-362,32,330,114);
        Label(Heading,48,43,.86f,Cyan);
        Label(Edition,352,45,.68f,RacingMode::Legacy()?Gold:Cyan);
        Label(TimeText(S.total()),48,72,1.66f,Snow);
        if(S.resetIn>0)Label(FString::Printf(TEXT("Zurück in %.1f s"),S.resetIn),255,85,.82f,Gold);
        Label(FString::Printf(TEXT("%03d km/h"),int(S.measuredSpeed()*3.6)),Width-342,44,1.5f,Snow);
        Label(FString::Printf(TEXT("Tore %d/%d   ·   Fehler %d"),S.next,alpin::GateCount,S.misses),Width-342,98,.85f,Cyan);
    }
    if((R->Mode==P::Running||R->Mode==P::Replay)&&S.brakeHeld&&!S.crashed){
        const float X=Broadcast&&R->ClassicTV?Width-247:Width-560;
        const float Y=Broadcast&&R->ClassicTV?Height-182:44.f;
        Panel(X,Y,190,32);
        Label(TEXT("BREMSE"),X+10,Y+4,.72f,Gold);
        DrawRect(Gold,(X+100)*K,(Y+13)*K,float(80.*S.brake)*K,6*K);
    }
    if(R->ShowGround){
        const TCHAR* WeatherNames[]={TEXT("Sonne"),TEXT("Eis"),TEXT("Schnee"),TEXT("Blitzeis")};
        const int Stance=FMath::Clamp(S.body.stance,0,2);
        const FString Source=S.groundAlpha>=0.f?
            FString::Printf(TEXT("Karte %d / 255"),int32(S.groundAlpha*255.f)):FString(TEXT("Wetterwert"));
        const double Angle=FMath::RadiansToDegrees(std::acos(alpin::clamp(S.body.normal.y,-1.,1.)));
        Panel(Width-362,212,330,S.modern.initialized?238:116);
        Label(FString::Printf(TEXT("%s   ·   %s"),WeatherNames[S.weather],*Source),Width-342,223,.78f,Cyan);
        Label(FString::Printf(TEXT("Hang %.1f°    Griff %.3f"),Angle,S.modern.initialized?alpin::sc::ModernSki::blend(S.tuning.grip,S.modern.edgePosture(S.body)):S.tuning.grip[Stance]),Width-342,255,.77f,Snow);
        Label(!S.modern.initialized?FString::Printf(TEXT("Gleiten %.7f"),S.tuning.glide):
            S.grounded?FString::Printf(TEXT("Gleitverlust %.2f m/s²"),S.modern.glideDecel):
            FString::Printf(TEXT("Auftrieb %.0f N"),S.modern.aeroLift),Width-342,286,.77f,Snow);
        if(S.modern.initialized){
            const auto Slide=FMath::Abs(S.body.slip)*3.6;
            Label(S.grounded?FString::Printf(TEXT("Druck %.2f g    Drift %.1f km/h"),S.modern.pressure,Slide):
                FString::Printf(TEXT("Flug %.2f s    Höhe %.2f m"),S.air,S.clearance()),Width-342,317,.76f,Cyan);
            Label(FString::Printf(TEXT("Hocke %.0f %%    Luft %.0f N"),100.*S.tuck,S.modern.airDrag),
                Width-342,348,.76f,Snow);
            const auto& Ski=S.modern;
            const FString Technique=!S.grounded?FString::Printf(TEXT("Sprung abgefedert  %.0f %%"),100.*Ski.flexion):
                Ski.holdTicks>=100?FString(TEXT("Sprungtaste lösen")):
                Ski.holdTicks?FString::Printf(TEXT("Sprung %.2f s    %s"),S.body.pressTime,
                    S.body.pressing?TEXT("abgefedert"):Ski.holdTicks>=70?TEXT("bereit"):TEXT("halten")):
                FString::Printf(TEXT("Kante %.0f %%"),100.*Ski.edgeUse);
            Label(Technique,Width-342,379,.75f,S.grounded&&(Ski.holdTicks>=100||Slide>1.)?Gold:Cyan);
            Label(FString::Printf(TEXT("Beine %.0f %%   ·   F10 Feedback %s"),100.*Ski.legExtension,
                R->TechniqueFeedbackEnabled?TEXT("an"):TEXT("aus")),Width-342,411,.67f,Cyan);
        }
    }
    if(R->Mode==P::Running||R->Mode==P::Replay){
        if(S.crashed || ((!Broadcast||!R->ClassicTV||S.lastMiss) && S.lastGateTick>=0 && S.tick-S.lastGateTick<(S.lastMiss?100:55))){
            Panel(Width-362,153,330,49);
            const FString Hint=S.crashed?FString(TEXT("Sturz")):S.lastMiss?
                FString::Printf(TEXT("Tor %d  ·  %s"),S.next+1,S.lastGateOffset<0?TEXT("zu weit links"):TEXT("zu weit rechts")):
                FString::Printf(TEXT("Tor %d  ·  sauber"),S.next);
            Label(Hint,Width-342,162,.87f,S.lastMiss?Gold:Cyan);
        }
    }
    if(!Broadcast&&R->Mode==P::Running){
        const auto& Ghost=R->Online.empty()?R->Best:R->Online;
        if(!Ghost.empty()){
            const auto Match=alpin::tv::sample(Ghost,S.distance());
            if(Match.index>=0){
                const double Delta=S.total()-Match.time;
                Panel(Width*.5f-112,32,224,64);
                Label(FString::Printf(TEXT("%+.3f s"),Delta),Width*.5f-87,44,1.23f,Delta<=0?Cyan:Gold);
            }
        }
    }
    if(!Broadcast){
        DrawRect(Ink,32*K,(Height-83)*K,(Width-64)*K,5*K);
        DrawRect(Cyan,32*K,(Height-83)*K,(Width-64)*K*float(alpin::Original?alpin::clamp((S.station-alpin::Original->start)/Layout->length,0.,1.):alpin::clamp(S.x/alpin::Finish,0.,1.)),5*K);
        Panel(32,Height-68,Width-64,45);
        Label(R->Mode==P::Replay?TEXT("P  Pause / Weiter       J  Nächster Sprung       C  Kamera       V  Wiederholung       H  TV       Enter  Selbst fahren"):
            TEXT("A/D  Lenken   W  Hocke   S / ↓  Bremsen   Leertaste  Sprung drücken   C  Kamera   G  Geist   P  Pause   R  Reset   H  TV   F8  TV-Stil   M  Funk   F10  Haptik/Ton"),47,Height-60,.83f,Snow);
        const bool Braking=alpin::stelvio::canCoast(S)&&R->ResultSeconds<alpin::stelvio::RunoutTicks*alpin::Dt;
        if(R->Mode==P::Ready||(R->Mode==P::Result&&!Braking)||R->Mode==P::Paused){
            Panel(32,Height-362,676,253);
            const bool LegacyError=R->Driver&&S.dnf&&S.tick<alpin::MaxSteps;
            const FString Title=R->Mode==P::Paused?TEXT("PAUSE"):R->Mode==P::Ready?TEXT("ALPIN  /  RACING"):
                LegacyError?TEXT("SC16 UNTERBROCHEN"):S.dnf?TEXT("ZEITLIMIT"):R->HasRecord?TEXT("NEUE BESTZEIT"):TEXT("ZIEL");
            Label(Title,56,Height-345,1.56f,Snow);
            if(R->Studio&&R->Mode==P::Ready&&R->Countdown==0.)
                Label(TEXT("X   Fahrer-Editor"),474,Height-337,.90f,Cyan);
            Label(LegacyError?TEXT("Legacy erneut öffnen"):R->Mode==P::Paused?TEXT("P   Weiter"):R->Countdown>0?FString::Printf(TEXT("Start in %.1f"),R->Countdown):FString(TEXT("ENTER   Rennen starten")),56,Height-286,1.18f,Cyan);
            if(R->Mode==P::Result&&R->Analysis.sector>=0){
                Label(FString::Printf(TEXT("F   Zeitverlust ansehen   ·   Abschnitt %d   +%.3f s"),R->Analysis.sector+1,R->Analysis.loss),56,Height-239,.9f,Snow);
            }else if(alpin::Original){
                Label(FString::Printf(TEXT("SC16   ·   %d Tore   ·   %d Zwischenzeiten"),Layout->gates,int32(alpin::Original->splits.size())-1),56,Height-239,.92f,Snow);
            }else if(Layout){
                Label(FString::Printf(TEXT("%.0f m   ·   %d Tore   ·   Vorbild %s   %s"),Layout->length,Layout->gates,UTF8_TO_TCHAR(Layout->date),*TimeText(Layout->winner)),56,Height-239,.92f,Snow);
            }else Label(R->Best.empty()?TEXT("1.440 m   ·   20 Tore   ·   3 Sprungkuppen"):FString::Printf(TEXT("Bestzeit   %s    ·    %d Sprünge"),*TimeText(R->Best.back().total()),S.jumps),56,Height-239,.92f,Snow);
            Label(Layout?(R->Driver?TEXT("T  Testfahrt   TAB  Geist   K  Ski   N  Wetter   B  Boden"):TEXT("T  Demo   TAB  Geist   K  Ski   N  Wetter   L  Cup   O  WR")):
                R->Daily?TEXT("TAB  Offene Klasse     L  Rangliste     O  Cup-Geist"):TEXT("TAB  Tagescup    K  Ski    N  Wetter    L  Rangliste    O  Geist"),56,Height-198,.86f,Snow);
            const TCHAR* Names[]={TEXT("Allround"),TEXT("Einsteiger"),TEXT("Classic"),TEXT("Extreme"),TEXT("Eis-Ski"),TEXT("Eigener Ski")};
            const TCHAR* Conditions[]={TEXT("Sonne"),TEXT("Eis"),TEXT("Schnee"),TEXT("Blitzeis")};
            const auto Values=S.values();
            const FString SkiText=FString::Printf(TEXT("%s   %d / %d / %d   ·   %s   ·   Drehen / Kanten / Gleiten"),
                Names[S.ski],Values.turn,Values.edge,Values.glide,Conditions[S.weather]);
            Label(!R->Driver&&R->Mode==P::Result&&S.done?FString(TEXT("U   Lauf einreichen     L   Cup     V   Wiederholung")):SkiText,56,Height-155,.80f,Gold);
        }
        if(R->Mode==P::Replay){
            Panel(Width*.5f-146,32,292,76);
            Label(R->ReplayPaused?TEXT("PAUSE"):R->ReferenceReplay?(RacingMode::Legacy()?TEXT("SC16 TESTFAHRT"):TEXT("TESTFAHRT")):TEXT("WIEDERHOLUNG"),Width*.5f-125,40,1.02f,Cyan);
            Label(S.grounded?FString::Printf(TEXT("Sprünge   %d"),S.jumps):
                FString::Printf(TEXT("Flug   %.2f s    %.2f m"),S.air,S.clearance()),Width*.5f-125,74,.81f,Snow);
        }
    }
    if(!TVFinish&&R->TV&&R->Mode==P::Result&&S.done&&!R->BoardVisible)DrawBroadcast(*R,Heading);
    if(alpin::isStelvio()&&(R->Mode==P::Ready||R->Mode==P::Paused)&&!R->BoardVisible){
        Panel(32,Height-402,676,34);
        Label(TEXT("Kartendaten © OpenStreetMap-Mitwirkende   ·   openstreetmap.org/copyright"),48,Height-397,.65f,Snow);
    }
    if(R->Mode==P::Replay&&R->ReplayTurn.sector>=0&&!R->BoardVisible){
        const auto& A=R->ReplayTurn;
        const auto Point=[](int Index){
            return Index==alpin::GateCount?FString(TEXT("Ziel")):FString::Printf(TEXT("Tor %02d"),Index+1);
        };
        const float Top=Height*.365f;
        FString RivalName;
        R->TVOpponent(RivalName);
        Panel(32,Top,465,170);
        Label(FString::Printf(TEXT("KURVENVERGLEICH    /    %s"),*RivalName.Left(18)),48,Top+10,.71f,Cyan);
        auto Row=[&](int At,double Delta,double Speed,double OtherSpeed,float Y){
            Label(Point(At),48,Y,.79f,Snow);
            Label(FString::Printf(TEXT("%+.3f s"),Delta),142,Y,.79f,Delta>0?Gold:Cyan);
            Label(FString::Printf(TEXT("%.1f km/h   (%+.1f)"),Speed*3.6,(Speed-OtherSpeed)*3.6),264,Y,.74f,Snow);
        };
        Row(A.sector,A.loss,A.gateSpeed,A.rivalGateSpeed,Top+43);
        if(A.sector!=A.through)Row(A.through,A.throughLoss,A.exitSpeed,A.rivalExitSpeed,Top+75);
        Label(A.reset?FString(TEXT("Abschnitt mit Torfehler oder Sturz")):
            FString::Printf(TEXT("Zeit ab %s   ·   Tempo und Differenz"),A.sector?*Point(A.sector-1):TEXT("Start")),48,Top+108,.62f,Snow);
        Label(TEXT("Bild ↑ / ↓   Tor wechseln      F   Ausblenden"),48,Top+136,.65f,Cyan);
    }
    if(!R->Message.IsEmpty()){Panel(32,160,590,44);Label(R->Message,46,168,.85f,Snow);}
    if(R->BoardVisible){
        TArray<FString> Lines;R->Board.ParseIntoArrayLines(Lines);
        Panel(Width-405,215,373,80+25*Lines.Num());Label(R->Daily?TEXT("TAGESCUP   /   TOP 20"):TEXT("WELTCUP   /   TOP 20"),Width-388,228,1.f,Cyan);
        if(Lines.Num()<=1)Label(TEXT("Noch keine Zeiten"),Width-388,291,.84f,Snow);
        for(int32 I=0;I<Lines.Num();++I)Label(Lines[I].Left(44),Width-388,266+25*I,.76f,I==0?Cyan:I==1?Gold:Snow);
    }
}
