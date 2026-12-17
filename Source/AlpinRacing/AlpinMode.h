#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "Core/RaceSim.h"
#include "AlpinMode.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UPoseableMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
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
    double Carry=0,Countdown=0;
    int32 ReplayFrame=0;
    bool ShowGhost=true,Daily=true,BoardVisible=false,NearCam=false,HasRecord=false;
    FString Url,Alias,Message,Board;
    bool CaptureRun=false,ReplayPaused=false,ReferenceReplay=false;
    int32 CaptureFrame=0;
    int32 EventSerial=0;
    int32 Ski=0;
    std::string Tape;
    std::vector<alpin::State> Previous,Best,Online,ReferenceFrames,LiveTrail;
    alpin::SectorReview Analysis;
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
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SkiTracksMesh;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SnowSprayMesh;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> FrostMats;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> WindMats;
    TArray<TArray<TArray<FTransform>>> Motions;
    bool SnowReady=false;
    void BuildMountain();
    void BuildRacers();
    void PlaceRacer(int32 Index,const alpin::State* Snapshot);
    void UpdateRiderFX(const alpin::State& S,const std::vector<alpin::State>* History,int32 HistoryIndex);
    UMaterialInterface* ColorMaterial(FColor Color);
    void ResetRun();
    void FinishRace();
    FString EventPath() const;
    void Cup(const FString& Route);
};
