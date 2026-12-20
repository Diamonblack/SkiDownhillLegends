#include "AlpinMode.h"
#include "RacingMode.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <wincrypt.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

void AAlpinRacer::LoadCup(){
    if(RacingMode::Legacy())return;
    // The launcher stores URL and session in one user-bound DPAPI envelope.
    // Never combine a persisted token with an address from the command line.
    const FString Root=FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"))/TEXT("SkiDownhillLegends");
    FString Endpoint;
    if(FFileHelper::LoadFileToString(Endpoint,*(Root/TEXT("cup.url"))))Url=Endpoint.TrimStartAndEnd();
#if PLATFORM_WINDOWS
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*(Root/TEXT("cup.session")))||Bytes.IsEmpty())return;
    DATA_BLOB Input{DWORD(Bytes.Num()),Bytes.GetData()},Plain{};
    if(!CryptUnprotectData(&Input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&Plain))return;
    const FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Plain.pbData),int32(Plain.cbData));
    FString Data(Decoded.Length(),Decoded.Get());
    LocalFree(Plain.pbData);
    TArray<FString> Fields;Data.ParseIntoArrayLines(Fields);
    if(Fields.Num()==4&&Fields[0]==Url&&Fields[3].Len()==64){
        Alias=Fields[2];CupToken=Fields[3];
    }
#endif
}

FString AAlpinRacer::EventPath() const{
    const auto Key=alpin::Practice?alpin::competitionKey(*alpin::Practice):std::string("Sonnenjoch");
    const FString CourseKey=UTF8_TO_TCHAR(Key.c_str());
    return Url+TEXT("/v2/")+CourseKey+(Daily?TEXT("/daily/"):TEXT("/open/"));
}

void AAlpinRacer::Cup(const FString& Route){
    if(Driver||RacingMode::Legacy()){Message=TEXT("Cup nur im Modus Modern");return;}
    const bool Start=Route==TEXT("start"),Mark=Route==TEXT("mark"),Post=Route==TEXT("run");
    if(Start&&(CupToken.IsEmpty()||CaptureRun))return;
    if(Mark&&CupTicket.IsEmpty())return;
    if(Post){
        if(!Live.done||Tape.empty()||Submitting)return;
        if(CupToken.IsEmpty()){Message=TEXT("Im Spielmenü beim Online-Cup anmelden");return;}
        if(CupTicket.IsEmpty()){Message=TEXT("Kein gültiger Cup-Start · erneut fahren");return;}
        if(PendingMarks){QueueSubmit=true;Message=TEXT("Zielprüfung läuft …");return;}
        Submitting=true;
    }
    if(Url!=TEXT("http://127.0.0.1:18755")&&!Url.StartsWith(TEXT("https://"))){
        Message=TEXT("Cup-Adresse ungültig");return;
    }
    const int32 Serial=EventSerial;
    const auto Request=FHttpModule::Get().CreateRequest();
    Request->SetTimeout(10.f);
    Request->SetHeader(TEXT("User-Agent"),TEXT("SkiDownhillLegends/SC8 (Windows; Online Cup)"));
    Request->SetURL(EventPath()+Route);
    Request->SetVerb(Start||Mark||Post?TEXT("POST"):TEXT("GET"));
    if(!CupToken.IsEmpty())Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+CupToken);
    if(Mark||Post)Request->SetHeader(TEXT("X-Cup-Ticket"),CupTicket);
    if(Start||Mark||Post){
        Request->SetHeader(TEXT("Content-Type"),TEXT("application/octet-stream"));
        if(Mark){
            Request->SetHeader(TEXT("X-Cup-Tick"),FString::FromInt(Live.tick));
            ++PendingMarks;
        }
        const int32 Offset=Mark?MarkedBytes:0;
        Request->SetContentAsString(UTF8_TO_TCHAR(Tape.c_str()+Offset));
        if(Mark)MarkedBytes=int32(Tape.size());
    }else Message=TEXT("Cup wird geladen …");
    Request->OnProcessRequestComplete().BindWeakLambda(this,[this,Route,Serial,Start,Mark,Post](FHttpRequestPtr,FHttpResponsePtr R,bool Ok){
        if(Serial!=EventSerial)return;
        if(Mark)--PendingMarks;
        if(Post)Submitting=false;
        const int32 Code=Ok&&R.IsValid()?R->GetResponseCode():0;
        if(Code>0&&R->GetHeader(TEXT("X-Cup-Physics"))!=TEXT("SC8")&&(Code==200||Code==422)){
            CupTicket.Empty();QueueSubmit=false;
            Message=TEXT("Cup nutzt eine andere Fahrphysik · nur lokal");
            return;
        }
        if(Code!=200||R->GetContent().Num()>alpin::MaxTape){
            if(Start||Mark||Post){CupTicket.Empty();QueueSubmit=false;}
            if(Code==401)Message=TEXT("Online-Cup · im Menü neu anmelden");
            else if(Code==404)Message=TEXT("Noch kein Geist oder Strecke nicht verfügbar");
            else if(Code==409)Message=TEXT("Kopie oder ungültiger Cup-Start");
            else if(Code==422)Message=Mark?TEXT("Zeitprüfung fehlgeschlagen · nur lokal"):TEXT("Laufprüfung fehlgeschlagen · nur lokal");
            else if(Code==429)Message=TEXT("Zu viele Anfragen · bitte kurz warten");
            else Message=TEXT("Cup nicht erreichbar · lokale Fahrt möglich");
            return;
        }
        if(Mark){
            if(!PendingMarks&&QueueSubmit){QueueSubmit=false;Cup(TEXT("run"));}
            return;
        }
        const FString Payload=R->GetContentAsString();
        if(Start){
            if(Payload.Len()==48)CupTicket=Payload;
        }else if(Route==TEXT("board")){
            Board=Payload;BoardVisible=true;Message=TEXT("O  Führender   F6  Eigener Cup-Geist   L  Schließen");
        }else if(Route.StartsWith(TEXT("ghost"))){
            alpin::State End;
            std::vector<alpin::State> Frames;
            if(alpin::replay(TCHAR_TO_UTF8(*Payload),End,&Frames)&&(!Daily||End.daily())){
                Online=std::move(Frames);ShowGhost=true;
                CupGhostName=Route==TEXT("ghost/me")?TEXT("CUP-PB"):Daily?TEXT("TAGESSIEGER"):TEXT("WELTREKORD");
                Message=CupGhostName+TEXT(" · Geist geladen");
            }else Message=TEXT("Geist ungültig");
        }else if(Post){
            CupTicket.Empty();BoardVisible=false;
            Message=Payload.EndsWith(TEXT(" record"))?(Daily?TEXT("Neue Tagesbestzeit"):TEXT("Neuer Weltrekord")):
                Payload.EndsWith(TEXT(" personal"))?TEXT("Neue persönliche Cup-Bestzeit"):TEXT("Lauf gewertet · Bestzeit unverändert");
        }
    });
    if(!Request->ProcessRequest()){
        if(Mark||Start||Post){CupTicket.Empty();QueueSubmit=false;Submitting=false;}
        Message=TEXT("Cup nicht erreichbar");
    }
}
