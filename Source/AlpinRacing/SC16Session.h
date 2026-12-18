#pragma once
#include <cstring>
#include "Components/PoseableMeshComponent.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMemory.h"
#include "Misc/Guid.h"
#include "Math/RotationMatrix.h"

// Included by SC16World.cpp. The helper is an isolated offline scene, loaded
// from the player's own bundles. Each race has one private shared mapping.
namespace SCScene {
struct GateView {
    PMC* Mesh=nullptr;
    FVector2D Anchor;
    TArray<FVector> Rest,Normals;
    bool Changed=false;
    void Restore(){
        if(Changed)Mesh->UpdateMeshSection(0,Rest,Normals,{},{},{});
        Changed=false;
    }
};
class Session {
    static constexpr int32 Capacity=1048576;
    FPlatformMemory::FSharedMemoryRegion* Region=nullptr;
    FProcHandle Process;
    uint8* Data=nullptr;
    int32 Sequence=0,Previous=-1;
    double Pulse=0;
    bool Healthy=false,WasFalling=false;
    TStrongObjectPtr<USoundWave> Wave;
    TArray<GateView> Gates;
    struct Joint {Vec P;float X,Y,Z,W;};
    static_assert(sizeof(Joint)==28);
    static FName Bone(int32 I){
        static const FName Names[]={
            TEXT("bkn_c"),TEXT("brs_c"),TEXT("hls_1_c"),TEXT("hft_l"),TEXT("hft_r"),
            TEXT("kni_l"),TEXT("kni_r"),TEXT("slt_2_l"),TEXT("slt_2_r"),TEXT("elb_1_l"),TEXT("elb_1_r"),
            TEXT("frs_l"),TEXT("frs_r"),TEXT("ctrl_stk_l"),TEXT("ctrl_stk_r")
        };
        return Names[I];
    }
    template<class T> void Put(int32 Offset,const T& Value){FMemory::Memcpy(Data+Offset,&Value,sizeof(T));}
    template<class T> T Get(int32 Offset)const{
        T Out;FMemory::Memcpy(&Out,Data+Offset,sizeof(T));return Out;
    }
    bool Await(int32 Offset,int32 Value,double Limit,bool Drive=false){
        const double Until=FPlatformTime::Seconds()+Limit;
        const double SpinUntil=Drive?FPlatformTime::Seconds()+.0003:0.;
        while(*reinterpret_cast<volatile int32*>(Data+Offset)!=Value){
            if(FPlatformTime::Seconds()<SpinUntil){FPlatformProcess::YieldThread();continue;}
            if(FPlatformTime::Seconds()>=Until||!FPlatformProcess::IsProcRunning(Process)){
                UE_LOG(LogTemp,Error,TEXT("ALPIN_SC16_SESSION timeout or player exit, offset=%d id=%d"),Offset,Value);
                Healthy=false;
                return false;
            }
            FPlatformProcess::SleepNoStats(.0005f);
        }
        FPlatformMisc::MemoryBarrier();
        Pulse=FPlatformTime::Seconds();
        return true;
    }
    bool Request(int32 Command){
        if(!Healthy)return false;
        Put(8,Command);
        FPlatformAtomics::InterlockedExchange(reinterpret_cast<volatile int32*>(Data),++Sequence);
        return Await(4,Sequence,3.,Command==5||Command==6);
    }
    struct DriveFrame {
        Vec Position,Momentum,Spin;
        alpin::sc::Basis Axes;
        Vec Normal,Ground,Motion;
        float Posture,Distance,Lean,Slip,Grip,Landing;
        int32 Stance,Flags,Steps;
    };
    static_assert(sizeof(DriveFrame)==144);
    // A race stores only the ticks spent crashing. V/TV reuses those packets
    // verbatim, including detached equipment, without stepping PhysX again.
    struct FallFrame {Joint J[59];};
    static_assert(sizeof(FallFrame)==59*28);
    TArray<FName> Channels;
    const alpin::State* LiveState=nullptr;
    TMap<int32,FallFrame> LiveFalls,ReplayFalls;
    int32 LastFallTick=-2,FallAge=-1;
    bool Preview=false,Audit=false,PreviewLogged=false;
    TArray<uint8> PreviewInputs,AuditFrames;
    double MaxPosCM=0,MaxAngle=0;
    int32 LastContact=0;
    bool ReadChannels(){
        if(!std::memchr(Data+2048,0,512))return false;
        TArray<FString> Names;
        FString(ANSI_TO_TCHAR(reinterpret_cast<const char*>(Data+2048))).ParseIntoArray(Names,TEXT(","));
        for(const FString& Name:Names)Channels.AddUnique(FName(*Name));
        return Channels.Num()==55&&Channels[0]==Bone(0);
    }
    bool RecordPose(AActor* Owner,int32 Tick,bool Muted){
        const int32 Age=Tick==LastFallTick+1?FallAge+1:0;
        if(!Healthy||Age>220)return false;
        Put(12,Age);
        if(!Request(7))return false;
        const int32 At=Get<int32>(28);
        if(At<1280||At>Capacity-int32(sizeof(FallFrame))||Get<int32>(1124)!=Age||
           (Gates.Num()&&!Apply(Owner,!Muted)))return false;
        const FallFrame Sample=Get<FallFrame>(At);
        for(const auto& J:Sample.J){
            const FQuat Q(J.Z,J.X,J.Y,J.W);
            if(Axis(J.P).ContainsNaN()||Q.ContainsNaN()||!Q.IsNormalized())return false;
        }
        LastContact=Get<int32>(1128);
        LiveFalls.Add(Tick,Sample);LastFallTick=Tick;FallAge=Age;
        if(Audit)AuditFrames.Append(Data+At,sizeof(FallFrame));
        if(Age==0||Age==220)UE_LOG(LogTemp,Display,TEXT("ALPIN_LEGACY_FALL tick=%d age=%d bones=55 equipment=4 ground_contacts=%d"),Tick,Age,LastContact);
        WasFalling=true;Previous=Tick;
        return true;
    }
    bool Prime(const alpin::State& Shown){
        // Recreate the muscle history with exactly the driving inputs that
        // produced the selected reference state, including analog controls.
        if(Shown.tick<=0||Shown.tick>PreviewInputs.Num()/40)return false;
        for(int32 I=0;I<Shown.tick;++I){
            FMemory::Memcpy(Data+80,PreviewInputs.GetData()+I*40,40);
            Put(120,int32(1));
            if(!Request(I?6:5)||Get<int32>(1420)!=I+1)return false;
        }
        const Vec Actual=Get<Vec>(1280);
        if(FMemory::Memcmp(&Actual,&Shown.body.position,sizeof(Vec))!=0)return false;
        if(Audit){
            const FString Dir=FPaths::ProjectSavedDir()/TEXT("SCParity/FallLab");
            if(!IFileManager::Get().MakeDirectory(*Dir,true)||
               !FFileHelper::SaveArrayToFile(MakeArrayView(PreviewInputs.GetData(),Shown.tick*40),*(Dir/TEXT("input.bin"))))return false;
        }
        LiveFalls.Reset();LastFallTick=-2;FallAge=-1;
        return true;
    }
    bool DisplayPose(UPoseableMeshComponent* Model,const FallFrame& Sample,FTransform* Equipment){
        FTransform World[55];
        int32 Index[55];
        const FQuat Import=FRotator(0,-90,0).Quaternion();
        for(int32 I=0;I<59;++I){
            const auto& J=Sample.J[I];
            const FQuat Q=FQuat(J.Z,J.X,J.Y,J.W).GetNormalized();
            const FVector P=Axis(J.P)*100.;
            if(I>=55){Equipment[I-55]=FTransform(Q,P);continue;}
            Index[I]=Model->GetBoneIndex(Channels[I]);
            if(!Model->BoneSpaceTransforms.IsValidIndex(Index[I]))return false;
            World[I]=FTransform((Q*Import).GetNormalized(),P);
        }
        Model->SetWorldLocation(World[0].GetLocation(),false,nullptr,ETeleportType::TeleportPhysics);
        for(int32 I=0;I<55;++I){
            const FName Parent=Model->GetParentBone(Channels[I]);
            const int32 P=Channels.IndexOfByKey(Parent);
            if(P==INDEX_NONE&&!Parent.IsNone())return false;
            const auto& Base=P==INDEX_NONE?Model->GetComponentTransform():World[P];
            Model->BoneSpaceTransforms[Index[I]]=World[I].GetRelativeTransform(Base);
        }
        Model->MarkRefreshTransformDirty();
        Model->RefreshBoneTransforms();
        if(Audit)for(int32 I=0;I<55;++I){
            const auto Seen=Model->GetSocketTransform(Channels[I]);
            MaxPosCM=FMath::Max(MaxPosCM,FVector::Dist(Seen.GetLocation(),World[I].GetLocation()));
            MaxAngle=FMath::Max(MaxAngle,FMath::RadiansToDegrees(Seen.GetRotation().AngularDistance(World[I].GetRotation())));
        }
        return true;
    }
    int32 DriveSteps=0;
    static bool Advance(void* Ptr,alpin::State& State,alpin::sc::Control Input){
        auto& S=*static_cast<Session*>(Ptr);
        if(!S.Healthy){State.dnf=true;return false;}
        if(!State.tick){
            const auto Ski=State.values();
            S.Put(80,State.station);S.Put(84,State.weather);
            S.Put(88,Ski.turn);S.Put(92,Ski.edge);S.Put(96,Ski.glide);
            const bool Live=S.LiveState==&State;
            S.Put(120,int32(Live));
            if(Live){S.LastFallTick=-2;S.FallAge=-1;S.LiveFalls.Reset();}
            if(S.Preview)S.PreviewInputs.Reset();
            S.DriveSteps=0;
        }
        S.Put(100,State.groundAlpha);S.Put(104,Input.throttle);
        S.Put(108,Input.digital);S.Put(112,Input.analog);S.Put(116,int32(Input.press));
        if(S.Preview)S.PreviewInputs.Append(S.Data+80,40);
        if(!S.Request(State.tick?6:5)){State.dnf=true;return false;}
        const auto Frame=S.Get<DriveFrame>(1280);
        if(Frame.Steps!=++S.DriveSteps||Frame.Stance<0||Frame.Stance>2||
           Axis(Frame.Position).ContainsNaN()||Axis(Frame.Momentum).ContainsNaN()||Axis(Frame.Axes.front).ContainsNaN()){
            UE_LOG(LogTemp,Error,TEXT("ALPIN_LEGACY invalid original state, tick=%d"),State.tick);
            S.Healthy=false;State.dnf=true;return false;
        }
        auto& B=State.body;
        B.position=Frame.Position;B.momentum=Frame.Momentum;B.spin=Frame.Spin;
        B.rotation.axes=Frame.Axes;
        B.rotation.inverse=Frame.Axes.transpose();
        B.rotation.worldInv=Frame.Axes*alpin::sc::InvMoment*B.rotation.inverse;
        B.normal=Frame.Normal;B.groundPoint=Frame.Ground;B.motion=Frame.Motion;
        B.posture=Frame.Posture;B.flightLength=Frame.Distance;B.lean=Frame.Lean;
        B.slip=Frame.Slip;B.gripForce=Frame.Grip;B.landingTime=Frame.Landing;B.stance=Frame.Stance;
        B.flying=(Frame.Flags&2)!=0;B.pressing=(Frame.Flags&4)!=0;
        B.landingPredicted=(Frame.Flags&8)!=0;B.shallow=(Frame.Flags&16)!=0;
        if(S.DriveSteps==1||S.DriveSteps==300)
            UE_LOG(LogTemp,Display,TEXT("ALPIN_LEGACY integrator=Dn.N steps=%d speed=%.7f weather=%d"),S.DriveSteps,B.forwardSpeed(),State.weather);
        return (Frame.Flags&1)!=0;
    }
    static bool Solve(void* Ptr,float Station,alpin::ReturnPose& Out){
        auto& S=*static_cast<Session*>(Ptr);
        if(!S.Healthy)return false;
        S.Put(80,Station);
        if(!S.Request(2))return false;
        Out=S.Get<alpin::ReturnPose>(1152);
        return !Axis(Out.position).ContainsNaN()&&!Axis(Out.axes.front).ContainsNaN()
            &&!Axis(Out.momentum).ContainsNaN()&&!Axis(Out.ground).ContainsNaN()&&!Axis(Out.normal).ContainsNaN();
    }
    void Sound(AActor* Owner,const FVector& Location){
        if(!Owner->GetWorld()->AllowAudioPlayback())return;
        auto* Audio=NewObject<UAudioComponent>(Owner);
        Audio->SetAutoActivate(false);
        Audio->bAutoDestroy=true;
        Audio->SetupAttachment(Owner->GetRootComponent());
        Audio->SetRelativeLocation(Location);
        Audio->SetSound(Wave.Get());
        FSoundAttenuationSettings Falloff;
        Falloff.bAttenuate=true;
        Falloff.bSpatialize=true;
        // Original gate AudioSource.rolloffCustomCurve. tangents are slopes
        // per normalized unit of distance, as in FRichCurve.
        Falloff.DistanceAlgorithm=EAttenuationDistanceModel::Custom;
        FRichCurve* Curve=Falloff.CustomAttenuationCurve.GetRichCurve();
        auto AddPoint=[Curve](float T,float Value,float Slope){
            const auto Handle=Curve->AddKey(T,Value);
            auto& Key=Curve->GetKey(Handle);
            Key.InterpMode=RCIM_Cubic;Key.TangentMode=RCTM_User;
            Key.ArriveTangent=Slope;
            Key.LeaveTangent=Slope;
        };
        AddPoint(0.f,1.f,-9.882044792175293f);
        AddPoint(.1765517145395279f,.18176604807376862f,-.7962294220924377f);
        AddPoint(1.f,.005f,-.005001996178179979f);
        Falloff.AttenuationShapeExtents=FVector(100.,0.,0.);
        Falloff.FalloffDistance=19900.f;
        Audio->AdjustAttenuation(Falloff);
        Audio->RegisterComponent();
        Audio->Play();
        ++Voices;
    }
    bool Apply(AActor* Owner,bool Audio){
        const int32 Count=Get<int32>(24),End=Get<int32>(28);
        int32 At=1280;
        if(Count<0||Count>32||End<At||End>Capacity)return false;
        for(int32 I=0;I<Count;++I){
            if(At+36>End)return false;
            const Vec P=Get<Vec>(At);
            const int32 Hits=Get<int32>(At+12),N=Get<int32>(At+16),Trigger=Get<int32>(At+20);
            const FVector Emitter=Axis(Get<Vec>(At+24))*100.;At+=36;
            if(Emitter.ContainsNaN()||Trigger<0||Trigger>1)return false;
            if(N<=0||N>1024||At+24*N>End||Hits<0||Axis(P).ContainsNaN())return false;
            GateView* Best=nullptr;
            double Distance=1.;
            for(auto& G:Gates){
                const double D=FVector2D::DistSquared(G.Anchor,FVector2D(P.x,P.z));
                if(D<Distance){Best=&G;Distance=D;}
            }
            if(!Best||Best->Rest.Num()!=N){
                UE_LOG(LogTemp,Error,TEXT("ALPIN_SC16_UNBOUND_GATE x=%.5f z=%.5f nodes=%d local=%d"),P.x,P.z,N,Best?Best->Rest.Num():0);
                return false;
            }
            TArray<FVector> Positions,Normals;
            Positions.Reserve(N);Normals.Reserve(N);
            for(int32 J=0;J<N;++J){
                FVector V=Axis(Get<Vec>(At))*100.,Normal=Axis(Get<Vec>(At+12));At+=24;
                if(V.ContainsNaN()||Normal.ContainsNaN())return false;
                Positions.Add(V);Normals.Add(Normal);
            }
            Best->Mesh->UpdateMeshSection(0,Positions,Normals,{},{},{});
            Best->Changed=true;
            ++Updates;Contacts+=Hits;
            if(Trigger&&Audio)Sound(Owner,Emitter);
        }
        return At==End;
    }
    int32 Updates=0,Contacts=0,Voices=0;
public:
    bool CaptureTick(AActor* Owner,const alpin::State& State){
        if(State.done){ReplayFalls=MoveTemp(LiveFalls);return true;}
        if(!State.crashed)return true;
        if(RecordPose(Owner,State.tick,false))return true;
        UE_LOG(LogTemp,Error,TEXT("ALPIN_LEGACY_FALL invalid original frame tick=%d"),State.tick);
        Healthy=false;
        return false;
    }
    bool Fall(AActor* Owner,UPoseableMeshComponent* Model,const alpin::State& Shown,
              bool Replay,int32 PreviewAge,int32 CaptureFrame,bool FinalSample,FTransform* Equipment){
        if(!Healthy||!Model)return false;
        // A paused or replayed fall is read from memory. Keep the desktop
        // session alive without advancing physics, even on a long pause.
        if(FPlatformTime::Seconds()-Pulse>30.&&!Request(8))return false;
        int32 Tick=Shown.tick;
        if(PreviewAge>=0){
            if(CaptureFrame==0&&FallAge<0&&!Prime(Shown))return false;
            Tick+=PreviewAge;
            // Keep every sample in the diagnostic capture, even at 2 ticks/frame.
            while(FallAge<PreviewAge){
                if(!RecordPose(Owner,Shown.tick+FallAge+1,true))return false;
                if(Audit&&!DisplayPose(Model,LiveFalls.FindChecked(LastFallTick),Equipment))return false;
            }
        }
        const auto* Sample=(Replay&&PreviewAge<0?ReplayFalls:LiveFalls).Find(Tick);
        if(!Sample||!DisplayPose(Model,*Sample,Equipment))return false;
        if(FinalSample&&!PreviewLogged){
            PreviewLogged=true;
            if(Audit&&!FFileHelper::SaveArrayToFile(AuditFrames,*(FPaths::ProjectSavedDir()/TEXT("SCParity/FallLab/unreal.bin"))))return false;
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_FALL frames=%d age=%d bones=55 equipment=4 ground_contacts=%d audit=%d max_cm=%.9f max_deg=%.9f"),
                LiveFalls.Num(),FallAge,LastContact,int32(Audit),MaxPosCM,MaxAngle);
        }
        return true;
    }
    ~Session(){
        if(alpin::DesktopReturn.session==this)alpin::DesktopReturn={};
        if(Data)FPlatformAtomics::InterlockedExchange(reinterpret_cast<volatile int32*>(Data),-1);
        if(Region)FPlatformMemory::UnmapNamedSharedMemoryRegion(Region);
        if(Process.IsValid())FPlatformProcess::CloseProc(Process);
    }
    bool Launch(const FString& Code){
        Wave.Reset(LoadObject<USoundWave>(nullptr,TEXT("/Game/SC16/Scene/PC/SW_SC16_Gate.SW_SC16_Gate")));
        if(!Wave.IsValid()||Wave->Duration<=0)return false;
        const FString Id=FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensInBraces);
        using Access=FPlatformMemory::ESharedMemoryAccess;
        Region=FPlatformMemory::MapNamedSharedMemoryRegion(Id,true,Access::Read|Access::Write,Capacity);
        if(!Region)return false;
        Data=static_cast<uint8*>(Region->GetAddress());
        FMemory::Memzero(Data,Capacity);
        const FString Work=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("SCParity"));
        const FString Player=Work/TEXT("player");
        const FString Exe=Player/TEXT("Lab.exe");
        const FString Log=Work/(TEXT("live-")+Id+TEXT(".log"));
        const FString Args=FString::Printf(TEXT("-batchmode -nographics -nosound -force-gfx-direct -logFile \"%s\" -measure solver -map %s -session %s"),*Log,*Code,*Id);
        Process=FPlatformProcess::CreateProc(*Exe,*Args,false,true,true,nullptr,0,*Player,nullptr);
        return Process.IsValid();
    }
    void Register(PMC* Mesh,const Part& P,const FProcMeshSection& Section){
        GateView& G=Gates.AddDefaulted_GetRef();
        G.Mesh=Mesh;G.Anchor=FVector2D(P.PeriodOrCutoff,P.Radius);
        for(const auto& V:Section.ProcVertexBuffer){G.Rest.Add(V.Position);G.Normals.Add(V.Normal);}
    }
    alpin::MotionDriver Driver(const alpin::State& Live){
        LiveState=&Live;
        int32 Age=0;
        Preview=FParse::Param(FCommandLine::Get(),TEXT("AlpinCapture"))&&
            FParse::Value(FCommandLine::Get(),TEXT("SC16FallFrame="),Age)&&Age>0;
        Audit=Preview&&FParse::Param(FCommandLine::Get(),TEXT("SC16FallAudit"));
        return {this,&Session::Advance};
    }
    bool Ready(AActor* Owner,bool Test,bool TrackOnly=false){
        if((!TrackOnly&&!Gates.Num())||!Await(1120,0x53434c33,75.)||!ReadChannels())return false;
        Healthy=true;
        alpin::DesktopReturn={this,&Session::Solve};
        UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_SESSION flags=%d gate_clip=%.6f"),Gates.Num(),Wave->Duration);
        if(Test){
            alpin::ReturnPose Pose;
            if(!Solve(this,0.f,Pose))return false;
            Put(32,Vec{3.f,-2.f,26.f});Put(72,1.f);
            for(int32 I=0;I<63;++I){
                Put(12,I);Put(16,int32(I>=60));
                if(!Request(4)||!Apply(Owner,true))return false;
            }
            UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_IMPACT updates=%d contacts=%d voices=%d reset_z=%.7f"),Updates,Contacts,Voices,Pose.position.y);
            for(auto& G:Gates)G.Restore();
            if(!Updates||!Contacts||(Owner->GetWorld()->AllowAudioPlayback()&&!Voices))return false;
        }
        return true;
    }
    void Update(AActor* Owner,UPoseableMeshComponent* Model,const alpin::State& State,bool Muted){
        if(!Healthy)return;
        const int32 Tick=State.tick;
        const bool Compatible=Model&&Model->GetBoneIndex(Bone(0))!=INDEX_NONE;
        if(Tick!=Previous||State.crashed!=WasFalling||FPlatformTime::Seconds()-Pulse>30.){
            if(Tick<Previous||Tick-Previous>25||(WasFalling&&!State.crashed))
                for(auto& G:Gates)G.Restore();
            Put(12,Tick);Put(16,int32(State.crashed));
            Put(32,State.crashed?State.crashMotion:State.body.motion);
            const auto& Basis=State.body.rotation.axes;
            FQuat Root=FRotationMatrix::MakeFromXZ(Axis(Basis.front),Axis(Basis.up)).ToQuat();
            Put(48,Joint{State.body.position,float(Root.Y),float(Root.Z),float(Root.X),float(Root.W)});
            int32 Supplied=0;
            for(int32 I=0;I<15;++I){
                const int32 Offset=128+I*32;
                const bool Found=Compatible&&Model->GetBoneIndex(Bone(I))!=INDEX_NONE;
                Put(Offset,int32(Found));
                if(!Found)continue;
                const FTransform T=Model->GetSocketTransform(Bone(I));
                const FVector P=T.GetLocation()*.01;
                const FQuat Q=(T.GetRotation()*FRotator(0,90,0).Quaternion()).GetNormalized();
                Put(Offset+4,Joint{{float(P.Y),float(P.Z),float(P.X)},float(Q.Y),float(Q.Z),float(Q.X),float(Q.W)});
                ++Supplied;
            }
            if(Previous<0)UE_LOG(LogTemp,Display,TEXT("ALPIN_SC16_RIG animated=%d fallback=%d"),Supplied,15-Supplied);
            if(!Request(1)||(Gates.Num()&&!Apply(Owner,!Muted))){
                UE_LOG(LogTemp,Error,TEXT("ALPIN_SC16_SESSION disabled after invalid frame %d"),Tick);
                Healthy=false;
                return;
            }
            WasFalling=State.crashed;
            Previous=Tick;
        }
        if(!State.crashed||!Compatible)return;
        // Only override the live pose of the matching original skeleton.
        // Leave the model, imported animations and alternative rigs untouched.
        for(int32 I=0;I<15;++I){
            if(Model->GetBoneIndex(Bone(I))==INDEX_NONE)continue;
            const Joint J=Get<Joint>(640+32*I);
            const FQuat Q(J.Z,J.X,J.Y,J.W);
            if(Q.ContainsNaN()||!Q.IsNormalized()||Axis(J.P).ContainsNaN())continue;
            FTransform T=Model->GetSocketTransform(Bone(I));
            T.SetLocation(Axis(J.P)*100.);
            T.SetRotation((Q*FRotator(0,-90,0).Quaternion()).GetNormalized());
            Model->SetBoneTransformByName(Bone(I),T,EBoneSpaces::WorldSpace);
        }
        Model->RefreshBoneTransforms();
    }
};
} // namespace SCScene
