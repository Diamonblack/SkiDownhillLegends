#include "Core/RaceTV.h"
#include "AlpinMode.h"
#include "RacingMode.h"
#include "Core/TrainingPilot.h"
#include "Core/SC16Pilot.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/Engine.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundWaveProcedural.h"

using alpin::tv::Run;

void AAlpinRacer::PrepareDuel(){
    Simulated=true;
    if(ReferenceFrames.empty())return;
    // A second independent descent. Never save it as a personal or Cup run.
    const alpin::test::Pilot Pilot{.91,.13,.3,33.5};
    alpin::State S(ReferenceFrames.front());
    DemoRival.push_back(S);
    while(!S.done&&!S.dnf&&!S.contacts&&!S.misses){
        const unsigned Keys=!alpin::Original?Pilot(S):
            Driver?alpin::test::sc16Pilot(S,.68,.22,.7,26.8):alpin::test::modernPilot(S,26.8);
        alpin::step(S,alpin::keyboard(Keys),Driver);
        DemoRival.push_back(S);
    }
    if(!S.done||S.dnf||S.misses||S.contacts)DemoRival.clear();
    UE_LOG(LogTemp,Display,TEXT("ALPIN_TV_DUEL frames=%d gates=%d ms=%d"),int32(DemoRival.size()),S.next,alpin::millis(S));
}
const Run& AAlpinRacer::TVOpponent(FString& Name) const {
    if(Mode==Phase::Replay&&ReferenceReplay){
        static const bool Technique=FParse::Param(FCommandLine::Get(),TEXT("AlpinTechnique"));
        if(Technique&&!Driver&&!alpin::Original&&!DemoRival.empty()){
            Name=TEXT("SPÄTES EINLENKEN");
            return DemoRival;
        }
        Name=Best.empty()?TEXT("TESTPILOT"):TEXT("BESTZEIT");
        return Best.empty()?DemoRival:Best;
    }
    if(Mode==Phase::Replay||Mode==Phase::Result){
        Name=ReviewName;
        return ReviewRival;
    }
    Name=Online.empty()?TEXT("BESTZEIT"):CupGhostName.IsEmpty()?FString(TEXT("REFERENZ")):CupGhostName;
    return Online.empty()?Best:Online;
}
void AAlpinRacer::TeamRadio(){
    if(!Radio||!TV||Mode!=Phase::Running){
        if(Voice.IsValid())Voice->Stop();
        Voice.Reset();return;
    }
    FString Name;
    auto Info=alpin::tv::lastSplit(LiveTrail,TVOpponent(Name),Shown);
    if(Info.number<=RadioSplit)return;
    RadioSplit=Info.number;
    if(Shown.total()-Info.time>.5||!GetWorld()->AllowAudioPlayback())return;
    const TCHAR* Key=!Info.duel?TEXT("Clear"):FMath::Abs(Info.delta)<.0005?TEXT("Even"):
        Info.number>1&&FMath::Abs(Info.sector)>.05?(Info.sector<0?TEXT("Gain"):TEXT("Loss")):
        Info.delta<0?TEXT("Lead"):TEXT("Chase");
    TArray<uint8> PCM;
    if(!FFileHelper::LoadFileToArray(PCM,*(FPaths::ProjectSavedDir()/TEXT("TeamRadio")/(FString(Key)+TEXT(".pcm"))))
        ||PCM.Num()<2||PCM.Num()>44100*8||PCM.Num()%2)return;
    if(Voice.IsValid())Voice->Stop();
    auto* Wave=NewObject<USoundWaveProcedural>(this);
    Wave->SetSampleRate(22050);Wave->NumChannels=1;Wave->Duration=PCM.Num()/44100.f;
    Wave->QueueAudio(PCM.GetData(),PCM.Num());
    Voice=UGameplayStatics::SpawnSound2D(this,Wave,.82f);
    if(Voice.IsValid())Voice->StopDelayed(Wave->Duration+.1f);
}

namespace {
struct FTVText final : FCanvasTextItem {
    using FCanvasTextItem::FCanvasTextItem;
    using FCanvasTextItem::GetTextSize;
};
FVector RiderPoint(const alpin::State& S){return FVector(S.x,S.y,S.z)*100.;}
FString RaceClock(double Seconds){
    int32 Ms=FMath::RoundToInt(Seconds*1000.);
    return FString::Printf(TEXT("%d:%02d.%03d"),Ms/60000,(Ms/1000)%60,Ms%1000);
}
}
void AAlpinRacer::TVCamera(){
    const FVector Pos=RiderPoint(Shown);
    const FVector F(std::cos(Shown.yaw),std::sin(Shown.yaw),0);
    const FVector Side(-F.Y,F.X,0);
    auto View=[&](FVector Eye,FVector Focus,float Fov){
        const double Ground=alpin::height(Eye.X*.01,Eye.Y*.01);
        Eye.Z=FMath::Max(Eye.Z,Ground*100.+105.);
        Camera->SetWorldLocationAndRotation(Eye,(Focus-Eye).Rotation());
        Camera->SetFieldOfView(Fov);
    };
    if(Shot==4){
        const FVector Eye=Pos+F*134.+FVector(0,0,155.-36.*Shown.tuck);
        View(Eye,Eye+F*1300.+FVector(0,0,Shown.body.rotation.axes.front.y*1300.-80.),94.f);
        return;
    }
    const Run& Frames=ReferenceReplay?ReferenceFrames:Previous;
    if(Shot==3&&Mode==Phase::Replay&&!Frames.empty()){
        // Repeatable cuts anchored to the tape. A fixed panning camera every
        // other shot, with a higher tracking camera between positions.
        constexpr int Span=alpin::Hz*4;
        const int Cut=Shown.tick/Span;
        const int Mid=FMath::Min(Cut*Span+Span/2,int32(Frames.size())-1);
        const auto& A=Frames[Mid];
        if(Cut%2&&FVector::DistSquared(Pos,RiderPoint(A))<FMath::Square(8500.)){
            const FVector L(-std::sin(A.yaw),std::cos(A.yaw),0);
            FVector Eye=RiderPoint(A)+L*(Cut%4==1?1090.:-1090.)+FVector(0,0,660.);
            const FVector Focus=Pos+FVector(0,0,90.);
            const float Lens=FMath::Clamp(float(2.*FMath::RadiansToDegrees(std::atan2(510.,FVector::Distance(Focus,Eye)))),10.f,53.f);
            // Reject a piste crest between the virtual camera and the athlete.
            bool Clear=true;
            for(int I=1;I<12;++I){
                const auto P=FMath::Lerp(Focus,Eye,I/12.);
                if(P.Z<alpin::height(P.X*.01,P.Y*.01)*100.+35.){Clear=false;break;}
            }
            if(Clear){View(Eye,Focus,Lens);return;}
        }
    }
    const double Sweep=std::sin(Shown.total()*.48);
    View(Pos-F*1170.+Side*(520.*Sweep)+FVector(0,0,950.),Pos+F*380.+FVector(0,0,25.),62.f);
}

void AAlpinHUD::DrawBroadcast(const AAlpinRacer& R,const FString& Venue){
    using namespace alpin::tv;
    using P=AAlpinRacer::Phase;
    const auto& S=R.Shown;
    const bool Replay=R.Mode==P::Replay;
    const auto& RunFrames=Replay?(R.ReferenceReplay?R.ReferenceFrames:R.Previous):R.LiveTrail;
    if(S.tick<0||S.tick>=int32(RunFrames.size()))return;
    FString Opponent;
    const auto& Rival=R.TVOpponent(Opponent);
    const auto Match=sample(Rival,S.done?alpin::Finish:S.distance());
    const bool Duel=Match.index>=0;
    const double Delta=S.total()-Match.time;
    const int32 GapMS=FMath::RoundToInt(Delta*1000.);
    const float K=FMath::Min(Canvas->SizeX/1440.f,Canvas->SizeY/860.f);
    if(K<=0)return;
    const float W=Canvas->SizeX/K,H=Canvas->SizeY/K;
    const FLinearColor Navy(.003f,.012f,.038f,.92f),Blue(.012f,.049f,.119f,.95f),
        Snow(1,1,1),Mist(.56f,.71f,.88f),Aqua(.035f,.80f,.99f),Lime(.23f,1.f,.49f),
        Red(1.f,.19f,.13f),Amber(1.f,.60f,.055f);
    auto Tint=[&](double D){return FMath::Abs(D)<.0005?Snow:D<0?Lime:Red;};
    auto Box=[&](float X,float Y,float B,float T,FLinearColor C){DrawRect(C,X*K,Y*K,B*K,T*K);};
    auto Rule=[&](float X,float Y,float X2,float Y2,FLinearColor C,float Size){DrawLine(X*K,Y*K,X2*K,Y2*K,C,K*Size);};
    auto Text=[&](FString T,float X,float Y,float Scale,FLinearColor C,float MaxWidth=0.f,bool Right=false){
        const float Size=FMath::Max(9.f,FMath::RoundToFloat(14.f*K*Scale));
        const auto Face=FCoreStyle::GetDefaultFontStyle(Scale>=.9f?TEXT("Bold"):TEXT("Regular"),Size);
        // UE Canvas queries the UFont cache type even with a Slate face.
        // CoreStyle supplies a composite font, which has no UFont object.
        auto* Font=GEngine->GetLargeFont();
        if(!Font)return;
        FTVText Item(FVector2D::ZeroVector,FText::FromString(T),Font,C);
        Item.SlateFontInfo=Face;
        const double TW=Item.GetTextSize(1.f).X;
        if(MaxWidth>0&&TW>MaxWidth*K)Item.Scale=FVector2D(1.,1.)*(MaxWidth*K/TW);
        Item.Position=FVector2D(FMath::RoundToDouble(X*K-(Right?TW*Item.Scale.X:0.)),FMath::RoundToDouble(Y*K));
        Canvas->DrawItem(Item);
    };
    const auto SplitInfo=lastSplit(RunFrames,Rival,S);
    // Project the two trajectories from the actual world positions. Omit
    // discontinuities from falls and resets; never reveal future player inputs.
    if(R.Lines&&!S.done){
        auto Path=[&](const Run& Track,int At,int To,FLinearColor C){
            // Keep the graphic clear of the skier, even in a telephoto shot.
            FVector2D Feet,Head;
            const bool InView=PlayerOwner->ProjectWorldLocationToScreen(RiderPoint(S),Feet,true)
                &&PlayerOwner->ProjectWorldLocationToScreen(RiderPoint(S)+FVector(0,0,180),Head,true);
            const double Gap=InView?FMath::Max(13.*K,FVector2D::Distance(Feet,Head)*.57):0.;
            FVector2D Last;
            bool Had=false;
            for(int I=FMath::Max(0,At-180);I<=To;I+=3){
                const auto& A=Track[I];
                FVector2D Screen;
                FVector Point=RiderPoint(A);
                if(!A.grounded)Point.Z=alpin::height(A.x,A.y)*100.;
                if(A.crashed||A.resetIn>0||!PlayerOwner->ProjectWorldLocationToScreen(Point+FVector(0,0,5),Screen,true)
                    ||Screen.X<0||Screen.Y<0||Screen.X>Canvas->SizeX||Screen.Y>(H-70)*K
                    ||(InView&&FVector2D::Distance(Screen,(Feet+Head)*.5)<Gap)){Had=false;continue;}
                if(Had&&FVector2D::Distance(Last,Screen)<K*170.){
                    const double Len=FVector2D::Distance(Last,Screen);
                    if(Len>.1){
                        const auto Pad=(Screen-Last)*(.65/Len);
                        DrawLine(Last.X-Pad.X,Last.Y-Pad.Y,Screen.X+Pad.X,Screen.Y+Pad.Y,C,K*4.5f);
                    }
                }
                Last=Screen;Had=true;
            }
        };
        if(Duel)Path(Rival,Match.index,FMath::Min(Match.index+145,int32(Rival.size())-1),Amber);
        Path(RunFrames,S.tick,S.tick,Aqua);
    }
    if(R.ClassicTV&&!R.BoardVisible){
        if(!RacingMode::Legacy()&&!alpin::Original){
            DrawModernBroadcast(R,Venue);
            return;
        }
        const bool Finish=S.done||R.Mode==P::Result;
        const bool Start=S.total()<5.5&&!Finish;
        const bool Timing=SplitInfo.number&&S.total()-SplitInfo.time<4.8&&!Finish;
        const FLinearColor Cobalt(.008f,.083f,.36f,.97f),Scarlet(.81f,.018f,.03f),
            Green(.002f,.34f,.106f),Paper(.92f,.965f,1.f,.98f),Ink(.003f,.014f,.054f);
        const float Left=48,Right=W-48;
        // The replay clock drives all transitions, including pause and seeking.
        auto Slide=[](double Age){
            const double T=FMath::Clamp(Age/.28,0.,1.);
            return float(32.*(1.-T)*(1.-T));
        };
        const FString Name=Replay&&R.ReferenceReplay?FString(TEXT("TRAININGSPILOT")):R.Alias.Left(30).ToUpper();
        FString Model;
        FParse::Value(FCommandLine::Get(),TEXT("Rider="),Model);
        const FString Bib=RacingMode::Legacy()?TEXT("1"):Model.Equals(TEXT("Sport"),ESearchCase::IgnoreCase)?TEXT("7"):
            Model.Equals(TEXT("Woman"),ESearchCase::IgnoreCase)?TEXT("12"):Model.Equals(TEXT("Alpin"),ESearchCase::IgnoreCase)?TEXT("–"):TEXT("1");
        const TCHAR* Status=R.ReplayPaused?TEXT("PAUSE"):Replay?(R.Slow?TEXT("0,25x"):R.ReferenceReplay?TEXT("DEMO"):TEXT("REPLAY")):TEXT("LIVE");
        if(R.Mode!=P::Result){
            Box(Left,43,98,36,Replay?Cobalt:Scarlet);
            Text(Status,Left+13,48,1.f,Snow,75);
            Box(Left+98,43,340,36,Navy);
            Text(Venue,Left+111,48,.94f,Snow,314);
            Box(Left,79,438,3,Aqua);
        }
        if(Finish||Start||Timing){
            const float X=R.Mode==P::Result?Right-586:Left;
            const float Y=R.Mode==P::Result?H-250:H-158+Slide(Finish?1.:Timing?S.total()-SplitInfo.time:S.total());
            const float B=586;
            Box(X,Y,B,34,Cobalt);
            Text(Finish?TEXT("ZIEL"):Timing?FString::Printf(TEXT("ZWISCHENZEIT   %d"),SplitInfo.number):FString(TEXT("ABFAHRT    /    START")),X+14,Y+5,.96f,Snow,295);
            Text(FString::Printf(TEXT("TOR   %02d / %02d"),S.next,alpin::GateCount),X+B-14,Y+5,.93f,Snow,170,true);
            Box(X,Y+34,69,55,Scarlet);
            Text(Bib,X+48,Y+41,1.42f,Snow,39,true);
            Box(X+69,Y+34,B-69,55,Paper);
            Text(Name,X+84,Y+44,1.31f,Ink,282);
            Text(Finish?RaceClock(S.total()):Timing?RaceClock(SplitInfo.time):TEXT("SKI DOWNHILL LEGENDS"),X+B-14,Y+44,Start&&!Timing?.91f:1.28f,Ink,187,true);
            const bool Compared=Timing?SplitInfo.duel:Duel;
            if((Timing||Finish)&&Compared){
                const double Gap=Timing?SplitInfo.delta:Delta;
                Box(X+69,Y+89,B-219,35,Navy);
                Text(Opponent,X+84,Y+94,.92f,Snow,330);
                Box(X+B-150,Y+89,150,35,FMath::Abs(Gap)<.0005?Cobalt:Gap<0?Green:Scarlet);
                Text(FString::Printf(TEXT("%+.3f"),Gap),X+B-14,Y+92,1.08f,Snow,125,true);
            }
        }
        if(!Finish){
            const float X=Right-253,Y=H-140;
            Box(X+38,Y,215,35,Cobalt);
            Text(FString::Printf(TEXT("%.1f km/h"),S.measuredSpeed()*3.6),Right-14,Y+4,1.02f,Snow,185,true);
            Box(X,Y+35,253,60,Navy);
            Box(X,Y+35,7,60,Scarlet);
            Text(RaceClock(S.total()),Right-14,Y+38,1.95f,Snow,220,true);
            if(S.resetIn>0)Text(FString::Printf(TEXT("Zurück in %.1f s"),S.resetIn),W*.5f-80,48,1.12f,Amber);
            if(!Start&&!Timing){
                const auto Air=recentJump(RunFrames,S.tick);
                if(Air.first>=0){
                    Box(Left,H-101,313,56,Navy);
                    Box(Left,H-101,6,56,Aqua);
                    Text(S.tick>Air.last?TEXT("LANDUNG"):TEXT("SPRUNG"),Left+16,H-85,.96f,Snow);
                    Text(FString::Printf(TEXT("%.1f m"),Air.length),Left+295,H-94,1.43f,Snow,145,true);
                }
            }
        }
        return;
    }
    if(!R.ClassicTV&&(R.Mode==P::Result||S.done)&&!R.BoardVisible){
        const int Rows=FMath::Min(10,splitCount());
        const float X=W-564,Y=H-215-Rows*34;
        Box(X,Y,532,100+Rows*34,Navy);
        Box(X,Y,532,4,Aqua);
        Text(Duel?TEXT("ZIEL   /   ")+Opponent:TEXT("ZIEL   /   EINZELLAUF"),X+18,Y+13,1.08f,Aqua,280);
        Text(RaceClock(S.total()),X+510,Y+10,1.36f,Snow,190,true);
        Text(TEXT("MESSPUNKT"),X+18,Y+53,.87f,Mist);
        Text(TEXT("ZEIT"),X+228,Y+53,.87f,Mist,95,true);
        Text(TEXT("GESAMT"),X+367,Y+53,.87f,Mist,100,true);
        Text(TEXT("SEKTOR"),X+510,Y+53,.87f,Mist,100,true);
        for(int I=0;I<Rows;++I){
            const int Id=I==Rows-1?splitCount()-1:I;
            const auto M=split(RunFrames,Rival,S,Id);
            const float V=Y+81+I*34;
            if(I%2==0)Box(X,V-2,532,32,Blue);
            Text(I==Rows-1?TEXT("ZIEL"):FString::Printf(TEXT("Z %02d"),Id+1),X+18,V,1.f,Snow);
            Text(RaceClock(M.time),X+228,V,1.f,Snow,145,true);
            Text(Duel?FString::Printf(TEXT("%+.3f"),M.delta):TEXT("-"),X+367,V,1.f,Tint(M.delta),122,true);
            Text(Duel?FString::Printf(TEXT("%+.3f"),M.sector):TEXT("-"),X+510,V,1.f,Tint(M.sector),122,true);
        }
        if(!Replay)return;
    }
    if(R.ClassicTV)return;
    const TCHAR* Cameras[]={TEXT("VERFOLGUNG"),TEXT("NAH"),TEXT("DROHNE"),TEXT("TV-REGIE"),TEXT("ONBOARD")};
    const FString Status=S.done?TEXT("ZIEL"):R.ReplayPaused?TEXT("PAUSE"):Replay?
        (R.Slow?TEXT("0,25x"):R.ReferenceReplay?TEXT("DEMO"):TEXT("REPLAY")):TEXT("LIVE");
    Box(32,32,476,87,Navy);
    Box(32,32,106,38,Replay?Aqua:Red);
    Text(Status,44,37,1.08f,Navy,86);
    Text(Venue,153,39,.94f,Snow,340);
    Text(RaceClock(S.total()),47,73,1.58f,Snow,194);
    Text(FString::Printf(TEXT("%s   /   %s"),RacingMode::Legacy()?TEXT("LEGACY"):TEXT("MODERN"),Cameras[R.Shot]),493,84,.87f,Mist,243,true);
    Box(W-362,32,330,104,Navy);
    Text(FString::Printf(TEXT("%.1f"),S.measuredSpeed()*3.6),W-345,36,2.f,Snow,157);
    Text(TEXT("km/h"),W-211,53,1.03f,Aqua);
    Text(FString::Printf(TEXT("MAX %.0f"),S.top*3.6),W-48,55,.9f,Mist,88,true);
    const auto Load=loads(RunFrames,S.tick);
    Text(Load.valid?FString::Printf(TEXT("%+.1f m/s²     %.1f g"),Load.accel,Load.g):TEXT("MESSUNG ..."),W-344,96,.94f,Snow,174);
    Text(FString::Printf(TEXT("TOR %02d/%02d"),S.next,alpin::GateCount),W-48,96,.95f,Aqua,118,true);
    if(S.resetIn>0){
        Box(W*.5f-131,44,262,52,Navy);
        Text(FString::Printf(TEXT("Zurück in %.1f s"),S.resetIn),W*.5f-112,54,1.16f,Amber);
    }
    if(SplitInfo.number&&!S.done&&S.total()-SplitInfo.time<4.2){
        Box(32,222,397,94,Navy);
        Box(32,222,5,94,Aqua);
        Text(FString::Printf(TEXT("Z %02d   /   %s"),SplitInfo.number,*RaceClock(SplitInfo.time)),49,233,1.14f,Snow);
        if(SplitInfo.duel){
            Text(FString::Printf(TEXT("%+.3f s"),SplitInfo.delta),410,233,1.14f,Tint(SplitInfo.delta),135,true);
            Text(FString::Printf(TEXT("SEKTOR   %+.3f s"),SplitInfo.sector),49,272,1.f,Tint(SplitInfo.sector));
        }else Text(TEXT("ZWISCHENZEIT"),49,272,.92f,Mist);
    }
    const auto JumpInfo=recentJump(RunFrames,S.tick);
    if(JumpInfo.first>=0&&!S.done){
        const auto Other=matchingJump(Rival,RunFrames[JumpInfo.first].distance());
        const float Y=H-326;
        Box(32,Y,395,Other.first>=0?125:91,Navy);
        Box(32,Y,5,Other.first>=0?125:91,Amber);
        Text(S.tick>JumpInfo.last?TEXT("LANDUNG"):TEXT("IN DER LUFT"),49,Y+10,1.05f,Amber);
        Text(FString::Printf(TEXT("%.1f m"),JumpInfo.length),408,Y+4,1.5f,Snow,155,true);
        Text(FString::Printf(TEXT("%.2f s Flug    /    %.2f m Höhe"),JumpInfo.air,JumpInfo.height),49,Y+51,1.02f,Snow,355);
        if(Other.first>=0)Text(FString::Printf(TEXT("%s    %.1f m   /   %.2f s"),*Opponent,Other.length,Other.air),49,Y+88,.91f,Mist,355);
    }
    const float Y=H-181;
    Box(32,Y,510,108,Navy);
    Box(32,Y,5,108,Duel?Tint(Delta):Aqua);
    Text(Duel?FString::Printf(TEXT("DUELL    %s    /    %s"),GapMS==0?TEXT("GLEICH"):GapMS<0?TEXT("1."):TEXT("2."),*Opponent):
        TEXT("EINZELLAUF   /   TEMPO"),48,Y+9,.91f,Mist,280);
    Text(Duel?FString::Printf(TEXT("%+.3f s"),Delta):FString::Printf(TEXT("%.2f s Flug"),S.flyTime),525,Y+5,1.24f,Duel?Tint(Delta):Snow,187,true);
    // Rolling 12 s trace. The zero line stays fixed as the range expands.
    double Series[97]={},Peak=Duel?.1:45.;
    int Count=0;
    for(int I=96;I>=0;--I){
        const int Id=S.tick-I*alpin::Hz/8;
        if(Id<0)continue;
        const auto& A=RunFrames[Id];
        const auto B=sample(Rival,A.distance());
        const double V=Duel&&B.index>=0?A.total()-B.time:Duel?0:A.measuredSpeed();
        Series[Count++]=V;Peak=FMath::Max(Peak,FMath::Abs(V));
    }
    const float Base=Y+(Duel?72:96);
    Rule(49,Base,525,Base,Mist,1.f);
    for(int I=1;I<Count;++I){
        const float X=525-(Count-I-1)*4.95f;
        const float Scale=float((Duel?-25.:50.)/Peak);
        Rule(X-4.95f,Base-Scale*Series[I-1],X,Base-Scale*Series[I],Duel?Tint(Series[I]):Aqua,3.f);
    }
    if(!S.done){
        Box(W-362,Y+14,330,94,Navy);
        Text(FString::Printf(TEXT("FEHLER %d    /    SPRÜNGE %d"),S.misses,S.jumps),W-346,Y+24,.9f,Mist,300);
        if(Duel){
            const double Kmh=(S.measuredSpeed()-Match.speed)*3.6;
            Text(FString::Printf(TEXT("%+.1f km/h"),Kmh),W-346,Y+59,1.14f,Tint(-Kmh),150);
            Text(FString::Printf(TEXT("ZIEL ~ %s"),*RaceClock(FMath::Max(0.,Rival.back().total()+Delta))),W-47,Y+62,.87f,Snow,150,true);
        }else Text(FString::Printf(TEXT("FLUGZEIT   %.2f s"),S.flyTime),W-346,Y+57,1.1f,Aqua);
    }
    Box(32,H-63,W-64,37,Navy);
    Box(32,H-68,W-64,5,Blue);
    Box(32,H-68,(W-64)*float(fraction(S.distance())),5,Aqua);
    for(int I=0;I<splitCount()-1;++I)Box(30+(W-64)*float(fraction(splitAt(I))),H-72,4,13,Snow);
    Text(Replay?TEXT("C  Kamera     P  Pause / Weiter     Y  Zeitlupe     J  Sprung     ENTER  Fahren     H  TV     F8  TV-Stil"):
        TEXT("C  Kamera     G  Geist     P  Pause     R  Neustart     H  TV"),46,H-57,.87f,Snow,840);
    Text(R.Lines?(Duel?TEXT("I  SPUR  /"):TEXT("I   SPUR")):TEXT("I   SPUR AUS"),W-532,H-57,.87f,Aqua);
    if(R.Lines&&Duel)Text(Opponent,W-425,H-57,.87f,Amber,154);
    Text(Replay?TEXT("V   REPLAY"):R.Radio?TEXT("M   FUNK AN"):TEXT("M   FUNK AUS"),W-48,H-57,.87f,Mist,164,true);
}
