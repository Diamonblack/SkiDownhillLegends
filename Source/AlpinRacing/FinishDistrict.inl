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
    // Both XY() and OnGround() return world metres, not file offsets.
    auto ValleyBlend=[&Origin](double WorldX){
        return FMath::SmoothStep(179.,1372.5,WorldX-Origin.X);
    };
    auto AirTint=[](FColor Paint,FColor Air,double Weight){
        auto Mix=[Weight](uint8 A,uint8 B){
            return uint8(FMath::RoundToInt(FMath::Lerp(double(A),double(B),Weight)));
        };
        return FColor(Mix(Paint.R,Air.R),Mix(Paint.G,Air.G),Mix(Paint.B,Air.B));
    };
    FScenery District,Ground,Roofs,Render,Stone,TimberPanels;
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
    auto TiledFace=[](FScenery& Batch,FVector A,FVector B,FVector D,FVector E,FColor Tint,
                      FVector2D Along,FVector2D Across,double RepeatAlong,double RepeatAcross){
        Batch.Face(A,B,D,E,Tint);
        auto UV=[&](const FVector& P){
            const FVector2D Planar(P.X,P.Y);
            return FVector2D(FVector2D::DotProduct(Planar,Along)/RepeatAlong,
                             FVector2D::DotProduct(Planar,Across)/RepeatAcross);
        };
        Batch.UV.Append({UV(A),UV(B),UV(D),UV(E)});
    };
    auto TargetFace=[&](FScenery& Batch,FVector A,FVector B,FVector D,FVector E,FColor Tint,FVector Target,
                        FVector2D Along,FVector2D Across,double RepeatAlong,double RepeatAcross){
        if(FVector::DotProduct(FVector::CrossProduct(B-A,D-A),Target)<0.){
            // A triangle repeats its final point. Preserve that convention when reversing it.
            if(D==E)Swap(A,B);
            else Swap(B,E);
        }
        TiledFace(Batch,A,B,D,E,Tint,Along,Across,RepeatAlong,RepeatAcross);
    };
    auto UpFace=[&](FScenery& Batch,FVector A,FVector B,FVector D,FVector E,FColor Tint,
                    FVector2D Along,FVector2D Across,double RepeatAlong,double RepeatAcross){
        TargetFace(Batch,A,B,D,E,Tint,FVector::UpVector,Along,Across,RepeatAlong,RepeatAcross);
    };
    auto Flush=[&](){
        District.Send(Owner,Material,true);Ground.Send(Owner,Material,true);Roofs.Send(Owner,Material,true);
        District=FScenery();Ground=FScenery();Roofs=FScenery();
    };
    int32 Houses=0,Hotels=0,Roads=0,Rivers=0,Groves=0;
    const FColor Facades[]={FColor(210,203,187),FColor(195,180,158),FColor(224,217,203),
        FColor(185,162,149),FColor(211,192,169),FColor(196,193,179)};
    const FColor HotelFacades[]={FColor(149,100,72),FColor(175,125,86),FColor(137,91,73),FColor(184,143,105)};
    // At the distant finish view Bormio is a pale, dense town in a broad valley.
    // Keep roofs muted gray-brown and largely snow-free; reserve white for eaves.
    const FColor Snow(234,241,245),ClayRoof(151,142,129),SlateRoof(121,124,124);
    const FColor Wood(94,66,51),Glass(48,68,85),Road(43,51,57);
    const FColor River(31,83,111),RiverEdge(143,169,179),RoadEdge(112,126,133);
    auto OnGround=[&](const FVector2D& P){return FVector(P,Region.Height(P.X,P.Y));};
    const FString Section=FString(TEXT("AlpinScenery."))+FPaths::GetBaseFilename(File);
    // Existing venue lodge model at the finish plus two explicitly estimated Stelvio landmarks.
    auto* Lodge=LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Alpine/Valley/L0/SM_AlpineLodge0/StaticMeshes/SM_AlpineLodge0.SM_AlpineLodge0"),nullptr,LOAD_NoWarn);
    if(Lodge&&GConfig){
        const TCHAR* Keys[]={TEXT("Lodge"),TEXT("LodgeCrossing"),TEXT("LodgeCiuk")};
        for(const TCHAR* Key:Keys){
            const FString Prefix=FString(Key);
            float Station=0.f,Offset=0.f,Angle=0.f;
            if(!GConfig->GetFloat(*Section,*(Prefix+TEXT("Station")),Station,GGameIni)||
               !GConfig->GetFloat(*Section,*(Prefix+TEXT("Offset")),Offset,GGameIni)||
               !GConfig->GetFloat(*Section,*(Prefix+TEXT("Yaw")),Angle,GGameIni)||FMath::Abs(Offset)<=39.f)continue;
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
            UE_LOG(LogTemp,Display,TEXT("ALPINE_LODGE key=%s x=%.1f offset=%.1f terrain=%.2f floor=%.2f"),Key,X,Offset,High-Low,Floor);
        }
    }
    for(int32 Row=1;Row<Rows.Num();++Row){
        Fields.Reset();
        Rows[Row].ParseIntoArrayWS(Fields);
        if(Fields.Num()<6)continue;
        if(District.P.Num()+Ground.P.Num()+Roofs.P.Num()>45000)Flush();
        if(Fields[0]==TEXT("T")){
            const FVector2D Root=XY(1);
            if(alpin::stelvio::liftCorridor(Root.X,Root.Y))continue;
            const double Height=FMath::Clamp(FCString::Atod(*Fields[3]),5.,17.);
            const double Radius=Height*FMath::Clamp(FCString::Atod(*Fields[4]),.13,.23);
            FRandomStream Jitter(FCString::Atoi(*Fields[5]));
            const FVector Foot=OnGround(Root)-FVector(0,0,.65);
            const int32 Shade=Jitter.RandRange(0,22);
            const FColor Leaf(24+Shade,39+Shade,35+Shade);
            // Silhouette only at this distance. Batch with the district and
            // leave the mapped river and street corridors open between groups.
            for(int32 Tier=0;Tier<2;++Tier){
                const double Start=Jitter.FRandRange(0.f,6.28f);
                const FVector Tip=Foot+FVector(0,0,Height*(Tier?.99:.74));
                FVector Ring[5];
                for(int32 S=0;S<5;++S){
                    const double Angle=Start+S*2.*alpin::Pi/5.;
                    const double R=Radius*(Tier?.71:1.)*Jitter.FRandRange(.82f,1.08f);
                    Ring[S]=Foot+FVector(R*std::cos(Angle),R*std::sin(Angle),Height*(Tier?.36:.015));
                }
                for(int32 S=0;S<5;++S)District.Face(Ring[S],Ring[(S+1)%5],Tip,Tip,Leaf);
            }
            ++Groves;
            continue;
        }
        if(Fields[0]==TEXT("W")){
            const double Width=FMath::Clamp(FCString::Atod(*Fields[1]),3.,24.);
            for(int32 K=2;K+3<Fields.Num();K+=2){
                const FVector2D A=XY(K),B=XY(K+2),Dir=(B-A).GetSafeNormal();
                const FVector2D Side(-Dir.Y,Dir.X),Across=Side*Width*.5;
                const FVector2D Mid=(A+B)*.5;
                const double WaterA=Region.Height(A.X,A.Y)+.42;
                const double WaterB=Region.Height(B.X,B.Y)+.42;
                const FVector A0(A-Across,WaterA),A1(A+Across,WaterA);
                const FVector B0(B-Across,WaterB),B1(B+Across,WaterB);
                if(District.P.Num()+Ground.P.Num()+Roofs.P.Num()>44000)Flush();
                TiledFace(Ground,A0,B0,B1,A1,River,Dir,Side,18.,8.);
                const double Bank=1.35;
                const FVector AOuter0=OnGround(A-Across-Side*Bank)+FVector(0,0,.10);
                const FVector AOuter1=OnGround(A+Across+Side*Bank)+FVector(0,0,.10);
                const FVector BOuter0=OnGround(B-Across-Side*Bank)+FVector(0,0,.10);
                const FVector BOuter1=OnGround(B+Across+Side*Bank)+FVector(0,0,.10);
                TiledFace(Ground,AOuter0,BOuter0,B0,A0,RiverEdge,Dir,Side,18.,3.);
                TiledFace(Ground,A1,B1,BOuter1,AOuter1,RiverEdge,Dir,Side,18.,3.);
            }
            ++Rivers;
            continue;
        }
        if(Fields[0]==TEXT("R")){
            const double Width=FMath::Clamp(FCString::Atod(*Fields[1]),2.,10.);
            for(int32 K=2;K+3<Fields.Num();K+=2){
                const FVector2D A=XY(K),B=XY(K+2),Dir=(B-A).GetSafeNormal();
                const double RoadDepth=ValleyBlend((A.X+B.X)*.5);
                const FColor SourceAsphalt=Width>=7.?FColor(32,38,44):Road;
                const FColor ValleyRoad(105,99,87);
                const FColor Asphalt=AirTint(SourceAsphalt,ValleyRoad,RoadDepth*.38);
                const FColor LocalRoadEdge=AirTint(RoadEdge,ValleyRoad,RoadDepth*.28);
                const FVector2D Side(-Dir.Y,Dir.X),Across=Side*Width*.5;
                // Lift the road deck clear of the coarse terrain mesh at low views.
                const FVector Lift(0,0,.62);
                const FVector A0=OnGround(A-Across)+Lift,A1=OnGround(A+Across)+Lift;
                const FVector B0=OnGround(B-Across)+Lift,B1=OnGround(B+Across)+Lift;
                if(District.P.Num()+Ground.P.Num()+Roofs.P.Num()>44000)Flush();
                TiledFace(Ground,A0,B0,B1,A1,Asphalt,Dir,Side,12.,4.);
                const double Shoulder=Width>=7.?1.25:.72;
                const FVector EdgeLift(0,0,-.12);
                TiledFace(Ground,OnGround(A-Across-Side*Shoulder)+EdgeLift,
                    OnGround(B-Across-Side*Shoulder)+EdgeLift,B0,A0,LocalRoadEdge,Dir,Side,12.,.8);
                TiledFace(Ground,A1,B1,OnGround(B+Across+Side*Shoulder)+EdgeLift,
                    OnGround(A+Across+Side*Shoulder)+EdgeLift,LocalRoadEdge,Dir,Side,12.,.8);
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
        FVector2D FootprintCenter(0.,0.);
        for(const FVector& P:Ring)FootprintCenter+=FVector2D(P.X,P.Y);
        FootprintCenter/=Ring.Num();
        // The mapped town recedes down-valley along +X. Fade only its buildings
        // and streets toward warm valley daylight; nearby course-side objects
        // keep their original contrast and no haze geometry crosses the piste.
        const double FarBand=ValleyBlend(FootprintCenter.X);
        const FColor SourceWall=Hotel?HotelFacades[Row%UE_ARRAY_COUNT(HotelFacades)]:Facades[Row%UE_ARRAY_COUNT(Facades)];
        const FColor ValleyLight(211,199,177);
        const FColor Wall=AirTint(SourceWall,ValleyLight,FarBand*.48);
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
            // Thin fascia plus a narrow top lip: readable eaves without stacking
            // two bulky blocks along every wall.
            District.Block((A+B)*.5+Out*.25+Up*.02,FVector(Span+.68,.48,.22),Wood,Rot);
            District.Block((A+B)*.5+Out*.27+Up*.15,FVector(Span+.78,.66,.10),Snow,Rot);
            if(Span<2.2||A.X>alpin::Finish+850.||Along.Y>.88)continue;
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
        double CovXX=0.,CovXY=0.,CovYY=0.;
        for(const FVector& P:Ring){
            const FVector2D D=FVector2D(P.X,P.Y)-FootprintCenter;
            CovXX+=D.X*D.X;CovXY+=D.X*D.Y;CovYY+=D.Y*D.Y;
        }
        const double Principal=.5*FMath::Atan2(2.*CovXY,CovXX-CovYY);
        const FVector2D Major(FMath::Cos(Principal),FMath::Sin(Principal));
        const FVector2D Minor(-Major.Y,Major.X);
        double MinAlong=1.e30,MaxAlong=-1.e30,MinAcross=1.e30,MaxAcross=-1.e30;
        bool Convex=true;
        double TurnSign=0.;
        TArray<FVector> PositiveSide,NegativeSide;
        for(int32 K=0;K<Ring.Num();++K){
            const FVector A=Ring[K],B=Ring[(K+1)%Ring.Num()],C=Ring[(K+2)%Ring.Num()];
            const double Turn=FVector::CrossProduct(B-A,C-B).Z;
            if(FMath::Abs(Turn)>=1.e-5){
                if(TurnSign==0.)TurnSign=FMath::Sign(Turn);
                else if(FMath::Sign(Turn)!=TurnSign)Convex=false;
            }
            const FVector2D D=FVector2D(A.X,A.Y)-FootprintCenter;
            const double Along=FVector2D::DotProduct(D,Major),Across=FVector2D::DotProduct(D,Minor);
            MinAlong=FMath::Min(MinAlong,Along);MaxAlong=FMath::Max(MaxAlong,Along);
            MinAcross=FMath::Min(MinAcross,Across);MaxAcross=FMath::Max(MaxAcross,Across);
            (Across>=0.?PositiveSide:NegativeSide).Add(A);
        }
        const double Length=MaxAlong-MinAlong,Width=MaxAcross-MinAcross;
        const int32 CellX=FMath::FloorToInt(FootprintCenter.X/115.);
        const int32 CellY=FMath::FloorToInt(FootprintCenter.Y/115.);
        const uint32 GroupHash=uint32(CellX)*73856093u ^ uint32(CellY)*19349663u;
        const uint32 RoofStyle=GroupHash%12u;
        const FColor SourceRoof=RoofStyle<6u?ClayRoof:SlateRoof;
        const FColor RoofTint=AirTint(SourceRoof,ValleyLight,FarBand*.38);
        const int32 BuildingX=FMath::FloorToInt(FootprintCenter.X*3.1);
        const int32 BuildingY=FMath::FloorToInt(FootprintCenter.Y*3.1);
        const uint32 BuildingHash=uint32(BuildingX)*83492791u ^ uint32(BuildingY)*2971215073u;
        const bool FlatRoof=(BuildingHash%31u)==0u;
        const bool Gabled=!FlatRoof&&Convex&&Ring.Num()==4&&Length>Width*1.16&&Width>2.8;
        const double RoofRise=FMath::Clamp(Width*(.19+double(BuildingHash%7u)*.012),1.1,Hotel?4.7:4.);
        const double EaveOverhang=.42+double((BuildingHash>>5)%4u)*.09;
        const FVector2D RoofAlong=Gabled?Major:FVector2D(1.,0.);
        const FVector2D RoofAcross=Gabled?Minor:FVector2D(0.,1.);
        if(FlatRoof||!Convex){
            // Clip the mapped triangles to the two roof planes. A fan from
            // the building centre would bridge courtyards and recessed wings.
            const double Mid=.5*(MinAcross+MaxAcross);
            auto CrossRidge=[&](const FVector& P){
                return FVector2D::DotProduct(FVector2D(P.X,P.Y)-FootprintCenter,Minor)-Mid;
            };
            auto Raised=[&](const FVector& P){
                const double T=FMath::Clamp(1.-2.*FMath::Abs(CrossRidge(P))/Width,0.,1.);
                return P+Up*(.08+T*RoofRise);
            };
            const bool Pitch=!FlatRoof&&Width>3.&&Width<40.;
            for(int32 K=4+2*N;K+2<Fields.Num();K+=3){
                const int32 A=FCString::Atoi(*Fields[K]),B=FCString::Atoi(*Fields[K+1]),C=FCString::Atoi(*Fields[K+2]);
                if(!Ring.IsValidIndex(A)||!Ring.IsValidIndex(B)||!Ring.IsValidIndex(C))continue;
                if(!Pitch){
                    UpFace(Roofs,Ring[A],Ring[B],Ring[C],Ring[C],RoofTint,RoofAlong,RoofAcross,5.5,5.5);
                    continue;
                }
                const FVector Tri[]={Ring[A],Ring[B],Ring[C]};
                for(int Sign:{-1,1}){
                    FVector Part[4];
                    int32 Count=0;
                    for(int32 J=0;J<3;++J){
                        const FVector P=Tri[J],Q=Tri[(J+1)%3];
                        const double U=Sign*CrossRidge(P),V=Sign*CrossRidge(Q);
                        if(U>=0.)Part[Count++]=Raised(P);
                        if(U*V<0.)Part[Count++]=Raised(FMath::Lerp(P,Q,U/(U-V)));
                    }
                    if(Count>=3)UpFace(Roofs,Part[0],Part[1],Part[2],Part[Count-1],RoofTint,Major,Minor,5.5,5.5);
                }
            }
            if(Pitch)for(int32 K=0;K<N;++K){
                const FVector A=Ring[K],B=Ring[(K+1)%N];
                const double U=CrossRidge(A),V=CrossRidge(B);
                if(U*V<0.){
                    const FVector M=FMath::Lerp(A,B,U/(U-V));
                    District.Face(A,M,Raised(M),Raised(A),Wall);
                    District.Face(M,B,Raised(B),Raised(M),Wall);
                }else District.Face(A,B,Raised(B),Raised(A),Wall);
            }
        }else if(Gabled&&PositiveSide.Num()==2&&NegativeSide.Num()==2){
            auto SortAlong=[&](TArray<FVector>& SidePoints){
                SidePoints.Sort([&](const FVector& A,const FVector& B){
                    return FVector2D::DotProduct(FVector2D(A.X,A.Y)-FootprintCenter,Major)<
                           FVector2D::DotProduct(FVector2D(B.X,B.Y)-FootprintCenter,Major);
                });
            };
            SortAlong(PositiveSide);SortAlong(NegativeSide);
            // Lengthen both ridge ends and both eaves. Move each eave outward
            // perpendicular to the wall; keep the roof skin above the fascia.
            const FVector MajorOffset(Major.X*EaveOverhang,Major.Y*EaveOverhang,0.);
            const FVector MinorOffset(Minor.X*EaveOverhang,Minor.Y*EaveOverhang,0.);
            const FVector P0=PositiveSide[0]-MajorOffset+MinorOffset+Up*.08;
            const FVector P1=PositiveSide[1]+MajorOffset+MinorOffset+Up*.08;
            const FVector N0=NegativeSide[0]-MajorOffset-MinorOffset+Up*.08;
            const FVector N1=NegativeSide[1]+MajorOffset-MinorOffset+Up*.08;
            const FVector RidgeStart=(P0+N0)*.5+Up*RoofRise;
            const FVector RidgeEnd=(P1+N1)*.5+Up*RoofRise;
            UpFace(Roofs,P0,P1,RidgeEnd,RidgeStart,RoofTint,Major,Minor,5.5,5.5);
            UpFace(Roofs,N0,N1,RidgeEnd,RidgeStart,RoofTint,Major,Minor,5.5,5.5);
            const FVector Major3(Major.X,Major.Y,0.);
            TargetFace(Roofs,P0,N0,RidgeStart,RidgeStart,Wall,-Major3,Major,Minor,5.5,5.5);
            TargetFace(Roofs,N1,P1,RidgeEnd,RidgeEnd,Wall,Major3,Major,Minor,5.5,5.5);
            // A few roof details add scale to the larger mapped buildings.
            if((Hotel||Length>18.)&&BuildingHash%3u==0u){
                const FVector ChimneyBase=FVector(FootprintCenter+Major*(MaxAlong*.58)+Minor*(Width*.12),Eaves+RoofRise*.52);
                District.Block(ChimneyBase+Up*.72,FVector(.72,.72,1.44),FColor(105,92,81));
                District.Block(ChimneyBase+Up*1.50,FVector(.88,.88,.18),FColor(73,68,64));
            }
        }else{
            FVector Peak(FootprintCenter,Eaves+RoofRise);
            for(int32 K=0;K<Ring.Num();++K)
                UpFace(Roofs,Ring[K],Ring[(K+1)%Ring.Num()],Peak,Peak,RoofTint,RoofAlong,RoofAcross,5.5,5.5);
        }
        if(Hotel)++Hotels;
        ++Houses;
    }
    Flush();
    Render.Send(Owner,Plaster,true);
    Stone.Send(Owner,Foundation,true);
    TimberPanels.Send(Owner,Boards,true);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_FACADES plaster=%d stone=%d timber=%d"),Render.P.Num()/4,Stone.P.Num()/4,TimberPanels.P.Num()/4);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_DISTRICT buildings=%d hotels=%d roads=%d rivers=%d"),Houses,Hotels,Roads,Rivers);
    UE_LOG(LogTemp,Display,TEXT("ALPINE_DISTRICT grove_trees=%d"),Groves);
    return Houses>0?Bounds:FBox2D(ForceInit);
}
