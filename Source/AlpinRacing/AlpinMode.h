#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "Core/RaceSim.h"
#include "Core/RaceInput.h"
#include "AlpinMode.generated.h"

struct FAlpinOriginalWorld;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class UStelvioChairliftComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UStaticMesh;
class UMaterialInterface;

UCLASS()
class ALPINRACING_API AAlpinMode : public AGameModeBase {
    GENERATED_BODY()
public:
    AAlpinMode();
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
};

UCLASS()
class ALPINRACING_API AAlpinHUD : public AHUD {
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    void DrawStudio(const struct FRiderStudio& Studio);
    void DrawBroadcast(const class AAlpinRacer& Racer,const FString& Venue);
    void DrawModernBroadcast(const class AAlpinRacer& Racer,const FString& Venue);
};

UCLASS()
class ALPINRACING_API AAlpinRacer : public APawn {
    GENERATED_BODY()
public:
    AAlpinRacer();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    friend class AAlpinHUD;
    enum class Phase : uint8 { Ready, Running, Paused, Result, Replay };
    Phase Mode=Phase::Ready;
    alpin::State Live,Shown;
    alpin::MotionDriver Driver{};
    double Carry=0,Countdown=0;
    double LastRaceFrame=0;
    double ResultSeconds=0;
    int32 ReplayFrame=0,RunoutFrame=0;
    bool ShowGhost=true,Daily=true,BoardVisible=false,NearCam=false,HasRecord=false;
    FString Url,Alias,Message,Board,CupToken,CupTicket,CupGhostName;
    int32 MarkedBytes=0,PendingMarks=0;
    bool Submitting=false,QueueSubmit=false;
    void LoadCup();
    bool CaptureRun=false,ReplayPaused=false,ReferenceReplay=false;
    bool ShowGround=false;
    bool TV=true,ClassicTV=true,Lines=true,Radio=true,Slow=false,Simulated=false;
    int32 Shot=0,RadioSplit=0;
    TWeakObjectPtr<class UAudioComponent> Voice;
    FString ReviewName;
    std::vector<alpin::State> ReviewRival,DemoRival;
    const std::vector<alpin::State>& TVOpponent(FString& Name) const;
    void PrepareDuel();
    void TVCamera();
    void TeamRadio();
    TSharedPtr<struct FDownhillMix> DownhillMix;
    void UpdateRaceAudio();
    bool TechniqueFeedbackEnabled=true;
    float LastHapticAmplitude=0.f;
    bool TechniqueAirborne=false;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    struct FGateWing {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        int32 Index;
        FTransform Rest;
        FVector Span;
        bool Moving[2]={false,false};
    };
    TArray<FGateWing> GateWings;
    FVector GateViewPoint=FVector::ZeroVector;
    int32 CaptureFrame=0;
    int32 EventSerial=0;
    alpin::Setup Selection{};
    alpin::sc::Ski CustomSki{};
    bool HasCustom=false;
    float StickX=0,StickY=0;
    alpin::TimedInput TimedControls;
    TSharedPtr<class IInputProcessor> RaceInputProcessor;
    FDelegateHandle ApplicationFocusHandle;
    bool RaceInputFocused=true;
    void OnApplicationFocusChanged(bool Active);
    void RemoveTimedInput();
    std::string Tape;
    std::vector<alpin::State> Previous,Best,Online,ReferenceFrames,LiveTrail;
    alpin::SectorReview Analysis;
    alpin::SectorReview ReplayTurn;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UStaticMesh> Box;
    UPROPERTY() TObjectPtr<UStaticMesh> Ball;
    UPROPERTY() TObjectPtr<UStaticMesh> Tube;
    UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY() TMap<FColor,TObjectPtr<UMaterialInstanceDynamic>> Paint;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Body;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> Athlete;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RaceSkis;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RacePoles;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> LegacyPoleParts;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SkiTracksMesh;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SnowSprayMesh;
    UPROPERTY() TObjectPtr<UPointLightComponent> RiderRimLight;
    UPROPERTY() TObjectPtr<UMaterialParameterCollection> WindMPC;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> FrostMats;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> WindMats;
    TArray<TArray<TArray<FTransform>>> Motions;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CourseSurface;
    UPROPERTY(Transient) TArray<TObjectPtr<UStelvioChairliftComponent>> StelvioChairLines;
    bool WinterSun=false;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> CourseTrees;
    int32 SurfaceWeather=-1;
    bool SnowReady=false;
    TSharedPtr<FAlpinOriginalWorld> OriginalWorld;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> SceneMaterials;
    void BuildMountain();
    void UploadGates(UInstancedStaticMeshComponent* GateRedISM,UInstancedStaticMeshComponent* GateBlueISM,
                     const TArray<FTransform>& GateRedXforms,const TArray<FTransform>& GateBlueXforms);
    bool BuildOriginalGates();
    bool BuildSC16World();
    bool StartLegacyDriver();
    bool CaptureLegacyFall(const alpin::State& State);
    void UpdateSC16World(float DeltaSeconds);
    TSharedPtr<struct FRiderStudio> Studio;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> StudioLight;
    void BindRiderEffects();
    void PrepareStudio();
    bool EditRider(APlayerController* PC);
    bool StudioControls(TFunctionRef<bool(FKey)> Hit,float Spin);
    void PreviewRider();
    bool ApplyOutfit();
#if !UE_BUILD_SHIPPING
    bool TestStudio(const FString& ReferencePath);
#endif
    void BuildRacers();
    void PlaceRacer(int32 Index,const alpin::State* Snapshot);
    void UpdateRiderFX(const alpin::State& S,const std::vector<alpin::State>* History,int32 HistoryIndex);
    UMaterialInterface* ColorMaterial(FColor Color);
    void LoadBest();
    void ResetRun();
    void FinishRace();
    FString EventPath() const;
    void Cup(const FString& Route);
};
