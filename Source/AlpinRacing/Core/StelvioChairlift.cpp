#include "StelvioChairlift.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

UStelvioChairliftComponent::UStelvioChairliftComponent(){
    PrimaryComponentTick.bCanEverTick=false;
}

void UStelvioChairliftComponent::Configure(const TArray<FVector>& LaneA,const TArray<FVector>& LaneB,
    UStaticMesh* Empty,UStaticMesh* Blue,UStaticMesh* Red){
    Routes[0]=LaneA;Routes[1]=LaneB;
    for(int32 Lane=0;Lane<2;++Lane){
        Lengths[Lane].SetNum(Routes[Lane].Num());
        if(Lengths[Lane].Num())Lengths[Lane][0]=0.;
        for(int32 I=1;I<Routes[Lane].Num();++I)
            Lengths[Lane][I]=Lengths[Lane][I-1]+FVector::Distance(Routes[Lane][I-1],Routes[Lane][I]);
    }
    UStaticMesh* Assets[]={Empty,Blue,Red};
    Meshes.SetNum(3);
    for(int32 I=0;I<3;++I){
        if(!Assets[I]||!GetOwner())continue;
        auto* ISM=NewObject<UInstancedStaticMeshComponent>(GetOwner());
        ISM->SetStaticMesh(Assets[I]);
        ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISM->SetCanEverAffectNavigation(false);
        ISM->SetCastShadow(true);
        ISM->SetCullDistances(65000,95000);
        if(GetOwner()->GetRootComponent())ISM->SetupAttachment(GetOwner()->GetRootComponent());
        ISM->RegisterComponent();
        Meshes[I]=ISM;
    }
    Chairs.Reset();
    int32 VariantCounts[2][3]={{0,0,0},{0,0,0}};
    for(uint8 Lane=0;Lane<2;++Lane){
        const double Total=Lengths[Lane].Num()?Lengths[Lane].Last():0.;
        if(Total<SpacingCm||Routes[Lane].Num()<2)continue;
        const int32 Count=FMath::FloorToInt(Total/SpacingCm);
        const double Offset=SpacingCm*.43;
        for(int32 I=0;I<Count;++I){
            // Lane A follows the surveyed route uphill and carries passengers.
            // Lane B is the empty return run; alternating occupied colors keep
            // the loaded uphill line from reading as a repeated red strip.
            const int32 Pattern=(I+Lane*3)%10;
            const uint8 Model=Lane==1?0:((Pattern==0||Pattern==3||Pattern==8)?2:1);
            if(!Meshes.IsValidIndex(Model)||!Meshes[Model])continue;
            const double D=Lane==0?Offset+I*SpacingCm:Total-Offset-I*SpacingCm;
            double Yaw=0.;const FVector P=At(Lane,D,Yaw);
            const FTransform T(FRotator(0.,Yaw,0.),P);
            const int32 Index=Meshes[Model]->AddInstance(T,true);
            Chairs.Add({Lane,Model,Index,D});
            ++VariantCounts[Lane][Model];
        }
    }
    LastSimulationSeconds=0.;bHasSimulationTime=false;
    UE_LOG(LogTemp,Display,TEXT("ALPIN_LIFT_CHAIRS uphill=occupied_blue:%d_red:%d downhill=empty:%d spacing_cm=%.0f speed_cm_s=%.0f"),
        VariantCounts[0][1],VariantCounts[0][2],VariantCounts[1][0],SpacingCm,SpeedCmPerSecond);
}

FVector UStelvioChairliftComponent::At(uint8 Lane,double Distance,double& Yaw) const{
    const auto& P=Routes[Lane];const auto& D=Lengths[Lane];
    if(P.Num()<2||D.Num()!=P.Num()){Yaw=0.;return P.Num()?P[0]:FVector::ZeroVector;}
    const double Total=D.Last();
    if(Total<=0.){Yaw=0.;return P[0];}
    const bool Reverse=Lane==1;
    double S=FMath::Fmod(Distance,Total);
    if(S<0.)S+=Total;
    int32 I=1;
    while(I<D.Num()-1&&D[I]<S)++I;
    const double Span=FMath::Max(1.,D[I]-D[I-1]);
    const double T=FMath::Clamp((S-D[I-1])/Span,0.,1.);
    const FVector A=P[I-1],B=P[I];
    FVector Pos=FMath::Lerp(A,B,T);
    FVector Along=(B-A).GetSafeNormal();
    if(Reverse)Along=-Along;
    Yaw=Along.Rotation().Yaw;
    return Pos;
}

void UStelvioChairliftComponent::SetSimulationSeconds(double Seconds){
    Seconds=FMath::Max(0.,Seconds);
    if(bHasSimulationTime&&Seconds==LastSimulationSeconds)return;
    const bool Seek=!bHasSimulationTime||Seconds<LastSimulationSeconds||Seconds-LastSimulationSeconds>.25;
    LastSimulationSeconds=Seconds;bHasSimulationTime=true;
    if(Chairs.IsEmpty())return;
    bool Dirty[3]={false,false,false};
    for(const FChair& Chair:Chairs){
        if(!Meshes.IsValidIndex(Chair.Mesh)||!Meshes[Chair.Mesh])continue;
        double Yaw=0.;
        const double Direction=Chair.Lane==0?1.:-1.;
        const FVector P=At(Chair.Lane,Chair.StartDistance+Direction*Seconds*SpeedCmPerSecond,Yaw);
        Meshes[Chair.Mesh]->UpdateInstanceTransform(Chair.Instance,
            FTransform(FRotator(0.,Yaw,0.),P),true,false,Seek);
        Dirty[Chair.Mesh]=true;
    }
    for(int32 I=0;I<3;++I)if(Dirty[I]&&Meshes.IsValidIndex(I)&&Meshes[I])Meshes[I]->MarkRenderStateDirty();
}
