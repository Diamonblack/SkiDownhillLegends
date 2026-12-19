#include "AlpinMode.h"
#include "Core/RaceTV.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "TextureResource.h"

namespace {
using namespace alpin::tv;
using Color=FLinearColor;
const Color Paper(.99f,.99f,1.f,.96f), Ink(.025f,.026f,.029f), Grey(.134f,.14f,.15f);
const Color Blue(.002f,.107f,.222f), Sky(.012f,.32f,.64f), Green(.001f,.36f,.001f), Red(.73f,.011f,.023f);

int Centis(double T){return FMath::RoundToInt(T*100.);}
FString ClockText(int CS,bool Running=false){
    const int Sec=CS/100;
    const FString Whole=Sec>=60?FString::Printf(TEXT("%d:%02d"),Sec/60,Sec%60):FString::FromInt(Sec);
    return Whole+(Running?FString::Printf(TEXT(".%d"),CS/10%10):FString::Printf(TEXT(".%02d"),CS%100));
}
FString GapText(int CS){
    return FString::Printf(TEXT("%s%d.%02d"),CS<0?TEXT("-"):CS>0?TEXT("+"):TEXT(""),FMath::Abs(CS)/100,FMath::Abs(CS)%100);
}
Color GapColor(int CS){return CS<0?Green:CS>0?Red:Blue;}
float Reveal(double Age){
    const float T=FMath::Clamp(float(Age/.32),0.f,1.f);
    return T*T*(3.f-2.f*T);
}

struct FTimingText : FCanvasTextItem {
    using FCanvasTextItem::FCanvasTextItem;
    using FCanvasTextItem::GetTextSize;
};

// Positions are in 1080p design pixels. Backgrounds are vertex-coloured so
// the fades, thin shadows and angled markers don't require external textures.
struct FTimingGraphics {
    UCanvas& Surface;
    float K;
    TArray<FCanvasUVTri> Geometry;

    void Triangle(FVector2D A,FVector2D B,FVector2D C,Color CA,Color CB,Color CC){
        auto& T=Geometry.AddDefaulted_GetRef();
        T.V0_Pos=A*K;T.V1_Pos=B*K;T.V2_Pos=C*K;
        T.V0_Color=CA;T.V1_Color=CB;T.V2_Color=CC;
    }
    void Flush(){
        if(Geometry.IsEmpty())return;
        if(Surface.DefaultTexture&&Surface.DefaultTexture->GetResource()){
            FCanvasTriangleItem Item(Geometry,Surface.DefaultTexture->GetResource());
            Item.BlendMode=SE_BLEND_Translucent;
            Surface.DrawItem(Item);
        }
        Geometry.Reset();
    }
    void Gradient(float X,float Y,float W,float H,Color A,Color B,bool Vertical=false){
        const FVector2D TL(X,Y),TR(X+W,Y),BL(X,Y+H),BR(X+W,Y+H);
        Triangle(TL,TR,BR,A,Vertical?A:B,B);
        Triangle(TL,BR,BL,A,B,Vertical?B:A);
    }
    void Bar(float X,float Y,float W,float H,Color C,float FadeLeft=0,float FadeRight=0){
        Color Clear=C;Clear.A=0;
        if(FadeLeft>0)Gradient(X,Y,FadeLeft,H,Clear,C);
        Gradient(X+FadeLeft,Y,W-FadeLeft-FadeRight,H,C,C);
        if(FadeRight>0)Gradient(X+W-FadeRight,Y,FadeRight,H,C,Clear);
        Gradient(X+FadeLeft,Y+H,W-FadeLeft-FadeRight,7,Color(0,0,0,.24f),Color::Transparent,true);
    }
    // X is the left, centre or right anchor as selected by Align.
    float Label(const FString& Value,float X,float Y,float Points,Color C,float Width,
                float Align=.5f,FName Weight=TEXT("Bold"),bool Measure=false){
        if(Value.IsEmpty())return 0;
        FTimingText Item(FVector2D::ZeroVector,FText::FromString(Value),GEngine->GetLargeFont(),C);
        Item.SlateFontInfo=FCoreStyle::GetDefaultFontStyle(Weight,FMath::Max(7.f,FMath::RoundToFloat(Points*K)));
        const FVector2D Size=Item.GetTextSize(1.f);
        if(Size.X<=0)return 0;
        const double Scale=FMath::Min(1.,Width*K/Size.X);
        if(!Measure){
            Flush();
            Item.Scale=FVector2D(Scale,Scale);
            Item.Position=FVector2D(FMath::RoundToDouble(X*K-Align*Size.X*Scale),
                                    FMath::RoundToDouble(Y*K-.5*Size.Y*Scale));
            Surface.DrawItem(Item);
        }
        return float(Size.X*Scale/K);
    }
    void Name(const FString& Value,float X,float Y,float Width,bool Right=false){
        FString First,Last;
        if(!Value.Split(TEXT(" "),&First,&Last,ESearchCase::CaseSensitive,ESearchDir::FromEnd))Last=Value;
        const float BoldWidth=Label(Last,0,0,29,Ink,Width,.5f,TEXT("Bold"),true);
        const float LightWidth=Label(First,0,0,29,Ink,Width,.5f,TEXT("Light"),true);
        const float Gap=First.IsEmpty()?0.f:12.f;
        const float Fit=FMath::Min(1.f,(Width-Gap)/FMath::Max(1.f,BoldWidth+LightWidth));
        const float Left=Right?X-Gap-(BoldWidth+LightWidth)*Fit:X;
        Label(First,Left,Y,29*Fit,Ink,LightWidth*Fit,0,TEXT("Light"));
        Label(Last,Left+LightWidth*Fit+Gap,Y,29*Fit,Ink,BoldWidth*Fit,0);
    }
    void Chevron(float X,float Y,float H,Color C){
        const float Half=H*.5f;
        for(int Sign:{-1,1}){
            const FVector2D A(X,Y+Sign*Half),B(X+10,Y),D(X+10,Y+Sign*Half),E(X+20,Y);
            Triangle(A,B,D,C,C,C);Triangle(B,D,E,C,C,C);
        }
    }
    void GapPanel(float X,float Y,float W,int CS){
        const Color C=GapColor(CS);
        const Color Bottom(C.R*.54f,C.G*.54f,C.B*.54f);
        Gradient(X+16,Y,W-16,54,C,Bottom,true);
        Triangle({X,Y+27},{X+16,Y},{X+16,Y+54},(C+Bottom)*.5f,C,Bottom);
        Label(GapText(CS),X+81,Y+27,29,Color::White,132);
    }
    void Flag(float X,float Y,float H,const FString& Nation){
        const float W=H*1.52f;
        const bool Horizontal=Nation==TEXT("AUT")||Nation==TEXT("GER");
        const Color Stripes[]={Nation==TEXT("ITA")?Color(.001f,.25f,.082f):Nation==TEXT("FRA")?Blue:
            Nation==TEXT("GER")?Color::Black:Red,Nation==TEXT("GER")?Red:Color::White,
            Nation==TEXT("GER")?Color(1,.59f,0):Red};
        for(int I=0;I<3;++I){
            if(Horizontal)Gradient(X,Y+I*H/3,W,H/3,Stripes[I],Stripes[I]);
            else Gradient(X+I*W/3,Y,W/3,H,Stripes[I],Stripes[I]);
        }
    }
    void Speed(float X,float Y,double Kmh){
        // A 250-degree dial. The unfilled rim is white.
        const double Value=FMath::Clamp(Kmh/140.,0.,1.);
        auto Point=[&](double T,double Radius){
            const double A=FMath::DegreesToRadians(145.+250.*T);
            return FVector2D(X+Radius*std::cos(A),Y+Radius*std::sin(A));
        };
        for(int I=0;I<96;++I){
            const double A=I/96.,B=(I+1)/96.;
            const Color C=A<Value?Ink:Paper;
            Triangle(Point(A,59),Point(A,72),Point(B,72),C,C,C);
            Triangle(Point(A,59),Point(B,72),Point(B,59),C,C,C);
            Triangle({X,Y},Point(A,59),Point(B,59),Color(1,1,1,.65f),Color(1,1,1,.25f),Color(1,1,1,.25f));
        }
        Label(FString::Printf(TEXT("%.1f"),Kmh),X,Y+4,28,Ink,112);
        Label(TEXT("km/h"),X,Y+33,18,Ink,84,.5f,TEXT("Regular"));
    }
};
}

void AAlpinHUD::DrawModernBroadcast(const AAlpinRacer& R,const FString& Venue){
    using P=AAlpinRacer::Phase;
    using namespace alpin::tv;
    const auto& S=R.Shown;
    const bool Replay=R.Mode==P::Replay,Demo=Replay&&R.ReferenceReplay;
    const auto& Tape=Replay?(Demo?R.ReferenceFrames:R.Previous):R.LiveTrail;
    FString Opponent;
    const auto& Rival=R.TVOpponent(Opponent);
    const float K=FMath::Min(Canvas->SizeX/1920.f,Canvas->SizeY/1080.f);
    if(K<=0||!GEngine->GetLargeFont())return;
    FTimingGraphics G{*Canvas,K,{}};
    const float W=Canvas->SizeX/K,H=Canvas->SizeY/K,Y=H-166;
    const double Now=S.total();
    const FString Name=Demo?FString(TEXT("TRAININGSPILOT")):R.Alias.TrimStartAndEnd().Left(30).ToUpper();
    static const FString Bib=[](){
        FString Model;
        FParse::Value(FCommandLine::Get(),TEXT("Rider="),Model);
        return FString(Model.Equals(TEXT("Sport"),ESearchCase::IgnoreCase)?TEXT("7"):
            Model.Equals(TEXT("Woman"),ESearchCase::IgnoreCase)?TEXT("12"):
            Model.Equals(TEXT("Alpin"),ESearchCase::IgnoreCase)?TEXT("–"):TEXT("1"));
    }();
    // Cosmetic team colours, independent of the player's account and the course.
    static const FString Nation=[](){
        FString Code;
        FParse::Value(FCommandLine::Get(),TEXT("Nation="),Code);
        Code.ToUpperInline();
        return Code==TEXT("AUT")||Code==TEXT("FRA")||Code==TEXT("GER")?Code:FString(TEXT("ITA"));
    }();

    if(R.Mode==P::Result){
        G.Bar(0,66,1030,46,Paper,0,94);
        G.Label(R.HasRecord?TEXT("NEUE BESTZEIT"):TEXT("ZIEL"),74,89,22,Blue,206,0);
        G.Label(TEXT("ENTER  Neustart      V  Replay      U  Einreichen      L  Cup"),296,89,20,Ink,614,0);
        if(R.Analysis.sector>=0){
            G.Bar(60,112,664,40,Blue,48,68);
            G.Label(FString::Printf(TEXT("F   Abschnitt %d ansehen     +%.3f s"),R.Analysis.sector+1,R.Analysis.loss),
                    122,132,19,Paper,500,0);
        }
    }else if(Replay&&!S.done&&(R.ReplayPaused||R.Slow)){
        G.Bar(0,66,312,43,Blue,0,72);
        G.Label(R.ReplayPaused?TEXT("PAUSE"):TEXT("0,25×"),90,87,23,Paper,140,0);
    }
    if(S.resetIn>0){
        G.Bar(W*.5f-216,60,432,50,Paper,58,58);
        G.Label(FString::Printf(TEXT("Zurück in %.1f s"),S.resetIn),W*.5f,85,25,Ink,300);
    }

    if(Now<4.8&&!S.done){
        const float X=-1050*(1-Reveal(Now)*Reveal(4.8-Now));
        G.Bar(X,Y,907,54,Paper,0,140);
        G.Flag(X+176,Y,54,Nation);
        G.Label(Bib,X+130,Y+27,37,Ink,74);
        G.Name(Name,X+274,Y+27,350);
        G.Label(Nation,X+694,Y+27,28,Ink,100,.5f,TEXT("Light"));
        G.Bar(X+165,Y+54,889,46,Sky,96,116);
        G.Label(Venue,X+275,Y+77,25,Paper,650,0);
        return;
    }

    const int Count=splitCount();
    const auto Last=lastSplit(Tape,Rival,S);
    const double Age=Now-Last.time;
    const bool Hold=Last.number>0&&!S.done&&Age<3.65;
    const bool AtFinish=Last.number==Count-1;
    const int Next=FMath::Min(Last.number,Count-1);
    // Estimate a four-second approach without looking ahead in the player's tape.
    const double ToLine=(splitAt(Next)-S.distance())/FMath::Max(8.,S.measuredSpeed());
    const float Approach=Hold?0.f:Reveal(4.3-ToLine);
    const bool FinishPanel=S.done||(AtFinish&&Approach>0);
    const auto Reference=sample(Rival,splitAt(Next));

    // Completed splits stack upwards. Transfer the newest reading from the
    // main clock into the stack once its freeze frame has elapsed.
    if(!FinishPanel){
        const int Visible=Last.number-(Hold?1:0);
        for(int I=0;I<Visible;++I){
            const auto Mark=split(Tape,Rival,S,I);
            const int Gap=Centis(Mark.time)-Centis(Mark.time-Mark.delta);
            const float X=W-218+(I==Visible-1?218*(1-Reveal(Now-Mark.time-3.65)):0);
            const float Top=H-391-(Visible-1-I)*45;
            G.Bar(X+5,Top,202,42,Paper,0,68);
            G.Chevron(X,Top+21,42,Mark.duel?GapColor(Gap):Blue);
            G.Label(Mark.duel?GapText(Gap):ClockText(Centis(Mark.time)),X+85,Top+21,24,Ink,127);
        }
    }
    if(!S.done&&(!Replay||Hold)){
        const double Speed=Hold?sample(Tape,splitAt(Last.number-1)).speed:S.measuredSpeed();
        G.Speed(W*.5f,H-153,Speed*3.6);
    }

    if(Hold){
        const int Time=Centis(Last.time),Gap=Time-Centis(Last.time-Last.delta);
        const float X=W-230+170*(1-Reveal(Age)*Reveal(3.65-Age));
        G.Bar(X-258,Y,W-X+258,54,Paper,112);
        G.Label(ClockText(Time),X-15,Y+27,29,Ink,146,1);
        if(Last.duel)G.GapPanel(X,Y,W-X,Gap);
        else G.Label(FString::Printf(TEXT("Z %d"),Last.number),X+72,Y+27,26,Blue,115);
        return;
    }

    const int RunningCS=FMath::FloorToInt(Now*100.+1e-6);
    if(!FinishPanel){
        const float Extra=356*Approach;
        G.Bar(W-378-Extra,Y,378+Extra,54,Paper,150);
        if(Approach>.01f)G.Name(Name,W-269,Y+27,330*Approach,true);
        G.Label(ClockText(RunningCS,true),W-116,Y+27,30,Ink,145,1);
        if(Approach>0&&Reference.index>=0){
            const float X=W-345*Approach;
            G.Bar(X,Y+58,345,46,Paper,116);
            G.Label(ClockText(Centis(Reference.time)),X+200,Y+81,24,Grey,158);
        }
        return;
    }

    const bool Duel=Reference.index>=0&&!Rival.empty()&&Rival.back().done;
    const int Time=Centis(Now),Other=Centis(Reference.time),Gap=Time-Other;
    const bool Ranked=S.done&&Duel;
    const float End=W-(Ranked?318:268);
    const float X=End-684;
    const float Start=X+(S.done?0.f:574*(1-Approach));
    G.Bar(Start,Y,W-Start,54,Paper,110);
    if(Start<X+68){
        G.Flag(X+158,Y,54,Nation);
        G.Label(Bib,X+104,Y+27,37,Ink,68);
    }
    if(Start<X+470)G.Name(Name,X+572,Y+27,FMath::Min(315.f,X+506-Start),true);
    G.Label(Nation,X+636,Y+27,27,Ink,87,.5f,TEXT("Light"));
    if(!Ranked){
        G.Label(ClockText(S.done?Time:RunningCS,!S.done),W-112,Y+27,29,Ink,146,1);
        if(Duel){
            G.Bar(W-703,Y+57,703,46,Paper,118,68);
            G.Label(Opponent.ToUpper(),W-277,Y+80,24,Grey,296,1);
            G.Label(ClockText(Other),W-112,Y+80,24,Grey,154,1);
        }
        return;
    }

    G.Label(Gap>0?TEXT("2"):TEXT("1"),W-296,Y+27,36,Blue,48);
    G.GapPanel(W-258,Y,258,Gap);
    G.Bar(W-370,Y+57,370,46,Paper,70,64);
    G.Label(ClockText(Time),W-175,Y+80,25,Grey,165);

    // Measure the trailing skier's distance to their finish crossing at the
    // winner's time. Interpolate the two neighbouring simulation samples.
    const Run& Trailer=Gap<0?Rival:Tape;
    const double WinTime=FMath::Min(Now,Reference.time);
    const auto It=std::lower_bound(Trailer.begin(),Trailer.end(),WinTime,
        [](const alpin::State& Frame,double T){return Frame.total()<T;});
    if(Gap!=0&&It!=Trailer.begin()&&It!=Trailer.end()){
        auto Point=[](const alpin::State& Frame){return FVector(Frame.x,Frame.y,Frame.z);};
        const auto& Prev=*(It-1);
        const double Alpha=(WinTime-Prev.total())/FMath::Max(.000001,It->total()-Prev.total());
        const double Metres=FVector::Distance(FMath::Lerp(Point(Prev),Point(*It),Alpha),Point(Trailer.back()));
        G.Bar(W-370,Y-46,370,46,Paper,70,64);
        G.Label(FString::Printf(TEXT("%+.2f m"),Gap<0?-Metres:Metres),W-175,Y-23,25,Grey,211);
    }

    // Only rank the two runs actually measured, never fabricate a Cup field.
    for(int I=0;I<2;++I){
        const bool Player=(I==0)==(Gap<=0);
        const float Top=H-153+I*45;
        G.Bar(0,Top,590,43,Player?Color(.65f,.87f,.99f,.96f):Paper,70,84);
        if(Player){
            G.Chevron(56,Top+21,29,Blue);
            G.Flag(141,Top,43,Nation);
        }
        G.Label(I&&Gap?TEXT("2"):TEXT("1"),110,Top+21,27,Blue,48);
        G.Label(Player?Name:Opponent.ToUpper(),216,Top+21,21,Player?Blue:Ink,186,0);
        G.Label(I&&Gap?GapText(FMath::Abs(Gap)):ClockText(FMath::Min(Time,Other)),
                516,Top+21,21,Player?Blue:Ink,110,1);
    }
}
