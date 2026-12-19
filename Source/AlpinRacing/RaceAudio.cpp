#include "AlpinMode.h"
#include "Core/RaceSound.h"
#include "AudioDevice.h"
#include "Misc/FileHelper.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

struct FSkiStream {
    FCriticalSection Mutex;
    alpin::RaceSound Sound;

    TArray<int16> Contact;

    FSkiStream(){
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
    bool Flying=false,Fallen=false,Moving=false,Finished=false;
};

void AAlpinRacer::EndPlay(const EEndPlayReason::Type Reason){
    if(DownhillMix && DownhillMix->Player.IsValid())DownhillMix->Player->Stop();
    Super::EndPlay(Reason);
}

void AAlpinRacer::UpdateRaceAudio(){
    if(!GetWorld()->AllowAudioPlayback())return;
    if(!DownhillMix)DownhillMix=MakeShared<FDownhillMix>();
    auto& Mix=*DownhillMix;
    auto& D=Mix.Stream->Sound;
    auto& S=Shown;
    const bool Moving=Mode==Phase::Running || (Mode==Phase::Replay&&!ReplayPaused);
    const bool Finished=S.done&&!S.dnf;
    const bool Quiet=Mode==Phase::Paused || (Mode==Phase::Replay&&ReplayPaused&&!Finished);
    if(Finished&&!Mix.Finished)Mix.FinishTime=FPlatformTime::Seconds();
    const int Count=Mode==Phase::Ready?FMath::CeilToInt(Countdown):0;
    const bool Continuous=Mix.Tick>=0 && S.tick>=Mix.Tick && S.tick-Mix.Tick<50;
    {
        FScopeLock Guard(&Mix.Stream->Mutex);
        if(!Continuous || Quiet || (Mode==Phase::Ready && Mix.Moving))D={};
        if(Count && Count!=Mix.Count)D.beep(760);
        if(Moving&&!Mix.Moving&&S.tick<30){D.beep(1280);D.click=.28f;D.spray=.19f;}
        if(Continuous && !Quiet && (Moving||Mix.Moving)){
            if(Mix.Flying&&S.grounded){
                D.thud=.17f+.78f*S.impact;D.spray=.09f+.29f*S.impact;
            }
            if(!Mix.Flying&&!S.grounded)D.pass=.12f;
            if(S.next>Mix.Gate)D.pass=.11f;
            if(S.misses>Mix.Miss)D.beep(240);
            if(S.crashed&&!Mix.Fallen){D.thud=1;D.spray=.67f;D.click=.43f;}
            if(Finished&&!Mix.Finished){D.beep(1760);D.cheer=.86f;}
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
        D.crowd=Moving&&!OriginalWorld?FMath::Clamp(1.-(alpin::Finish-S.progress)/155.,0.,1.):0;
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
            UE_LOG(LogTemp,Display,TEXT("SKI_AUDIO %d speed %.2f edge %.2f slip %.2f pressure %.2f air %d"),S.tick,D.speed,D.edge,S.body.slip,S.modern.pressure,!S.grounded);
        }
        if(FPlatformTime::Seconds()-Mix.Start>130 || (ReplayPaused && FPlatformTime::Seconds()-Mix.FinishTime>3.) || (FParse::Param(FCommandLine::Get(),TEXT("ShortMix"))&&S.tick>=2400)){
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
}
