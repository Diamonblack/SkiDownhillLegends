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
    FScenery District;
    auto Flush=[&](){District.Send(Owner,Material,true);District=FScenery();};
    int32 Houses=0,Hotels=0,Roads=0;
    const FColor Facades[]={FColor(211,194,163),FColor(179,132,88),FColor(229,219,196),
        FColor(162,119,99),FColor(209,187,154),FColor(196,193,179)};
    const FColor Snow(226,234,240),Wood(94,66,51),Glass(48,68,85),Road(132,144,152);
    auto OnGround=[&](const FVector2D& P){return FVector(P,Region.Height(P.X,P.Y));};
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
            District.Face(A-Down,B-Down,B,A,Wall);
            const double Span=(B-A).Size();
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
    UE_LOG(LogTemp,Display,TEXT("ALPINE_DISTRICT buildings=%d hotels=%d roads=%d"),Houses,Hotels,Roads);
    return Houses>0?Bounds:FBox2D(ForceInit);
}
