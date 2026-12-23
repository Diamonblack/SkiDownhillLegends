#pragma once

#include "Camera/CameraComponent.h"
#include "Core/StelvioRunout.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RHIStats.h"

// Editor -game only. A fixed world-space camera pans with the replay skier.
// The same tape drives stills and 25 fps sequences, independent of GPU time.
class FAlpineLightStudy {
    struct FShot {
        int32 Tick;
        FVector Eye;
        FVector AimOffset;
        float Fov;
    };
    TArray<FShot> Shots;
    FString Directory;
    int32 Index=0, Frame=0, Half=0;
    bool Benchmark=false;
    static constexpr int32 Warmup=80, Samples=240;
    double Previous=0.;
    TArray<double> Intervals;
    int64 DrawCalls=0,Primitives=0;

    // Sample complete game-loop intervals without PNG readbacks or file I/O.
    // Discard the camera cut and warm up in motion before each pass.
    void Measure(){
        const double Now=FPlatformTime::Seconds();
        if(Frame>=Warmup){
            Intervals.Add((Now-Previous)*1000.);
            DrawCalls+=GNumDrawCallsRHI[0];
            Primitives+=GNumPrimitivesDrawnRHI[0];
        }
        Previous=Now;
        if(++Frame<Warmup+Samples)return;
        double Sum=0.;
        for(double Ms:Intervals)Sum+=Ms;
        Intervals.Sort();
        auto Percentile=[&](double Fraction){
            return Intervals[FMath::CeilToInt(Fraction*Samples)-1];
        };
        UE_LOG(LogTemp,Display,TEXT("ALPINE_BENCH tick=%d frames=%d fps=%.2f mean=%.3f p50=%.3f p95=%.3f p99=%.3f max=%.3f"),
            Shots[Index].Tick,Samples,1000.*Samples/Sum,Sum/Samples,Percentile(.50),Percentile(.95),Percentile(.99),Intervals.Last());
        UE_LOG(LogTemp,Display,TEXT("ALPINE_WORKLOAD tick=%d frames=%d draw_calls_per_frame=%.2f primitives_per_frame=%.2f"),
            Shots[Index].Tick,Samples,double(DrawCalls)/Samples,double(Primitives)/Samples);
        DrawCalls=0;Primitives=0;
        Intervals.Reset();
        ++Index;Frame=0;
    }
public:
    explicit FAlpineLightStudy(const std::vector<alpin::State>& Tape){
        const FString Key=UTF8_TO_TCHAR(alpin::Practice->key);
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("LightStudy")/Key);
        const bool ForestStudy=FParse::Param(FCommandLine::Get(),TEXT("AlpinForestStudy"));
        const bool RiderStudy=FParse::Param(FCommandLine::Get(),TEXT("AlpinRiderStudy"));
        if(RiderStudy)Directory/=TEXT("Rider");
        const TCHAR* Suffix=RiderStudy?TEXT("-Rider.shots"):ForestStudy?TEXT("-Forest.shots"):TEXT(".shots");
        const FString Path=FPaths::ProjectDir()/TEXT("Tools/Alpine")/(Key+Suffix);
        TArray<FString> Rows;
        FFileHelper::LoadFileToStringArray(Rows,*Path);
        Benchmark=FParse::Param(FCommandLine::Get(),TEXT("AlpinStudyBenchmark"));
        int32 Count=1;
        FParse::Value(FCommandLine::Get(),TEXT("StudyFrames="),Count);
        Half=FMath::Clamp(Count,1,101)/2;
        const size_t Extra=!Tape.empty()&&alpin::stelvio::canCoast(Tape.back())?alpin::stelvio::RunoutTicks:0;
        for(const FString& Row:Rows){
            if(Row.IsEmpty()||Row.StartsWith(TEXT("#")))continue;
            TArray<FString> Fields;
            if(Row.ParseIntoArrayWS(Fields)!=8){Shots.Reset();break;}
            double V[8];
            bool Valid=true;
            for(int32 I=0;I<8;++I)Valid&=LexTryParseString(V[I],*Fields[I])&&FMath::IsFinite(V[I]);
            if(!Valid||V[0]<4*Half||V[0]+4*Half>=Tape.size()+Extra||V[7]<0.||V[7]>120.){
                Shots.Reset();break;
            }
            const int32 Tick=int32(V[0]);
            if(Benchmark){
                if(V[7]>0.)continue;
                if(Tick<Warmup+Samples/2||size_t(Tick+Samples/2)>Tape.size()){Shots.Reset();break;}
            }
            const auto A=size_t(Tick)<Tape.size()?Tape[Tick]:
                alpin::stelvio::runout(Tape.back(),(Tick-int32(Tape.size())+1)*alpin::Dt);
            const FVector Along(std::cos(A.yaw),std::sin(A.yaw),0.),Right(-Along.Y,Along.X,0.);
            auto Offset=[&](int32 K){return Along*V[K]+Right*V[K+1]+FVector(0,0,V[K+2]);};
            Shots.Add(FShot{Tick,FVector(A.x,A.y,A.z)+Offset(1),Offset(4),float(V[7])});
        }
        if(Shots.IsEmpty()||!IFileManager::Get().MakeDirectory(*Directory,true)){
            UE_LOG(LogTemp,Error,TEXT("ALPINE_STUDY invalid shots or output directory: %s"),*Path);
            FPlatformMisc::RequestExit(false);
        }
    }
    bool Seek(int32& Tick) const {
        if(!Shots.IsValidIndex(Index))return false;
        Tick=Shots[Index].Tick+(Benchmark?Frame-Warmup-Samples/2:4*(FMath::Max(0,Frame-48)-Half));
        return true;
    }
    void Capture(UCameraComponent* Camera,const alpin::State& Skier){
        if(Benchmark){Measure();return;}
        const auto& S=Shots[Index];
        if(S.Fov>0.f){
            const FVector Aim=FVector(Skier.x,Skier.y,Skier.z)+S.AimOffset;
            Camera->SetWorldLocationAndRotation(S.Eye*100.,(Aim-S.Eye).Rotation());
            Camera->SetFieldOfView(S.Fov);
        }
        if(FScreenshotRequest::IsScreenshotRequested())return;
        // Allow shadow, streaming, Lumen and TSR history to settle after each cut.
        if(Frame>=48){
            const FString File=FString::Printf(TEXT("%02d-%03d.png"),Index,Frame-48);
            FScreenshotRequest::RequestScreenshot(Directory/File,false,false);
            if(Frame==48+Half)UE_LOG(LogTemp,Display,TEXT("ALPINE_STUDY file=%s tick=%d x=%.1f speed=%.1f gate=%d"),
                *File,S.Tick,Skier.x,Skier.measuredSpeed()*3.6,Skier.next);
        }
        if(++Frame>48+2*Half){++Index;Frame=0;}
    }
};
