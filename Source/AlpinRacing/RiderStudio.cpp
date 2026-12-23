#include "RiderStudio.h"
#include "AlpinMode.h"
#include "RacerVisual.h"
#include "SkiVisual.h"
#include "RacingMode.h"
#include "Components/PointLightComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace RiderUI {
using S=FRiderStudio;
constexpr const TCHAR* Models[]={TEXT("SC16Rider"),TEXT("SC16Sport"),TEXT("SC16Woman")};
constexpr const TCHAR* Keys[]={TEXT("Classic"),TEXT("Sport"),TEXT("Woman")};
constexpr const TCHAR* Variants[]={TEXT("male0"),TEXT("male1"),TEXT("female0")};
constexpr const TCHAR* Rows[]={TEXT("Modell"),TEXT("Gesicht"),TEXT("Hautton"),TEXT("Bart"),
    TEXT("Rennanzug"),TEXT("Muster"),TEXT("Helm"),TEXT("Brillenglas"),TEXT("Brillenband"),TEXT("Handschuhe"),TEXT("Skischuhe")};
constexpr int32 Sizes[]={3,4,6,4,10,3,10,10,10,10,10};
constexpr const TCHAR* Colors[]={TEXT("Original"),TEXT("Gletscher"),TEXT("Kobalt"),TEXT("Koralle"),
    TEXT("Smaragd"),TEXT("Sonnenrot"),TEXT("Gold"),TEXT("Violett"),TEXT("Schnee"),TEXT("Graphit")};
const FColor Swatches[]={{126,146,157},{10,205,225},{30,78,211},{250,49,82},{4,150,106},
    {253,89,13},{255,183,16},{133,66,213},{240,247,254},{35,43,59}};
const FLinearColor Tones[]={{1,1,1},{1.19f,1.14f,1.1f},{1.05f,.85f,.72f},{.78f,.56f,.40f},{.47f,.29f,.19f},{.24f,.13f,.095f}};
static_assert(UE_ARRAY_COUNT(Rows)==S::Count&&UE_ARRAY_COUNT(Sizes)==S::Count);
static_assert(UE_ARRAY_COUNT(Swatches)==UE_ARRAY_COUNT(Colors)&&UE_ARRAY_COUNT(Colors)==Sizes[S::Suit]);
FString Choice(int32 Row,int32 Id){
    static const TCHAR* Bodies[]={TEXT("Classic"),TEXT("Sport"),TEXT("Athletin")};
    static const TCHAR* Faces[]={TEXT("Zum Modell"),TEXT("Classic"),TEXT("Sport"),TEXT("Athletin")};
    static const TCHAR* Skin[]={TEXT("Original"),TEXT("Hell"),TEXT("Warm"),TEXT("Bronze"),TEXT("Braun"),TEXT("Dunkel")};
    static const TCHAR* Beard[]={TEXT("Zum Gesicht"),TEXT("Rasiert"),TEXT("Leicht"),TEXT("Stoppeln")};
    static const TCHAR* Patterns[]={TEXT("Standard"),TEXT("Streifen"),TEXT("Kontrast")};
    switch(Row){
        case S::Model:return Bodies[Id];
        case S::Face:return Faces[Id];
        case S::Skin:return Skin[Id];
        case S::Beard:return Beard[Id];
        case S::Pattern:return Patterns[Id];
        default:return Colors[Id];
    }
}
int32 ModelIndex(const UPoseableMeshComponent* Mesh){
    const FString Name=Mesh->GetSkinnedAsset()->GetName();
    for(int32 I=0;I<UE_ARRAY_COUNT(Models);++I)if(Name==Models[I])return I;
    return INDEX_NONE;
}
template<class T> T* Asset(const FString& Path){
    return LoadObject<T>(nullptr,*(Path+TEXT(".")+FPaths::GetCleanFilename(Path)),nullptr,LOAD_NoWarn);
}
UTexture2D* Map(const FString& Name){
    return Asset<UTexture2D>(TEXT("/Game/SC16Rider/Remaster2027/Textures/T_2027_")+Name);
}
UMaterialInstanceDynamic* Material(UPoseableMeshComponent* Mesh,const TCHAR* Kind){
    auto* Parent=Asset<UMaterialInterface>(FString(TEXT("/Game/Alpine/RiderStudio/M_Studio"))+Kind);
    return Parent?UMaterialInstanceDynamic::Create(Parent,Mesh):nullptr;
}

// Resolve everything first. A missing texture must leave the visible rider intact.
bool Dress(UPoseableMeshComponent* Mesh,const S::FLook& Look){
    const auto& V=Look.Value;
    const auto& Slots=Mesh->GetSkinnedAsset()->GetMaterials();
    const FString Variant=Variants[V[S::Model]];
    struct FPart {S::Field Field; const TCHAR* Prefix; const TCHAR* Texture;};
    static const FPart Parts[]={{S::Suit,TEXT("RaceSuit"),TEXT("Suit")},{S::Helmet,TEXT("Helmet"),TEXT("Helmet")},
        {S::Lens,TEXT("Visor"),nullptr},{S::Strap,TEXT("GoggleStrap"),TEXT("Strap")},
        {S::Gloves,TEXT("Gloves"),TEXT("Glove")},{S::Boots,TEXT("Boots"),TEXT("Boot")}};
    TMap<int32,UMaterialInterface*> Changes;
    for(int32 I=0;I<Slots.Num();++I){
        auto* Base=Slots[I].MaterialInterface.Get();
        if(!Base)continue;
        const FString Id=Base->GetName();
        if(Id.StartsWith(TEXT("M_2027_Face_"))){
            if(!V[S::Skin]&&!V[S::Face]&&!V[S::Beard]){
                auto* Original=Asset<UMaterialInterface>(TEXT("/Game/SC16Rider/Remaster2027/Materials/M_RaceSkin_")+Variant);
                Changes.Add(I,Original?Original:Base);
            }else{
                const int32 Portrait=V[S::Face]?V[S::Face]-1:V[S::Model];
                auto* Face=Material(Mesh,TEXT("Skin"));
                auto* Texture=Map(FString(TEXT("Face_"))+Variants[Portrait]+TEXT("_D"));
                if(!Face||!Texture)return false;
                const float Beard[]={Portrait==0?1.f:Portrait==1?.42f:0.f,0.f,.44f,1.4f};
                Face->SetTextureParameterValue(TEXT("Portrait"),Texture);
                Face->SetVectorParameterValue(TEXT("Tone"),Tones[V[S::Skin]]);
                Face->SetScalarParameterValue(TEXT("Beard"),Beard[V[S::Beard]]);
                Changes.Add(I,Face);
            }
        }
        for(const auto& Part:Parts){
            if(!Id.StartsWith(FString(TEXT("M_2027_"))+Part.Prefix+TEXT("_")))continue;
            const int32 Color=V[Part.Field];
            const int32 Stripe=Part.Field==S::Suit?V[S::Pattern]:0;
            if(!Color&&!Stripe){Changes.Add(I,Base);break;}
            const auto Dye=FLinearColor::FromSRGBColor(Swatches[Color]);
            if(Part.Field==S::Lens){
                auto* Lens=Material(Mesh,TEXT("Lens"));
                if(!Lens)return false;
                Lens->SetVectorParameterValue(TEXT("Mirror"),Dye);
                Changes.Add(I,Lens);
            }else{
                const FString Tex=FString(Part.Texture)+TEXT("_");
                const bool Special=Part.Field==S::Suit||Part.Field==S::Boots;
                auto* Fabric=Material(Mesh,Special?Part.Prefix:TEXT("Fabric"));
                auto* Print=Map(Tex+Variant+TEXT("_D"));
                auto* Weave=Map(Tex+TEXT("N"));
                auto* Finish=Map(Tex+TEXT("R"));
                if(!Fabric||!Print||!Weave||!Finish)return false;
                Fabric->SetTextureParameterValue(TEXT("Print"),Print);
                if(!Special){
                    Fabric->SetTextureParameterValue(TEXT("Weave"),Weave);
                    Fabric->SetTextureParameterValue(TEXT("Finish"),Finish);
                }
                Fabric->SetVectorParameterValue(TEXT("DyeColor"),Dye);
                Fabric->SetScalarParameterValue(TEXT("Stripe"),float(Stripe));
                Changes.Add(I,Fabric);
            }
            break;
        }
    }
    if(Changes.Num()!=UE_ARRAY_COUNT(Parts)+1)return false;
    for(const auto& Change:Changes)Mesh->SetMaterial(Change.Key,Change.Value);
    return true;
}
}

FString FRiderStudio::FLook::Encode()const{
    FString Text=TEXT("R1/");
    for(uint8 Id:Value)Text.AppendChar(TCHAR('0'+Id));
    return Text;
}
bool FRiderStudio::FLook::Decode(const FString& Text){
    if(Text.Len()!=3+Count||!Text.StartsWith(TEXT("R1/"),ESearchCase::CaseSensitive))return false;
    FLook Next;
    for(int32 I=0;I<Count;++I){
        const int32 N=int32(Text[3+I])-'0';
        if(N<0||N>=RiderUI::Sizes[I])return false;
        Next.Value[I]=uint8(N);
    }
    if(Next.Value[Pattern]&&!Next.Value[Suit])return false;
    *this=Next;
    return true;
}
void FRiderStudio::FLook::Change(int32 Row,int32 Delta){
    const int32 N=RiderUI::Sizes[Row];
    Value[Row]=uint8((Value[Row]+N+Delta)%N);
    if(Row==Pattern&&Value[Pattern]&&!Value[Suit])Value[Suit]=2;
    if(Row==Suit&&!Value[Suit])Value[Pattern]=0;
}
void FRiderStudio::FLook::Shuffle(){
    FRandomStream Random{int32(FPlatformTime::Cycles())};
    for(int32 I=0;I<Count;++I)Value[I]=uint8(Random.RandRange(0,RiderUI::Sizes[I]-1));
    if(!Value[Suit])Value[Suit]=2;
    Value[Strap]=Value[Gloves]=Value[Helmet];
    Value[Boots]=Value[Suit];
}
bool FRiderStudio::Read(){
    FString Text;
    const int64 Size=IFileManager::Get().FileSize(*Path);
    if(Size<=0||Size>64||!FFileHelper::LoadFileToString(Text,*Path)||!Draft.Decode(Text))return false;
    Committed=Draft;
    return true;
}
bool FRiderStudio::Write(){
    const FString Temp=Path+TEXT(".tmp");
    if(!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true)||
       !FFileHelper::SaveStringToFile(Draft.Encode(),*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)||
       !IFileManager::Get().Move(*Path,*Temp,true,false,false,true))return false;
    Committed=Draft;
    return true;
}

bool AAlpinRacer::ApplyOutfit(){
    const int32 Target=Studio->Draft.Value[FRiderStudio::Model];
    if(RiderUI::ModelIndex(Athlete)==Target){
        if(!RiderUI::Dress(Athlete,Studio->Draft))return false;
        if(!RacingMode::SourceOnly())BindRiderEffects();
        return true;
    }
    FAlpinMotionBank Next;
    auto* NewMesh=CreateRacerVisual(this,Next,RiderUI::Keys[Target]);
    if(!NewMesh)return false;
    if(!RiderUI::Dress(NewMesh,Studio->Draft)){
        NewMesh->DestroyComponent();return false;
    }
    Athlete->DestroyComponent();
    Athlete=NewMesh;
    Motions=MoveTemp(Next);
    if(!RacingMode::SourceOnly())BindRiderEffects();
    return true;
}

void AAlpinRacer::PrepareStudio(){
    const int32 Id=RiderUI::ModelIndex(Athlete);
    if(Id==INDEX_NONE)return;
    Studio=MakeShared<FRiderStudio>();
    auto& Editor=*Studio;
    Editor.Initial.Value[FRiderStudio::Model]=uint8(Id);
    Editor.Committed=Editor.Draft=Editor.Initial;
    Editor.Path=FPaths::ProjectSavedDir()/TEXT("Profiles")/(FString(RiderUI::Keys[Id])+TEXT(".look"));
    // Reproducible tests and reference captures never depend on the personal profile.
    if(CaptureRun||FParse::Param(FCommandLine::Get(),TEXT("AlpinSmoke")))return;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("RiderStudioCapture"))){
        Editor.Capture=1;Editor.Open=true;
        Editor.Draft.Decode(TEXT("R1/01213128193"));
        Editor.Row=FRiderStudio::Suit;
        if(!ApplyOutfit())Editor.Error=TEXT("Vorschau nicht verfügbar");
        return;
    }
#endif
    if(Editor.Read()){
        if(!ApplyOutfit()){
            Editor.Committed=Editor.Draft=Editor.Initial;
            Message=TEXT("Fahrerprofil nicht verfügbar. Standardmodell aktiv.");
        }else UE_LOG(LogTemp,Display,TEXT("RIDER_STUDIO_LOADED %s"),*Editor.Draft.Encode());
    }
    Editor.Open=Mode==Phase::Ready&&FParse::Param(FCommandLine::Get(),TEXT("AlpinStudio"));
}

void AAlpinRacer::PreviewRider(){
    const auto& Edit=*Studio;
    PlaceRacer(0,&Live);
    const FVector Head=Athlete->GetSocketLocation(TEXT("hls_1_c"));
    const FVector Feet=(Athlete->GetSocketLocation(TEXT("frs_l"))+Athlete->GetSocketLocation(TEXT("frs_r")))*.5;
    const FVector Center=Edit.Portrait?Head+FVector(3,0,-4):(Head+Feet)*.5;
    int32 Width=0,Height=0;
    CastChecked<APlayerController>(GetController())->GetViewportSize(Width,Height);
    const double Ratio=Height>0?double(Width)/Height:16./9.;
    const double Distance=(Edit.Portrait?92.:295.)*FMath::Max(1.3,Ratio);
    const double Rad=FMath::DegreesToRadians(Edit.Angle)+Live.yaw;
    const FVector Front(FMath::Cos(Rad),FMath::Sin(Rad),0.);
    const FVector Eye=Center+Front*Distance+FVector(0,0,Edit.Portrait?5.:40.);
    const FVector Right=FVector::CrossProduct(FVector::UpVector,-Front);
    const FVector Target=Center-Right*Distance*.156;
    Camera->SetWorldLocationAndRotation(Eye,(Target-Eye).Rotation());
    Camera->SetFieldOfView(44.f);
    if(!StudioLight){
        StudioLight=NewObject<UPointLightComponent>(this);
        StudioLight->SetMobility(EComponentMobility::Movable);
        StudioLight->SetIntensityUnits(ELightUnits::Candelas);
        StudioLight->SetIntensity(9.5f);
        StudioLight->SetAttenuationRadius(345.f);
        StudioLight->SetCastShadows(false);
        StudioLight->SetupAttachment(GetRootComponent());
        StudioLight->RegisterComponent();
    }
    StudioLight->SetWorldLocation(Head+Front*167.-Right*60.+FVector(0,0,45));
}

bool AAlpinRacer::StudioControls(TFunctionRef<bool(FKey)> Hit,float Spin){
    auto& Edit=*Studio;
    if(!Edit.Open){
        if(!Hit(EKeys::X)||BoardVisible)return false;
        Edit.Open=true;Edit.Error.Reset();Edit.Draft=Edit.Committed;
    }else if(Hit(EKeys::Escape)||Hit(EKeys::X)||Hit(EKeys::BackSpace)){
        Edit.Draft=Edit.Committed;
        if(ApplyOutfit()){Edit.Open=false;Edit.Error.Reset();}
        else Edit.Error=TEXT("Modell fehlt");
    }else if(Hit(EKeys::Enter)){
        if(Edit.Write()){Edit.Open=false;Edit.Error.Reset();Message=TEXT("Fahrer gespeichert");}
        else Edit.Error=TEXT("Speichern fehlgeschlagen");
    }else{
        const int32 Step=int32(Hit(EKeys::Down))-int32(Hit(EKeys::Up));
        const int32 Delta=int32(Hit(EKeys::Right))-int32(Hit(EKeys::Left));
        Edit.Row=(Edit.Row+Step+FRiderStudio::Count)%FRiderStudio::Count;
        if(Hit(EKeys::C))Edit.Portrait=!Edit.Portrait;
        Edit.Angle=FMath::UnwindDegrees(Edit.Angle+Spin*GetWorld()->GetDeltaSeconds()*72.f);
        const auto Last=Edit.Draft;
        if(Hit(EKeys::R))Edit.Draft=Edit.Initial;
        else if(Hit(EKeys::SpaceBar))Edit.Draft.Shuffle();
        else if(Delta)Edit.Draft.Change(Edit.Row,Delta);
        if(FMemory::Memcmp(Last.Value,Edit.Draft.Value,sizeof(Last.Value))!=0){
            Edit.Error.Reset();
            if(!ApplyOutfit()){Edit.Draft=Last;Edit.Error=TEXT("Ausstattung fehlt");}
        }
    }
    // Consume this frame, including the Enter used to save. Keep no steering
    // transitions from the UI in the 100 Hz input queue.
    TimedControls.releaseAll();
    return true;
}

bool AAlpinRacer::EditRider(APlayerController* PC){
    const float Spin=float(PC->IsInputKeyDown(EKeys::E))-float(PC->IsInputKeyDown(EKeys::Q));
    if(!StudioControls([PC](FKey Key){return PC->WasInputKeyJustPressed(Key);},Spin))return false;
    auto& Edit=*Studio;
    if(!Edit.Open){
        if(StudioLight){StudioLight->DestroyComponent();StudioLight=nullptr;}
        return true;
    }
    PreviewRider();
#if !UE_BUILD_SHIPPING
    if(Edit.Capture>0&&!FScreenshotRequest::IsScreenshotRequested()){
#if WITH_EDITOR
        if(Edit.Capture==15)FAssetCompilingManager::Get().FinishAllCompilation();
#endif
        if(Edit.Capture==100||Edit.Capture==170){
            const FString Path=FPaths::ProjectSavedDir()/TEXT("Test")/
                (Edit.Portrait?TEXT("RiderPortrait.png"):TEXT("RiderStudio.png"));
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(Path),true,false);
        }
        if(Edit.Capture==110){Edit.Portrait=true;Edit.Row=FRiderStudio::Face;}
        if(++Edit.Capture>183)FPlatformMisc::RequestExit(false);
    }
#endif
    return true;
}


void AAlpinHUD::DrawStudio(const FRiderStudio& Studio){
    using S=FRiderStudio;
    const float K=FMath::Min(Canvas->SizeX/1440.f,Canvas->SizeY/850.f);
    const float W=Canvas->SizeX/K,H=Canvas->SizeY/K,Y=(H-782.f)*.5f;
    const FLinearColor Ink(.006f,.016f,.038f,.96f),Text(.92f,.96f,1.f),Muted(.47f,.62f,.72f),
        Ice(.04f,.88f,.8f),Active(.025f,.14f,.19f),Line(.065f,.12f,.17f);
    auto Box=[&](float X,float Top,float Width,float Height,FLinearColor Color){
        DrawRect(Color,X*K,(Y+Top)*K,Width*K,Height*K);
    };
    auto Write=[&](const FString& Str,float X,float Top,float Size,FLinearColor Color){
        DrawText(Str,Color,X*K,(Y+Top)*K,GEngine->GetLargeFont(),K*Size*1.25f,false);
    };
    Box(38,0,532,782,Ink);Box(38,0,76,4,Ice);
    Write(TEXT("MODERN     /     FAHRER-EDITOR"),64,20,.89f,Ice);
    Write(TEXT("Mein Rennprofil"),62,50,1.76f,Text);
    Write(TEXT("Alle Änderungen sind rein optisch."),64,104,.92f,Muted);
    for(int32 I=0;I<S::Count;++I){
        const bool Pick=I==Studio.Row;
        const int32 V=Studio.Draft.Value[I];
        const float Top=148.f+I*43.f;
        if(Pick){Box(48,Top,512,41,Active);Box(48,Top,4,41,Ice);}
        else Box(64,Top,476,1,Line);
        Write(RiderUI::Rows[I],68,Top+6,1.03f,Pick?Ice:Text);
        if(Pick){Write(TEXT("<"),272,Top+6,1.f,Ice);Write(TEXT(">"),529,Top+6,1.f,Ice);}
        if(I>=S::Suit&&I!=S::Pattern&&V)
            Box(304,Top+12,16,16,FLinearColor::FromSRGBColor(RiderUI::Swatches[V]));
        Write(RiderUI::Choice(I,V),330,Top+6,.99f,Pick?Text:Muted);
    }
    Box(64,631,476,1,Line);
    Write(TEXT("↑ ↓   Auswahl       ← →   Ändern       Leertaste   Zufall"),65,648,.88f,Text);
    Write(TEXT("Q / E   Drehen       C   Zoom       R   Standard"),65,680,.88f,Muted);
    Box(64,724,230,39,Ice);
    Write(TEXT("ENTER   Speichern"),78,731,.94f,Ink);
    Write(TEXT("X   Verwerfen"),327,731,.94f,Text);
    Box(W-310,0,272,42,Ink);
    Write(Studio.Portrait?TEXT("02   /   PORTRÄT"):TEXT("01   /   GESAMTANSICHT"),W-291,9,.86f,Text);
    if(!Studio.Error.IsEmpty()){
        Box(596,0,430,45,Ink);
        Write(Studio.Error,612,8,1.f,FLinearColor(1.f,.32f,.1f));
    }
}

#if !UE_BUILD_SHIPPING
bool AAlpinRacer::TestStudio(const FString& ReferencePath){
    using S=FRiderStudio;
    if(!Studio||ReferenceFrames.empty()||RaceSkis.Num()!=4||RacePoles.Num()!=2)return false;
    auto& Edit=*Studio;
    S::FLook Invalid;
    if(Invalid.Decode(TEXT("R1/99999999999"))||Invalid.Decode(TEXT("R1/0"))||
        Invalid.Decode(TEXT("R2/00000000000"))||Invalid.Decode(TEXT("R1/0000000000x")))return false;
    for(int32 Row=0;Row<S::Count;++Row){
        S::FLook L;
        L.Change(Row,-1);
        if(L.Value[Row]!=RiderUI::Sizes[Row]-1)return false;
        L.Change(Row,1);
        if(L.Value[Row]!=0)return false;
    }
    const auto Before=Tape;
    const auto Profile=Edit.Path;
    Edit.Path=FPaths::ProjectSavedDir()/TEXT("Test")/(FGuid::NewGuid().ToString()+TEXT(".look"));
    auto Press=[this](FKey Key){
        return StudioControls([Key](FKey K){return K==Key;},0.f);
    };
    if(Press(EKeys::Enter)||!Press(EKeys::X)||!Edit.Open)return false;
    Press(EKeys::Down);Press(EKeys::Right);Press(EKeys::C);
    if(Edit.Row!=S::Face||Edit.Draft.Value[S::Face]!=1||!Edit.Portrait)return false;
    Press(EKeys::X);
    if(Edit.Open||Edit.Draft.Encode()!=Edit.Initial.Encode()||Edit.Read())return false;
    Press(EKeys::X);Press(EKeys::Right);Press(EKeys::Enter);
    if(Edit.Open||!Edit.Read()||Edit.Committed.Value[S::Face]!=1||Countdown!=0.)return false;
    Press(EKeys::X);Press(EKeys::R);
    if(Edit.Draft.Encode()!=Edit.Initial.Encode())return false;
    Press(EKeys::Escape);
    if(Edit.Open||Edit.Draft.Value[S::Face]!=1)return false;
    UE_LOG(LogTemp,Display,TEXT("RIDER_STUDIO_CONTROLS OK"));
    FString Data;
    if(!FFileHelper::LoadFileToString(Data,*ReferencePath))return false;
    for(int32 Model=0;Model<3;++Model){
        Edit.Draft.Decode(TEXT("R1/01213128193"));
        Edit.Draft.Value[S::Model]=uint8(Model);
        if(!ApplyOutfit()||RiderUI::ModelIndex(Athlete)!=Model||Motions.Num()!=10||
           Athlete->GetCollisionEnabled()!=ECollisionEnabled::NoCollision||Athlete->GetGenerateOverlapEvents())return false;
        int32 Colored=0;
        for(int32 Slot=0;Slot<Athlete->GetNumMaterials();++Slot){
            auto* MID=Cast<UMaterialInstanceDynamic>(Athlete->GetMaterial(Slot));
            if(MID&&MID->Parent&&MID->Parent->GetName().StartsWith(TEXT("M_Studio")))++Colored;
        }
        UE_LOG(LogTemp,Display,TEXT("RIDER_STUDIO_CHECK model=%d slots=%d frost=%d wind=%d"),Model,Colored,FrostMats.Num(),WindMats.Num());
        if(!RacingMode::SourceOnly()&&(FrostMats.Num()<2||WindMats.Num()!=2))return false;
        if(Colored!=7||!Edit.Write())return false;
        const auto Expected=Edit.Draft.Encode();
        Edit.Draft=Edit.Initial;
        if(!Edit.Read()||Edit.Draft.Encode()!=Expected)return false;
        alpin::State Result;
        std::vector<alpin::State> Frames;
        if(!alpin::replay(TCHAR_TO_UTF8(*Data),Result,&Frames)||Frames.size()!=ReferenceFrames.size())return false;
        // Exercise the same history lookup as replay, including the first
        // contact tick and direct seeks back into a landing or edge change.
        TGuardValue<Phase> ReplayMode(Mode,Phase::Replay);
        TGuardValue<bool> UseReference(ReferenceReplay,true);
        const FName Joints[]={TEXT("hls_1_c"),TEXT("bkn_c"),TEXT("kni_l"),TEXT("kni_r"),
            TEXT("elb_1_l"),TEXT("elb_1_r"),TEXT("ctrl_stk_l"),TEXT("ctrl_stk_r")};
        FVector Last[UE_ARRAY_COUNT(Joints)]{};
        double MaxStep=0.;
        int32 WorstTick=0;
        FName WorstJoint;
        FSkiChecks Contacts;
        double WidestStart=0.,LongestOutside=0.,MaxCompression=0.;
        int32 Touch=-100;
        double BeforeTouch=0.;
        TArray<TArray<FTransform>> Samples;
        for(size_t I=0;I<Frames.size();++I){
            const auto& A=Frames[I];
            const auto& B=ReferenceFrames[I];
            if(A.x!=B.x||A.y!=B.y||A.z!=B.z||A.speed!=B.speed||A.time!=B.time||
               A.tick!=B.tick||A.next!=B.next||A.contacts!=B.contacts||A.misses!=B.misses||A.grounded!=B.grounded)return false;
            PlaceRacer(0,&A);
            if(!Athlete->IsVisible()||!Athlete->GetComponentTransform().IsValid())return false;
            Contacts.Sample(Athlete,A,RaceSkis[0],RaceSkis[1]);
            for(const auto& Pole:RacePoles){
                if(!Pole->IsVisible()||!Pole->GetComponentTransform().IsValid()||
                   !FMath::IsNearlyEqual(Pole->GetComponentScale().Z,1.18,.0001))return false;
            }
            const FVector Feet=(Athlete->GetSocketLocation(TEXT("frs_l"))+Athlete->GetSocketLocation(TEXT("frs_r")))*.5;
            const auto Rotation=Athlete->GetComponentQuat();
            const auto Local=[&](FName Name){
                return Rotation.UnrotateVector(Athlete->GetSocketLocation(Name)-Feet);
            };
            const FVector LH=Local(TEXT("frs_l")),RH=Local(TEXT("frs_r"));
            if(A.tick<2*alpin::Hz)WidestStart=FMath::Max(WidestStart,LH.X-RH.X);
            const FVector Pelvis=Local(TEXT("bkn_c"));
            // +X is left on the rig. Skip the edge change until the
            // pelvis is actually on the inside of the new turn.
            if(A.grounded&&FMath::Abs(A.steer)>.48&&Pelvis.X*A.steer<0.&&A.measuredSpeed()>25.){
                const double Reach=A.steer>0.?FVector::Distance(Local(TEXT("hft_l")),LH):
                                              FVector::Distance(Local(TEXT("hft_r")),RH);
                LongestOutside=FMath::Max(LongestOutside,Reach);
            }
            // Pair the last airborne sample with its own landing window.
            if(!A.grounded)BeforeTouch=Pelvis.Z;
            else{
                if(I>0&&!Frames[I-1].grounded)Touch=A.tick;
                if(A.tick-Touch<=20)MaxCompression=FMath::Max(MaxCompression,BeforeTouch-Pelvis.Z);
            }
            for(int32 J=0;J<UE_ARRAY_COUNT(Joints);++J){
                const FVector P=Local(Joints[J]);
                if(P.ContainsNaN())return false;
                if(I>0 && FVector::Distance(P,Last[J])>MaxStep){
                    MaxStep=FVector::Distance(P,Last[J]);WorstTick=int32(I);WorstJoint=Joints[J];
                }
                Last[J]=P;
            }
            if(I%100==0)Samples.Add(Athlete->BoneSpaceTransforms);
        }
        UE_LOG(LogTemp,Display,TEXT("RIDER_RANGE model=%d start_span_cm=%.2f outside_cm=%.2f landing_drop_cm=%.2f"),
            Model,WidestStart,LongestOutside,MaxCompression);
        UE_LOG(LogTemp,Display,TEXT("RIDER_MOTION model=%d step_cm=%.3f frame=%d joint=%s seeks=%d"),
            Model,MaxStep,WorstTick,*WorstJoint.ToString(),Samples.Num());
        // Catch discontinuities larger than 10 cm per 10 ms in boot space.
        if(!Contacts.Valid()||MaxStep>10.)return false;
        for(int32 K=Samples.Num()-1;K>=0;--K){
            PlaceRacer(0,&Frames[K*100]);
            const auto& Bones=Athlete->BoneSpaceTransforms;
            for(int32 J=0;J<Bones.Num();++J)
                if(!Bones[J].IsValid()||!Bones[J].Equals(Samples[K][J],.0001))return false;
        }
        UE_LOG(LogTemp,Display,TEXT("RIDER_STUDIO_PASS model=%d slots=%d frames=%d gates=%d ms=%d"),Model,Colored,int32(Frames.size()),Result.next,alpin::millis(Result));
    }
    IFileManager::Get().Delete(*Edit.Path);
    Edit.Path=Profile;
    Edit.Draft=Edit.Committed=Edit.Initial;
    if(!ApplyOutfit()||Tape!=Before||Mode!=Phase::Ready||Countdown!=0.||Live.tick!=0)return false;
    PlaceRacer(0,&Live);
    UE_LOG(LogTemp,Display,TEXT("RIDER_STUDIO_TEST OK"));
    return true;
}
#endif
