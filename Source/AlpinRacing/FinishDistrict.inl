// Coordinates are in metres relative to the finish, aligned to the valley.
// B records carry CCW perimeters followed by constrained roof triangle indices.
// R records are road centrelines subdivided to follow local terrain.
FBox2D BuildDistrict(AActor* Owner,UMaterialInterface* Material,const FString& File,const FAlpineRegion& Region){
    TArray<FString> Rows,Fields;
    if(!FFileHelper::LoadFileToStringArray(Rows,*File)||Rows.IsEmpty())return FBox2D(ForceInit);
    Rows[0].ParseIntoArrayWS(Fields);
    if(Fields.Num()!=5||Fields[0]!=TEXT("BO1"))return FBox2D(ForceInit);
    const FVector2D Origin(alpin::Finish,alpin::center(alpin::Finish));
    auto XY=[&](int32 I){
        return Origin+FVector2D(FCString::Atod(*Fields[I]),FCString::Atod(*Fields[I+1]));
    };
    const FBox2D Bounds(XY(1),XY(3));
    FScenery District,Render,Stone,TimberPanels;
    auto* Plaster=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/Valley/M_Plaster.M_Plaster"),nullptr,LOAD_NoWarn);
    auto* Foundation=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/Valley/M_Foundation.M_Foundation"),nullptr,LOAD_NoWarn);
    auto* Boards=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/Valley/M_Boards.M_Boards"),nullptr,LOAD_NoWarn);
    // Keep metres per repeat independent of the width and height of these mapped facades.
    auto Panel=[](FScenery& Batch,FVector A,FVector B,double H,FColor Tint,double Repeat){
        const FVector Rise(0.,0.,H);
        const double U=(B-A).Size()/Repeat,V=H/Repeat;
        Batch.Face(A,B,B+Rise,A+Rise,Tint);
        Batch.UV.Append({FVector2D(0.,V),FVector2D(U,V),FVector2D(U,0.),FVector2D(0.,0.)});
    };
    auto Flush=[&](){District.Send(Owner,Material,true);District=FScenery();};
    int32 Houses=0,Hotels=0,Roads=0;
    const FColor Facades[]={FColor(211,194,163),FColor(179,132,88),FColor(229,219,196),
        FColor(162,119,99),FColor(209,187,154),FColor(196,193,179)};
    const FColor Snow(226,234,240),Wood(94,66,51),Glass(48,68,85),Road(132,144,152);
    auto OnGround=[&](const FVector2D& P){return FVector(P,Region.Height(P.X,P.Y));};
    // Optional single venue building. The imported GLB is 16 x 28 m, with a deck on one end.
    const FString Section=FString(TEXT("AlpinScenery."))+FPaths::GetBaseFilename(File);
    float Station=0.f,Offset=0.f,Angle=0.f;
    if(GConfig&&GConfig->GetFloat(*Section,TEXT("LodgeStation"),Station,GGameIni)
        &&GConfig->GetFloat(*Section,TEXT("LodgeOffset"),Offset,GGameIni)&&FMath::Abs(Offset)>39.f
        &&GConfig->GetFloat(*Section,TEXT("LodgeYaw"),Angle,GGameIni)){
        auto* Lodge=LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/Alpine/Valley/L0/SM_AlpineLodge0/StaticMeshes/SM_AlpineLodge0.SM_AlpineLodge0"),nullptr,LOAD_NoWarn);
        if(Lodge){
            const double X=alpin::Finish+Station;
            const FVector Pad=OnGround(FVector2D(X,alpin::center(X)+Offset));
            const FRotator Rotation(0.,Angle,0.);
            constexpr double Scale=.86;
            double High=Pad.Z,Low=Pad.Z;
            for(double A:{-6.,6.})for(double B:{-9.,9.}){
                const FVector Corner=Pad+Rotation.RotateVector(FVector(A,B,0.));
                const double Z=Region.Height(Corner.X,Corner.Y);
                High=FMath::Max(High,Z);Low=FMath::Min(Low,Z);
            }
            const double Floor=FMath::Lerp(Pad.Z,High,.28)-.26;
            const double Bottom=Low-.66;
            const FVector Footing(Pad.X,Pad.Y,Bottom);
            const FVector Along=Rotation.RotateVector(FVector(5.96,0.,0.));
            const FVector Across=Rotation.RotateVector(FVector(0.,9.2,0.));
            for(double Side:{-1.,1.}){
                Panel(Stone,Footing+(Along-Across)*Side,Footing+(Along+Across)*Side,Floor-Bottom+.1,FColor(187,182,178),3.7);
                Panel(Stone,Footing+(Along+Across)*Side,Footing+(-Along+Across)*Side,Floor-Bottom+.1,FColor(187,182,178),3.7);
            }
            auto* Building=NewObject<UStaticMeshComponent>(Owner);
            Building->SetupAttachment(Owner->GetRootComponent());
            Building->SetStaticMesh(Lodge);
            Building->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Building->SetCanEverAffectNavigation(false);
            Building->SetRelativeTransform(FTransform(Rotation,FVector(Pad.X,Pad.Y,Floor)*100.,FVector(Scale)));
            Building->RegisterComponent();
            UE_LOG(LogTemp,Display,TEXT("ALPINE_LODGE x=%.1f offset=%.1f terrain=%.2f floor=%.2f"),X,Offset,High-Low,Floor);
        }
    }
    for(int32 Row=1;Row<Rows.Num();++Row){
        Fields.Reset();
        Rows[Row].ParseIntoArrayWS(Fields);
        if(Fields.Num()<6)continue;
        if(District.P.Num()>45000)Flush();
        if(Fields[0]==TEXT("R")){
            const double Width=FMath::Clamp(FCString::Atod(*Fields[1]),2.,9.);
            for(int32 K=2;K+3<Fields.Num();K+=2){
                const FVector2D A=XY(K),B=XY(K+2),Dir=(B-A).GetSafeNormal();
                const FVector2D Across(-Dir.Y*Width*.5,Dir.X*Width*.5);
                const FVector Lift(0,0,.135);
                District.Face(OnGround(A-Across)+Lift,OnGround(B-Across)+Lift,
                              OnGround(B+Across)+Lift,OnGround(A+Across)+Lift,Road);
            }
            ++Roads;
            continue;
        }
        if(Fields[0]!=TEXT("B"))continue;
        const int32 Floors=FMath::Clamp(FCString::Atoi(*Fields[1]),1,7);
        const bool Hotel=Fields[2]==TEXT("1");
        const int32 N=FCString::Atoi(*Fields[3]);
        if(N<3||N>120||Fields.Num()!=4+2*N+3*(N-2))continue;
        TArray<FVector> Ring;
        double Base=-1.e6,Foot=1.e6;
        for(int32 K=0;K<N;++K){
            const auto P=OnGround(XY(4+2*K));
            Base=FMath::Max(Base,P.Z);Foot=FMath::Min(Foot,P.Z);
            Ring.Add(P);
        }
        const FColor Wall=Facades[Row%UE_ARRAY_COUNT(Facades)];
        const double Eaves=Base+Floors*3.1+.4;
        for(auto& P:Ring)P.Z=Eaves;
        const FVector Up(0,0,1.);
        for(int32 K=0;K<N;++K){
            const FVector A=Ring[K],B=Ring[(K+1)%N];
            const FVector Down=Up*(Eaves-Foot+2.5);
            const double Span=(B-A).Size();
            if(Plaster&&Foundation&&Boards&&Span>.1){
                const double BaseHeight=Base-Foot+3.46;
                const double Upper=Floors>=2&&(Hotel||Row%4==0)?2.94:0.;
                Panel(Stone,A-Down,B-Down,BaseHeight,FColor(210,205,202),3.7);
                Panel(Render,A-Down+Up*BaseHeight,B-Down+Up*BaseHeight,Down.Z-BaseHeight-Upper,Wall,4.2);
                if(Upper>0.)Panel(TimberPanels,A-Up*Upper,B-Up*Upper,Upper,FColor(211,177,150),3.2);
            }else District.Face(A-Down,B-Down,B,A,Wall);
            if(Span<1.)continue;
            const FVector Along=(B-A)/Span,Out=FVector::CrossProduct(Along,Up);
            const FRotator Rot=Along.Rotation();
            District.Block((A+B)*.5+Out*.12,FVector(Span+.18,.36,.33),Wood,Rot);
            District.Block((A+B)*.5+Out*.13+Up*.2,FVector(Span+.22,.45,.17),Snow,Rot);
            if(Span<2.2||A.X>alpin::Finish+400.||Along.Y>.88)continue;
            const int32 Bays=FMath::Clamp(int32(Span/3.),1,9);
            for(int32 Level=0;Level<Floors;++Level){
                const FVector Sill=A+Out*.07-Up*(1.85+3.1*Level);
                for(int32 Bay=0;Bay<Bays;++Bay){
                    const FVector P=Sill+Along*((Bay+.5)*Span/Bays);
                    District.Face(P-Along*.62-Up*.72,P+Along*.62-Up*.72,
                                  P+Along*.62+Up*.72,P-Along*.62+Up*.72,Glass);
                }
                if(Hotel&&Level<Floors-1){
                    District.Block(Sill+Along*(Span*.5)+Out*.57-Up*1.21,FVector(Span*.94,1.34,.23),Wood,Rot);
                    District.Block(Sill+Along*(Span*.5)+Out*1.12-Up*.72,FVector(Span*.94,.12,.87),Wood,Rot);
                }
            }
        }
        for(int32 K=4+2*N;K+2<Fields.Num();K+=3){
            const int32 A=FCString::Atoi(*Fields[K]),B=FCString::Atoi(*Fields[K+1]),C=FCString::Atoi(*Fields[K+2]);
            if(Ring.IsValidIndex(A)&&Ring.IsValidIndex(B)&&Ring.IsValidIndex(C))
                District.Face(Ring[A],Ring[B],Ring[C],Ring[C],Snow);
        }
        if(Hotel)++Hotels;
        ++Houses;
    }
    Flush();
    Render.Send(Owner,Plaster,true);
    Stone.Send(Owner,Foundation,true);
    TimberPanels.Send(Owner,Boards,true);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_FACADES plaster=%d stone=%d timber=%d"),Render.P.Num()/4,Stone.P.Num()/4,TimberPanels.P.Num()/4);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_DISTRICT buildings=%d hotels=%d roads=%d"),Houses,Hotels,Roads);
    return Houses>0?Bounds:FBox2D(ForceInit);
}
