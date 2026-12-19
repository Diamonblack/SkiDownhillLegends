#include "AlpinMode.h"
#include "Core/RaceSound.h"
#include "AudioDevice.h"
#include "Misc/FileHelper.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "InputCoreTypes.h"
#include "Core/SkiFeedback.h"
#include "Framework/Application/SlateApplication.h"

// Stereo 48 kHz one-shots. Only the mixer advances a playing cursor.
struct FVenueClip {
    TArray<int16> PCM;
    int32 Cursor=INDEX_NONE;
    float Gain=1.f;
    void Load(const TCHAR* Name,const FString& Folder=FPaths::ProjectContentDir()/TEXT("Alpine/Data/Venue")){
        TArray<uint8> Bytes;
        const FString File=Folder/(FString(Name)+TEXT(".pcm"));
        if(FFileHelper::LoadFileToArray(Bytes,*File) && Bytes.Num()>0 && Bytes.Num()%4==0){
            PCM.SetNumUninitialized(Bytes.Num()/2);
            FMemory::Memcpy(PCM.GetData(),Bytes.GetData(),Bytes.Num());
        }else UE_LOG(LogTemp,Warning,TEXT("Missing venue sound %s"),Name);
    }
    void Play(){Cursor=0;}
    void Stop(){Cursor=INDEX_NONE;}
    void Mix(int16* Out,int32 Samples,bool Loop=false,float Pan=0.f){
        if(Cursor<0||PCM.IsEmpty())return;
        for(int32 I=0;I<Samples;++I){
            Out[I]=int16(FMath::Clamp(float(Out[I])+Gain*(1.f+(I%2?Pan:-Pan))*PCM[Cursor++],-32767.f,32767.f));
            if(Cursor==PCM.Num()){
                if(!Loop){Stop();return;}
                Cursor=0;
            }
        }
    }
};

// Position drives the envelope. Playback stays at the recorded pitch.
struct FTracksideGroup {
    FVenueClip Clip;
    float Centre=0,Radius=0,Side=0,Target=0,Pan=0;
    bool Entered=false;
    void Update(double Progress,float Speed){
        const float Offset=float(Progress-Centre);
        const float Lead=FMath::Min(Radius,Speed*Clip.PCM.Num()/192000.f);
        if(!Entered && Offset>=-Lead && Offset<Radius){
            Clip.Play();Entered=true;
        }
        const float Distance=FMath::Abs(Offset)/Radius;
        Target=FMath::Clamp((1.1f-Distance)*1.6f,0.f,1.f);
        Pan=Side*.67f/(1.f+Distance*Distance*3.f);
    }
    void Render(int16* Out,int32 Frames){
        if(Clip.Cursor<0)return;
        Clip.Gain+=.15f*(Target-Clip.Gain);
        Clip.Mix(Out,Frames*2,false,Pan);
    }
};

struct FSkiStream {
    FCriticalSection Mutex;
    alpin::RaceSound Sound;
    float EdgeTone=0.f,ReleaseTone=0.f;
    uint32 FeedbackNoise=0x5E17B04Fu;
    float EdgeNoise=0.f,ReleaseNoise=0.f;

    TArray<int16> Contact;
    FVenueClip Ready,Push,Stand,Approach,Arrival;
    FVenueClip Hut,TickTone,Launch,FinishFans,StartCall;
    bool BroadcastCountdown=false;
    TArray<FTracksideGroup> Groups;
    bool Local=false;
    void LoadLocal(){
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("LocalAudio/Stelvio");
        TArray<FString> Rows;
        if(!FFileHelper::LoadFileToStringArray(Rows,*(Dir/TEXT("zones.csv"))))return;
        for(const FString& Row:Rows){
            TArray<FString> Fields;
            if(Row.ParseIntoArray(Fields,TEXT(","),false)!=4)continue;
            if(Fields[0].IsEmpty())continue;
            if(FPaths::GetCleanFilename(Fields[0])!=Fields[0] || Fields[0].Contains(TEXT("..")))continue;
            FTracksideGroup Group;
            Group.Centre=FCString::Atof(*Fields[1]);
            Group.Radius=FCString::Atof(*Fields[2]);
            Group.Side=FMath::Clamp(FCString::Atof(*Fields[3]),-1.f,1.f);
            if(!(Group.Radius>0 && Group.Radius<500 && Group.Centre>=0 && Group.Centre<=alpin::Finish))continue;
            Group.Clip.Load(*Fields[0],Dir);Group.Clip.Gain=0.f;
            if(!Group.Clip.PCM.IsEmpty())Groups.Add(MoveTemp(Group));
        }
        if(FPaths::FileExists(Dir/TEXT("StartCall.pcm")))StartCall.Load(TEXT("StartCall"),Dir);
        Hut.Load(TEXT("Hut"),Dir);TickTone.Load(TEXT("Tick"),Dir);
        Launch.Load(TEXT("Launch"),Dir);FinishFans.Load(TEXT("Finish"),Dir);
        Local=!Groups.IsEmpty()&&!Hut.PCM.IsEmpty()&&!Launch.PCM.IsEmpty()&&!TickTone.PCM.IsEmpty()&&!FinishFans.PCM.IsEmpty();
        if(!Local){Groups.Reset();return;}
        Ready.Gain=.76f;Push.Gain=.83f;Arrival.Gain=.71f;FinishFans.Gain=.91f;
        UE_LOG(LogTemp,Display,TEXT("STELVIO_AUDIO groups=%d"),Groups.Num());
    }
    void Silence(){
        Ready.Stop();Push.Stop();Stand.Stop();Approach.Stop();Arrival.Stop();
        StartCall.Stop();BroadcastCountdown=false;
        Hut.Stop();TickTone.Stop();Launch.Stop();FinishFans.Stop();
        for(auto& Group:Groups){Group.Clip.Stop();Group.Entered=false;Group.Clip.Gain=0;}
    }

    FSkiStream(){
        const bool Bormio=alpin::Practice&&FCStringAnsi::Strcmp(alpin::Practice->key,"Stelvio")==0;
        Ready.Load(TEXT("Ready"));Push.Load(TEXT("Push"));Stand.Load(TEXT("Stand"));
        Approach.Load(Bormio?TEXT("ApproachIT"):TEXT("ApproachDE"));
        Arrival.Load(Bormio?TEXT("ArrivalIT"):TEXT("ArrivalDE"));
        Stand.Gain=0.f;
        if(Bormio)LoadLocal();
        TArray<uint8> Bytes;
        const FString File=FPaths::ProjectContentDir()/TEXT("Alpine/Data/SkiContact.pcm");
        if(FFileHelper::LoadFileToArray(Bytes,*File) && Bytes.Num()==8*alpin::RaceSound::loopFrames){
            Contact.SetNumUninitialized(Bytes.Num()/2);
            FMemory::Memcpy(Contact.GetData(),Bytes.GetData(),Bytes.Num());
        }else UE_LOG(LogTemp,Warning,TEXT("Ski contact recording unavailable, using synthesized snow"));
    }

    void Fill(USoundWaveProcedural* Wave,int32 Samples){
        int16 PCM[2048];
        while(Samples>=2){
            const int32 Frames=FMath::Min(Samples/2,1024);
            {
                FScopeLock Guard(&Mutex);
                Sound.render(PCM,Frames,Contact.GetData());
                // Low-passed, deterministic snow texture follows technique without a tonal buzz.
                const float SpeedAlpha=FMath::Clamp(.10f+Sound.speed*.18f,.10f,.32f);
                for(int32 I=0;I<Frames*2;++I){
                    FeedbackNoise^=FeedbackNoise<<13;FeedbackNoise^=FeedbackNoise>>17;FeedbackNoise^=FeedbackNoise<<5;
                    const float White=float(int32(FeedbackNoise&0xffff)-32768)/32768.f;
                    EdgeNoise+=SpeedAlpha*(White-EdgeNoise);
                    ReleaseNoise+=.035f*(White-ReleaseNoise);
                    const float Technique=EdgeNoise*EdgeTone*360.f+ReleaseNoise*ReleaseTone*210.f;
                    PCM[I]=int16(FMath::Clamp(float(PCM[I])+Technique,-32767.f,32767.f));
                }
                if(Local){
                    StartCall.Mix(PCM,Frames*2);
                    Hut.Mix(PCM,Frames*2);TickTone.Mix(PCM,Frames*2);
                    Launch.Mix(PCM,Frames*2);FinishFans.Mix(PCM,Frames*2);
                    for(auto& Group:Groups)Group.Render(PCM,Frames);
                }
                Ready.Mix(PCM,Frames*2);
                Push.Mix(PCM,Frames*2);
                Stand.Gain+=.09f*(Sound.crowd-Stand.Gain);
                Stand.Mix(PCM,Frames*2,true);
                Approach.Mix(PCM,Frames*2);
                Arrival.Mix(PCM,Frames*2);
            }
            Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM),Frames*4);
            Samples-=Frames*2;
        }
    }
};

struct FDownhillMix {
    TWeakObjectPtr<UAudioComponent> Player;
    TWeakObjectPtr<USoundWaveProcedural> Wave;
    TSharedPtr<FSkiStream,ESPMode::ThreadSafe> Stream=MakeShared<FSkiStream,ESPMode::ThreadSafe>();
    bool Test=FParse::Param(FCommandLine::Get(),TEXT("AlpinAudioTest")) && FParse::Param(FCommandLine::Get(),TEXT("AlpinDemo"));
    double Start=0,FinishTime=0;
    int LastLog=-1;
    int Tick=-1,Gate=0,Miss=0,Count=0;
    bool Announced=false;
    bool Flying=false,Fallen=false,Moving=false,Finished=false;
    FDynamicForceFeedbackHandle ForceFeedbackHandle=0;
    double ForceFeedbackNextStart=0.;
};

void AAlpinRacer::EndPlay(const EEndPlayReason::Type Reason){
    RemoveTimedInput();
    if(DownhillMix && DownhillMix->Player.IsValid())DownhillMix->Player->Stop();
    if(LastHapticAmplitude>0.f)if(auto* PC=Cast<APlayerController>(GetController())){
        PC->SetHapticsByValue(0.f,0.f,EControllerHand::Left);PC->SetHapticsByValue(0.f,0.f,EControllerHand::Right);
        if(DownhillMix&&DownhillMix->ForceFeedbackHandle){
            PC->PlayDynamicForceFeedback(0.f,0.f,false,false,false,false,EDynamicForceFeedbackAction::Stop,DownhillMix->ForceFeedbackHandle);
            DownhillMix->ForceFeedbackHandle=0;
        }
    }
    Super::EndPlay(Reason);
}

void AAlpinRacer::UpdateRaceAudio(){
    if(!GetWorld()->AllowAudioPlayback()){
        if(LastHapticAmplitude>0.f)if(auto* PC=Cast<APlayerController>(GetController())){
            PC->SetHapticsByValue(0.f,0.f,EControllerHand::Left);PC->SetHapticsByValue(0.f,0.f,EControllerHand::Right);
        }
        if(auto* PC=Cast<APlayerController>(GetController()); PC&&DownhillMix&&DownhillMix->ForceFeedbackHandle){
            PC->PlayDynamicForceFeedback(0.f,0.f,false,false,false,false,EDynamicForceFeedbackAction::Stop,DownhillMix->ForceFeedbackHandle);
            DownhillMix->ForceFeedbackHandle=0;
        }
        LastHapticAmplitude=0.f;return;
    }
    if(!DownhillMix)DownhillMix=MakeShared<FDownhillMix>();
    auto& Mix=*DownhillMix;
    auto& D=Mix.Stream->Sound;
    auto& S=Shown;
    const bool Moving=Mode==Phase::Running || (Mode==Phase::Replay&&!ReplayPaused);
    const bool Finished=S.done&&!S.dnf;
    const bool Quiet=Mode==Phase::Paused || (Mode==Phase::Replay&&ReplayPaused&&!Finished);
    const bool GamepadAttached=FSlateApplication::IsInitialized()&&FSlateApplication::Get().IsGamepadAttached();
    const bool FeedbackContext=alpin::Practice&&!Driver&&!alpin::Original&&!Quiet&&!Finished;
    const bool FeedbackAudioActive=TechniqueFeedbackEnabled&&Mode==Phase::Running&&FeedbackContext;
    const bool FeedbackActive=alpin::feedbackAllowed(TechniqueFeedbackEnabled,Mode==Phase::Running,RaceInputFocused,GamepadAttached,FeedbackContext);
    const auto Feedback=alpin::measureSkiFeedback(S.modern.edgeUse,S.modern.pressure,S.body.slip,S.modern.flexion,
        S.modern.legExtension,S.modern.landingSpeed,S.grounded,TechniqueAirborne);
    const float FeedbackDt=FMath::Clamp(GetWorld()->GetDeltaSeconds(),0.f,.1f);
    auto Smooth=[FeedbackDt](float V,float T,float Rise,float Fall){return V+(T-V)*(1.f-FMath::Exp(-FeedbackDt*(T>V?Rise:Fall)));};
    float EdgeTone=0.f,ReleaseTone=0.f;
    {
        FScopeLock Guard(&Mix.Stream->Mutex);
        if(FeedbackAudioActive){
            Mix.Stream->EdgeTone=Smooth(Mix.Stream->EdgeTone,Feedback.edge,18.f,8.f);
            Mix.Stream->ReleaseTone=Smooth(Mix.Stream->ReleaseTone,Feedback.release,12.f,5.f);
        }else Mix.Stream->EdgeTone=Mix.Stream->ReleaseTone=0.f;
        EdgeTone=Mix.Stream->EdgeTone;ReleaseTone=Mix.Stream->ReleaseTone;
    }
    if(Finished&&!Mix.Finished)Mix.FinishTime=FPlatformTime::Seconds();
    const int Count=Mode==Phase::Ready?FMath::CeilToInt(Countdown):0;
    const bool Continuous=Mix.Tick>=0 && S.tick>=Mix.Tick && S.tick-Mix.Tick<50;
    {
        FScopeLock Guard(&Mix.Stream->Mutex);
        auto& Venue=*Mix.Stream;
        if(!Continuous || Quiet || (Mode==Phase::Ready && Mix.Moving)){
            D={};Venue.Silence();Venue.Stand.Gain=0;
            if(!Quiet)Mix.Announced=false;
        }
        if(Count>=3 && !Mix.Count){
            // The original starter and three clock tones share one recording.
            Venue.BroadcastCountdown=Venue.Local&&!Venue.StartCall.PCM.IsEmpty();
            if(Venue.BroadcastCountdown)Venue.StartCall.Play();
            else {
                Venue.Ready.Play();
                if(Venue.Local)Venue.Hut.Play();
            }
        }
        if(Count && Count!=Mix.Count && !Venue.BroadcastCountdown){
            if(Venue.Local)Venue.TickTone.Play();
            else D.beep(760);
        }
        if(Moving&&!Mix.Moving&&S.tick<50&&Mix.Tick<=0){
            Venue.StartCall.Stop();Venue.BroadcastCountdown=false;
            Venue.Ready.Stop();Venue.Push.Play();
            if(Venue.Local){Venue.TickTone.Stop();Venue.Launch.Play();}
            else D.beep(1280);
            D.spray=.12f;
        }
        if(Continuous && !Quiet && (Moving||Mix.Moving)){
            if(Mix.Flying&&S.grounded){
                D.thud=.17f+.78f*S.impact;D.spray=.09f+.29f*S.impact;
            }
            if(!Mix.Flying&&!S.grounded)D.pass=.12f;
            if(S.next>Mix.Gate)D.pass=.11f;
            if(S.misses>Mix.Miss)D.beep(240);
            if(S.crashed&&!Mix.Fallen){D.thud=1;D.spray=.67f;D.click=.43f;}

        }
        const double Remaining=alpin::Finish-S.progress;
        if(Moving&&!Finished){
            for(auto& Group:Venue.Groups)Group.Update(S.progress,FMath::Max(6.f,float(S.measuredSpeed())));
        }
        if(Moving&&!Finished&&Remaining<370.){
            if(Venue.Stand.Cursor<0)Venue.Stand.Play();
            if(Remaining<245. && Remaining>115. && !Mix.Announced){
                Venue.Approach.Play();Mix.Announced=true;
            }
        }
        if(Finished&&!Mix.Finished&&!Quiet){
            Venue.Approach.Stop();Venue.Arrival.Play();
            if(Venue.Local)Venue.FinishFans.Play();
            D.beep(1760);D.cheer=.48f;
        }
        Mix.Tick=S.tick;Mix.Gate=S.next;Mix.Miss=S.misses;Mix.Count=Count;
        Mix.Flying=!S.grounded;Mix.Fallen=S.crashed;Mix.Moving=Moving;Mix.Finished=Finished;
        D.ambience=Quiet?0:1;
        D.speed=Moving?FMath::Clamp(S.measuredSpeed()/42.,0.,1.15):0;
        D.ground=S.grounded?1:0;
        D.pan=S.steer;
        D.tuck=S.tuck;
        D.pressure=S.modern.initialized?FMath::Clamp(S.modern.pressure,.15f,1.65f):1.f;
        D.edge=FMath::Clamp(.55f*float(FMath::Abs(S.steer))+.035f*FMath::Abs(S.body.gripForce),0.f,1.f);
        const float Slip=S.modern.initialized?FMath::Min(1.f,FMath::Abs(S.body.slip)*.42f):0.f;
        D.slide=S.crashed?1:FMath::Max(float(S.brake),Slip);
        D.ice=S.weather==2?0:(S.weather==0?.35f:1);
        D.crowd=Moving&&!Finished?FMath::Clamp((370.-Remaining)/340.,0.,1.):0;
        if(Venue.Local)D.crowd*=.52f;
        if(!D.crowd && Venue.Stand.Gain<.002f)Venue.Stand.Stop();
    }
    auto* Wave=Mix.Wave.Get();
    if(!Mix.Player.IsValid()||!Wave){
        Wave=NewObject<USoundWaveProcedural>(this);
        Wave->SetSampleRate(D.rate);Wave->NumChannels=2;Wave->Duration=INDEFINITELY_LOOPING_DURATION;
        // Keep DSP state alive independently of the pawn while the mixer drains.
        Wave->OnSoundWaveProceduralUnderflow.BindLambda([Stream=Mix.Stream](USoundWaveProcedural* Source,int32 Samples){
            Stream->Fill(Source,Samples);
        });
        Mix.Wave=Wave;
    }
#if !UE_BUILD_SHIPPING
    if(Mix.Test){
        auto* Device=GetWorld()->GetAudioDeviceRaw();
        if(!Device)return;
        if(!Mix.Start){
            Mix.Start=FPlatformTime::Seconds();
            Device->StartRecording(nullptr,130.f);
        }
        if(S.tick/50!=Mix.LastLog){
            Mix.LastLog=S.tick/50;
            UE_LOG(LogTemp,Display,TEXT("SKI_AUDIO %d speed %.2f edge %.2f slip %.2f pressure %.2f air %d remaining %.1f"),S.tick,D.speed,D.edge,S.body.slip,S.modern.pressure,!S.grounded,alpin::Finish-S.progress);
        }
        if(FPlatformTime::Seconds()-Mix.Start>160 || (ReplayPaused && FPlatformTime::Seconds()-Mix.FinishTime>10.2) || (FParse::Param(FCommandLine::Get(),TEXT("ShortMix"))&&S.tick>=2400)){
            float Channels=0,Rate=0;
            auto& Buffer=Device->StopRecording(nullptr,Channels,Rate);
            FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Buffer.GetData()),Buffer.Num()*4),*(FPaths::ProjectSavedDir()/TEXT("Mix.f32")));
            UE_LOG(LogTemp,Display,TEXT("SKI_MIX frames %d channels %.0f rate %.0f"),Buffer.Num(),Channels,Rate);
            Mix.Test=false;
            FPlatformMisc::RequestExit(false);
        }
    }
#endif
    if(!Mix.Player.IsValid())Mix.Player=UGameplayStatics::SpawnSound2D(this,Wave,.82f);
    const float Target=FeedbackActive?FMath::Clamp(.10f*EdgeTone+.08f*ReleaseTone+
        .16f*FMath::Max(Feedback.landing,S.grounded?float(S.impact):0.f),0.f,.22f):0.f;
    if(auto* PC=Cast<APlayerController>(GetController())){
        if(LastHapticAmplitude>0.f||Target>.005f){
            PC->SetHapticsByValue(.72f,Target,EControllerHand::Left);PC->SetHapticsByValue(.72f,Target,EControllerHand::Right);
        }
        if(Target>.005f){
            const double Now=FPlatformTime::Seconds();
            if(!DownhillMix->ForceFeedbackHandle||Now>=DownhillMix->ForceFeedbackNextStart){
                const float PulseDuration=FMath::Max(FeedbackDt*2.f,.06f);
                DownhillMix->ForceFeedbackHandle=PC->PlayDynamicForceFeedback(Target,PulseDuration,true,false,true,false,
                    EDynamicForceFeedbackAction::Start,DownhillMix->ForceFeedbackHandle);
                DownhillMix->ForceFeedbackNextStart=Now+PulseDuration;
            }
        }else if(DownhillMix->ForceFeedbackHandle){
            PC->PlayDynamicForceFeedback(0.f,0.f,false,false,false,false,EDynamicForceFeedbackAction::Stop,DownhillMix->ForceFeedbackHandle);
            DownhillMix->ForceFeedbackHandle=0;
            DownhillMix->ForceFeedbackNextStart=0.;
        }
    }
    LastHapticAmplitude=Target;
    TechniqueAirborne=!S.grounded;
}
