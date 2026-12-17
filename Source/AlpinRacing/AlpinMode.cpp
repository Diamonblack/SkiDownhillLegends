#include "AlpinMode.h"
#include "SkiVisual.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "Core/PaceData.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

namespace {
FString TimeText(double Seconds){
    int32 Ms=FMath::RoundToInt(Seconds*1000.);
    return FString::Printf(TEXT("%02d:%02d.%03d"),Ms/60000,(Ms/1000)%60,Ms%1000);
}
FString RecordFile(){
    const FString Name=alpin::Practice?FString(UTF8_TO_TCHAR(alpin::Practice->key))+TEXT("-v3.run"):TEXT("sonnenjoch-1.run");
    return FPaths::Combine(FPaths::ProjectSavedDir(),Name);
}
FString ReferenceFile(){
    const FString Name=alpin::Practice?FString(UTF8_TO_TCHAR(alpin::Practice->key))+TEXT("-v2.run"):TEXT("reference.run");
    return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Test"),Name);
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
    if(FParse::Value(FCommandLine::Get(),TEXT("Piste="),Requested)){
        for(int32 I=0;I<UE_ARRAY_COUNT(alpin::Layouts);++I){
            const auto& P=alpin::Layouts[I];
            if(Requested.Equals(UTF8_TO_TCHAR(P.key),ESearchCase::IgnoreCase)){
                alpin::selectLayout(&P,alpin::DragFactors[I]);
                Daily=false;
                break;
            }
        }
    }
    Url=TEXT("http://127.0.0.1:18755");Alias=TEXT("Gast");
    GConfig->GetString(TEXT("AlpinCup"),TEXT("Url"),Url,GGameIni);
    GConfig->GetString(TEXT("AlpinCup"),TEXT("Name"),Alias,GGameIni);
    FParse::Value(FCommandLine::Get(),TEXT("Racer="),Alias);
    BuildMountain();BuildRacers();
    FString File;
    if(FFileHelper::LoadFileToString(File,*RecordFile())&&File.Len()<=alpin::MaxTape){
        alpin::State Final;
        if(!alpin::replay(TCHAR_TO_UTF8(*File),Final,&Best))Best.clear();
    }
    if(alpin::Practice && FFileHelper::LoadFileToString(File,*ReferenceFile())&&File.Len()<=alpin::MaxTape){
        alpin::State Final;
        if(alpin::replay(TCHAR_TO_UTF8(*File),Final,&ReferenceFrames))Online=ReferenceFrames;
        else ReferenceFrames.clear();
    }
    ResetRun();
    if(alpin::Practice&&FParse::Param(FCommandLine::Get(),TEXT("AlpinDemo"))){
        if(!ReferenceFrames.empty()){
            Mode=Phase::Replay;ReferenceReplay=true;ReplayFrame=0;
        }else Message=TEXT("Referenzlauf fehlt");
    }
    CaptureRun=FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture"));
    if(CaptureRun && FParse::Param(FCommandLine::Get(),TEXT("AlpinClose")))NearCam=true;
    if(CaptureRun||FParse::Param(FCommandLine::Get(),TEXT("AlpinSmoke"))){
        const FString Sample=ReferenceFile();
        FString TapeText;
        alpin::State Result;
        if(Body.Num()==58 && RaceSkis.Num()==4 && Box && Ball && Tube && BaseMaterial && Athlete && SnowReady && Motions.Num()==10
            && FFileHelper::LoadFileToString(TapeText,*Sample)
            && alpin::replay(TCHAR_TO_UTF8(*TapeText),Result) && Result.misses==0 && Result.contacts==0
            && (alpin::Practice?std::abs(Result.time-alpin::Practice->winner)<.15:Result.jumps>=3)){
            if(CaptureRun){
                ReferenceReplay=alpin::Practice!=nullptr;
                alpin::replay(TCHAR_TO_UTF8(*TapeText),Result,&Previous);
                Mode=Phase::Replay;
                ReplayFrame=1640;
                FParse::Value(FCommandLine::Get(),TEXT("AlpinFrame="),ReplayFrame);
                ReplayFrame=FMath::Clamp(ReplayFrame,0,int32(Previous.size())-1);
                if(FParse::Param(FCommandLine::Get(),TEXT("AlpinAir"))){
                    for(int32 I=0;I<int32(Previous.size());++I)
                        if(Previous[I].clearance()>Previous[ReplayFrame].clearance())ReplayFrame=I;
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
                if(!SkiChecks.Valid()||ReferenceFrames.empty()||Jumps!=Result.jumps||alpin::millis(ReferenceFrames.back())!=alpin::millis(Result)){
                    FPlatformMisc::RequestExit(false);return;
                }
                UE_LOG(LogTemp,Display,TEXT("ALPIN_PREVIEW_OK frames=%d jumps=%d"),int32(ReferenceFrames.size()),Jumps);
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
void AAlpinRacer::ResetRun(){
    Live=alpin::State{};Live.ski=Ski;Shown=Live;Tape.assign(1,char('0'+Ski));Carry=0;Countdown=0;
    Mode=Phase::Ready;HasRecord=false;Message.Empty();BoardVisible=false;
    ReplayPaused=false;ReferenceReplay=false;
    LiveTrail.clear();LiveTrail.push_back(Live);
    PlaceRacer(0,&Live);PlaceRacer(1,nullptr);
}
FString AAlpinRacer::EventPath() const{return Daily?TEXT("daily"):TEXT("open");}
void AAlpinRacer::Cup(const FString& Route){
    if(alpin::Practice){Message=TEXT("Training · Cup auf Sonnenjoch verfügbar");return;}
    const bool Post=Route==TEXT("run");
    if(Post&&(!Live.done||Tape.empty()))return;
    if(Post&&Daily&&Live.ski!=0){Message=TEXT("Tagescup nur mit Allround-Ski");return;}
    if(Url!=TEXT("http://127.0.0.1:18755")&&!Url.StartsWith(TEXT("https://"))){
        Message=TEXT("Cup-Adresse ungültig");return;
    }
    const int32 Serial=++EventSerial;
    const auto Request=FHttpModule::Get().CreateRequest();
    Request->SetTimeout(6.f);
    Request->SetURL(Url+TEXT("/v1/")+EventPath()+TEXT("/")+Route+(Post?TEXT("/")+Alias:FString()));
    Request->SetVerb(Post?TEXT("POST"):TEXT("GET"));
    if(Post){
        Request->SetHeader(TEXT("Content-Type"),TEXT("text/plain"));
        Request->SetContentAsString(UTF8_TO_TCHAR(Tape.c_str()));
    }
    Message=TEXT("Cup wird geladen …");
    Request->OnProcessRequestComplete().BindWeakLambda(this,[this,Route,Serial](FHttpRequestPtr,FHttpResponsePtr R,bool Ok){
        if(Serial!=EventSerial)return;
        if(!Ok||!R.IsValid()){Message=TEXT("Cup offline · lokales Rennen verfügbar");return;}
        if(R->GetResponseCode()!=200){Message=FString::Printf(TEXT("Cup · HTTP %d"),R->GetResponseCode());return;}
        if(R->GetContentLength()>alpin::MaxSteps+100){Message=TEXT("Cup-Antwort zu groß");return;}
        const FString Payload=R->GetContentAsString();
        if(Route==TEXT("board")){
            Board=Payload;BoardVisible=true;Message=TEXT("Rangliste · Zeit in ms");
        }else if(Route==TEXT("ghost")){
            alpin::State End;
            if(Payload.Len()<=alpin::MaxTape&&alpin::replay(TCHAR_TO_UTF8(*Payload),End,&Online)){
                ShowGhost=true;Message=TEXT("Cup-Geist geladen");
            }else{Online.clear();Message=TEXT("Geist ungültig");}
        }else{Message=TEXT("Cup · ")+Payload;}
    });
    if(!Request->ProcessRequest())Message=TEXT("Cup nicht erreichbar");
}
void AAlpinRacer::FinishRace(){
    Mode=Phase::Result;
    alpin::State Check;
    HasRecord=false;
    Analysis={};
    if(Live.done&&alpin::replay(Tape,Check,&Previous)){
        Analysis=alpin::review(Previous,Online.empty()?Best:Online);
        HasRecord=Best.empty()||alpin::millis(Check)<alpin::millis(Best.back());
        if(HasRecord){
            Best=Previous;
            if(!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Tape.c_str()),*RecordFile(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                Message=TEXT("Bestzeit nur im Arbeitsspeicher");
        }
    }
}
void AAlpinRacer::Tick(float DeltaSeconds){
    Super::Tick(DeltaSeconds);
    auto* PC=Cast<APlayerController>(GetController());if(!PC)return;
    const auto Hit=[PC](FKey Key){return PC->WasInputKeyJustPressed(Key);};
    const auto Held=[PC](FKey Key){return PC->IsInputKeyDown(Key);};
    if(Hit(EKeys::R)||Hit(EKeys::Gamepad_FaceButton_Right)){ResetRun();Countdown=.8;}
    if(Hit(EKeys::G))ShowGhost=!ShowGhost;
    if(Hit(EKeys::C))NearCam=!NearCam;
    if(Hit(EKeys::P)){
        if(Mode==Phase::Paused)Mode=Phase::Running;
        else if(Mode==Phase::Running)Mode=Phase::Paused;
        else if(Mode==Phase::Replay)ReplayPaused=!ReplayPaused;
    }
    if(alpin::Practice&&Hit(EKeys::Tab)){
        if(Online.empty()){
            FString File;alpin::State End;
            if(FFileHelper::LoadFileToString(File,*ReferenceFile())&&alpin::replay(TCHAR_TO_UTF8(*File),End,&Online))
                Message=TEXT("Referenzgeist aktiv");
            else {Online.clear();Message=TEXT("Referenzlauf fehlt");}
        }else if(!Best.empty()){Online.clear();Message=TEXT("Eigener Bestlauf aktiv");}
        else Message=TEXT("Zuerst einen eigenen Lauf beenden");
    }
    if(!alpin::Practice&&Hit(EKeys::Tab)&&(Mode==Phase::Ready||Mode==Phase::Result)){
        ++EventSerial;Daily=!Daily;BoardVisible=false;Online.clear();Message.Empty();
        if(Daily){Ski=0;ResetRun();}
    }
    if(Hit(EKeys::K)&&Mode==Phase::Ready&&!Countdown){
        if(!Daily){Ski=(Ski+1)%(alpin::Practice?4:3);ResetRun();}
        else Message=TEXT("TAB für offene Klasse, K für Skiwahl");
    }
    if(Hit(EKeys::L)){if(BoardVisible)BoardVisible=false;else Cup(TEXT("board"));}
    if(Hit(EKeys::O))Cup(TEXT("ghost"));
    if(Hit(EKeys::U)&&Mode==Phase::Result)Cup(TEXT("run"));
    const bool Review=Hit(EKeys::F)&&Analysis.sector>=0&&!Previous.empty();
    const bool Demo=alpin::Practice && (Hit(EKeys::T)||(Hit(EKeys::V)&&Previous.empty()));
    if((Hit(EKeys::V)||Review||Demo)&&Mode!=Phase::Running&&Mode!=Phase::Paused){
        if(Demo? !ReferenceFrames.empty():!Previous.empty()){
            Mode=Phase::Replay;ReferenceReplay=Demo;ReplayPaused=false;
            ReplayFrame=Review&&!Demo?Analysis.seekFrame:0;Carry=0;BoardVisible=false;Countdown=0;
            Message=Review&&!Demo?FString::Printf(TEXT("Abschnitt %d   ·   +%.3f s"),Analysis.sector+1,Analysis.loss):FString();
        }else if(Demo)Message=TEXT("Referenzlauf fehlt");
    }
    const auto& FramesToPlay=ReferenceReplay?ReferenceFrames:Previous;
    if(Mode==Phase::Replay&&Hit(EKeys::J)){
        int32 I=ReplayFrame+1;
        const int32 Count=int32(FramesToPlay.size());
        while(I<Count&&!FramesToPlay[I].grounded)++I;
        while(I<Count&&FramesToPlay[I].grounded)++I;
        if(I<Count){ReplayFrame=I;Carry=0;Message.Empty();}
        else Message=TEXT("Kein weiterer Sprung");
    }
    if((Hit(EKeys::Enter)||Hit(EKeys::Gamepad_FaceButton_Bottom))&&(Mode==Phase::Ready||Mode==Phase::Result||Mode==Phase::Replay)){
        ResetRun();Countdown=2.5;
    }
    if(Countdown>0&&Mode==Phase::Ready){
        Countdown-=DeltaSeconds;
        if(Countdown<=0){Countdown=0;Mode=Phase::Running;}
    }
    unsigned Keys=0;
    const float Stick=PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    bool Left=Held(EKeys::Left)||Held(EKeys::A)||Stick<-.22f,Right=Held(EKeys::Right)||Held(EKeys::D)||Stick>.22f;
    if(Left!=Right)Keys|=Left?alpin::Left:alpin::Right;
    if(Held(EKeys::Down)||Held(EKeys::S)||Held(EKeys::Gamepad_LeftTrigger))Keys|=alpin::Brake;
    else if(Held(EKeys::Up)||Held(EKeys::W)||Held(EKeys::Gamepad_RightTrigger))Keys|=alpin::Tuck;
    if(Held(EKeys::SpaceBar)||Held(EKeys::Gamepad_FaceButton_Left))Keys|=alpin::Pop;
    if(!CaptureRun&&(Mode==Phase::Running||(Mode==Phase::Replay&&!ReplayPaused))){
        Carry+=FMath::Min(.25f,DeltaSeconds);
        while(Carry>=alpin::Dt){
            Carry-=alpin::Dt;
            if(Mode==Phase::Replay){
                if(ReplayFrame+1>=int32(FramesToPlay.size())){Mode=Live.done?Phase::Result:Phase::Ready;Message.Empty();break;}
                ++ReplayFrame;
            }else{
                Tape+=char(65+Keys);alpin::step(Live,Keys);
                LiveTrail.push_back(Live);
                if(LiveTrail.size()>280)LiveTrail.erase(LiveTrail.begin(),LiveTrail.begin()+40);
                if(Live.done||Live.dnf){FinishRace();break;}
            }
        }
    }
    Shown=Mode==Phase::Replay?FramesToPlay[ReplayFrame]:Live;
    PlaceRacer(0,&Shown);
    const auto& Ghost=Online.empty()?Best:Online;
    const bool Compare=ShowGhost&&(Mode==Phase::Running||Mode==Phase::Paused)&&Shown.tick<int32(Ghost.size())&&
        (std::abs(Ghost[Shown.tick].y-Shown.y)+std::abs(Ghost[Shown.tick].x-Shown.x)>.55);
    PlaceRacer(1,Compare?&Ghost[Shown.tick]:nullptr);
    const double X=Shown.x,Y=Shown.y;
    const double Back=NearCam?3.4:5.7;
    const double CamX=X-Back,CamY=Y-Back*std::sin(Shown.yaw)*.77;
    const double CamZ=FMath::Max(Shown.z+2.35,alpin::height(CamX,CamY)+(NearCam?1.36:2.08));
    const FVector Cam(CamX*100,CamY*100,CamZ*100);
    const double LookY=Y+std::sin(Shown.yaw)*6.5;
    const FVector Aim((X+7)*100,LookY*100,100*(alpin::height(X+7,LookY)+1.12+Shown.clearance()*.59));
    Camera->SetWorldLocationAndRotation(Cam,(Aim-Cam).Rotation());
    Camera->SetFieldOfView((NearCam?76.f:84.f)+float(Shown.speed)*.27f);
    if(CaptureRun){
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
    {
        const std::vector<alpin::State>* Hist=Mode==Phase::Replay?&FramesToPlay:&LiveTrail;
        const int32 HistIdx=Mode==Phase::Replay?ReplayFrame:int32(LiveTrail.size())-1;
        UpdateRiderFX(Shown,Hist,HistIdx);
    }
    if(CaptureRun){
        // A single screenshot remains the default. For animation checks, record
        // at 30 or 60 fps, stepping the 120 Hz replay independently of GPU time.
        static const int32 Count=[](){
            int32 N=1;
            FParse::Value(FCommandLine::Get(),TEXT("AlpinFrames="),N);
            return FMath::Clamp(N,1,600);
        }();
#if WITH_EDITOR
        // Cold DDC runs can still be building the tree distance fields and shaders.
        // Wait only in the deterministic recording mode, then warm up temporal AA.
        if(CaptureFrame==20)FAssetCompilingManager::Get().FinishAllCompilation();
#endif
        if(FScreenshotRequest::IsScreenshotRequested())return;
        ++CaptureFrame;
        static const int32 Stride=FParse::Param(FCommandLine::Get(),TEXT("Alpin60"))?2:4;
        const int32 Frame=CaptureFrame-160;
        if(Frame>=0 && Frame<Count){
            const FString Key=alpin::Practice?UTF8_TO_TCHAR(alpin::Practice->key):TEXT("Sonnenjoch");
            const FString File=Count==1?FString::Printf(TEXT("%s-v2-%d.png"),*Key,ReplayFrame):
                FString::Printf(TEXT("%s-clip-%04d.png"),*Key,Frame);
            if(Frame==0 || Frame==Count-1){
                UE_LOG(LogTemp,Display,TEXT("ALPIN_CAPTURE %s speed=%.1f clearance=%.3f"),*File,Shown.measuredSpeed()*3.6,Shown.clearance());
            }
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Test")/File),true,false);
            if(Frame+1<Count)ReplayFrame=FMath::Min(ReplayFrame+Stride,int32(FramesToPlay.size())-1);
        }
        if(Frame>Count+14)FPlatformMisc::RequestExit(false);
    }
}
void AAlpinHUD::DrawHUD(){
    Super::DrawHUD();
    if(!Canvas||!PlayerOwner)return;
    const auto* R=Cast<AAlpinRacer>(PlayerOwner->GetPawn());if(!R)return;
    using P=AAlpinRacer::Phase;
    const auto& S=R->Shown;
    const float K=FMath::Min(Canvas->SizeX/1440.f,Canvas->SizeY/860.f);
    const float Width=Canvas->SizeX/K,Height=Canvas->SizeY/K;
    const FLinearColor Ink(.008f,.022f,.05f,.89f),Snow=FLinearColor::White,Cyan(.08f,.86f,.86f),Gold(1.f,.43f,.12f);
    auto Panel=[&](float X,float Y,float W,float H){DrawRect(Ink,K*X,K*Y,K*W,K*H);};
    auto Label=[&](const FString& Text,float X,float Y,float Size,FLinearColor Color){
        DrawText(Text,Color,X*K,Y*K,GEngine->GetLargeFont(),K*Size*1.35f,false);
    };
    Panel(32,32,418,114);Panel(Width-362,32,330,114);
    const auto* Layout=alpin::Practice;
    const FString Heading=Layout?FString(UTF8_TO_TCHAR(Layout->key)).ToUpper()+TEXT("    /    TRAINING"):
        TEXT("SONNENJOCH    /    ")+(R->Daily?FString(TEXT("TAGESCUP UTC")):FString(TEXT("OFFEN")));
    Label(Heading,48,43,.86f,Cyan);
    Label(TimeText(S.total()),48,72,1.66f,Snow);
    Label(FString::Printf(TEXT("+%.2f s"),S.penalty),281,85,1.f,Gold);
    Label(FString::Printf(TEXT("%03d km/h"),int(S.measuredSpeed()*3.6)),Width-342,44,1.5f,Snow);
    Label(FString::Printf(TEXT("Tore %d/%d   ·   Fehler %d"),S.next,alpin::GateCount,S.misses),Width-342,98,.85f,Cyan);
    if(R->Mode==P::Running||R->Mode==P::Replay){
        if(S.next>0 && S.tick-S.lastGateTick<(S.lastMiss?190:65)){
            Panel(Width-362,153,330,49);
            const FString Hint=S.lastMiss?
                FString::Printf(TEXT("Tor %d  ·  %s  +2 s"),S.next,S.lastGateOffset<0?TEXT("zu weit links"):TEXT("zu weit rechts")):
                FString::Printf(TEXT("Tor %d  ·  sauber"),S.next);
            Label(Hint,Width-342,162,.87f,S.lastMiss?Gold:Cyan);
        }
    }
    if(R->Mode==P::Running){
        const auto& Ghost=R->Online.empty()?R->Best:R->Online;
        if(!Ghost.empty()){
            const auto It=std::lower_bound(Ghost.begin(),Ghost.end(),S.x,[](const alpin::State& A,double X){return A.x<X;});
            if(It!=Ghost.end()){
                const double Delta=S.total()-It->total();
                Panel(Width*.5f-112,32,224,64);
                Label(FString::Printf(TEXT("%+.3f s"),Delta),Width*.5f-87,44,1.23f,Delta<=0?Cyan:Gold);
            }
        }
    }
    DrawRect(Ink,32*K,(Height-83)*K,(Width-64)*K,5*K);
    DrawRect(Cyan,32*K,(Height-83)*K,(Width-64)*K*float(S.x/alpin::Finish),5*K);
    Panel(32,Height-68,Width-64,45);
    Label(R->Mode==P::Replay?TEXT("P  Pause / Weiter       J  Nächster Sprung       C  Kamera       V  Wiederholung       Enter  Selbst fahren"):
        Layout?TEXT("A/D  Lenken   W  Hocke   S  Bremsen   Leertaste vor Kuppe bis Landung halten   C  Kamera   R  Reset   V  Replay"):
        TEXT("A/D  Kanten     W  Hocke     S  Bremsen     Leertaste  Sprung     C  Kamera     G  Geist     P  Pause     R  Reset     V  Replay"),47,Height-60,.83f,Snow);
    if(R->Mode==P::Ready||R->Mode==P::Result||R->Mode==P::Paused){
        Panel(32,Height-362,676,253);
        const FString Title=R->Mode==P::Paused?TEXT("PAUSE"):R->Mode==P::Ready?TEXT("ALPIN  /  RACING"):S.dnf?TEXT("ZEITLIMIT"):R->HasRecord?TEXT("NEUE BESTZEIT"):TEXT("ZIEL");
        Label(Title,56,Height-345,1.56f,Snow);
        Label(R->Mode==P::Paused?TEXT("P   Weiter"):R->Countdown>0?FString::Printf(TEXT("Start in %.1f"),R->Countdown):FString(TEXT("ENTER   Rennen starten")),56,Height-286,1.18f,Cyan);
        if(R->Mode==P::Result&&R->Analysis.sector>=0){
            Label(FString::Printf(TEXT("F   Zeitverlust ansehen   ·   Abschnitt %d   +%.3f s"),R->Analysis.sector+1,R->Analysis.loss),56,Height-239,.9f,Snow);
        }else if(Layout){
            Label(FString::Printf(TEXT("%.0f m   ·   %d Tore   ·   Vorbild %s   %s"),Layout->length,Layout->gates,UTF8_TO_TCHAR(Layout->date),*TimeText(Layout->winner)),56,Height-239,.92f,Snow);
        }else Label(R->Best.empty()?TEXT("1.440 m   ·   20 Tore   ·   3 Sprungkuppen"):FString::Printf(TEXT("Bestzeit   %s    ·    %d Sprünge"),*TimeText(R->Best.back().total()),S.jumps),56,Height-239,.92f,Snow);
        Label(Layout?TEXT("T   Testfahrt ansehen     TAB   Geist     K   Ski     V   Replay"):TEXT("TAB   Klasse     K   Ski     L   Rangliste     O   Cup-Geist"),56,Height-198,.86f,Snow);
        const TCHAR* Setup=R->Ski==3?TEXT("Kanten  ·  mehr Halt in schnellen Kurven"):R->Daily?TEXT("Allround  ·  Tagescup mit festem Ski"):R->Ski==1?TEXT("Carving  ·  engere Kurven, weniger Tempo"):R->Ski==2?TEXT("Gleiten  ·  mehr Tempo, größerer Radius"):TEXT("Allround  ·  ausgewogen");
        Label(!Layout&&R->Mode==P::Result&&S.done?TEXT("U   Lauf einreichen     V   Wiederholung"):Setup,56,Height-155,.85f,Gold);
    }
    if(R->Mode==P::Replay){
        Panel(Width*.5f-146,32,292,76);
        Label(R->ReplayPaused?TEXT("PAUSE"):R->ReferenceReplay?TEXT("TESTFAHRT"):TEXT("WIEDERHOLUNG"),Width*.5f-125,40,1.02f,Cyan);
        Label(S.grounded?FString::Printf(TEXT("Sprünge   %d"),S.jumps):
            FString::Printf(TEXT("Flug   %.2f s    %.2f m"),S.air,S.clearance()),Width*.5f-125,74,.81f,Snow);
    }
    if(!R->Message.IsEmpty()){Panel(32,160,590,44);Label(R->Message,46,168,.85f,Snow);}
    if(R->BoardVisible){
        TArray<FString> Lines;R->Board.ParseIntoArrayLines(Lines);
        Panel(Width-405,215,373,80+25*Lines.Num());Label(TEXT("CUP   /   TOP 20"),Width-388,228,1.f,Cyan);
        if(Lines.IsEmpty())Label(TEXT("Noch keine Zeiten"),Width-388,266,.84f,Snow);
        for(int32 I=0;I<Lines.Num();++I)Label(FString::Printf(TEXT("%02d   %s"),I+1,*Lines[I]),Width-388,266+25*I,.8f,Snow);
    }
}
