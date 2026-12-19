// All scenery here is generated in metres from the course shape and a fixed seed.
// Keep this path independent of the local asset library and the contact surface.
namespace SonnenjochArt {
static double Noise(double X,double Y){
    return FMath::PerlinNoise2D(FVector2D(X,Y));
}

template<class TUpload>
void Skyline(TUpload& Upload){
    const double End=alpin::Finish;
    const double Base=alpin::height(End,alpin::center(End));
    // Sample one continuous surface per range. Shared normals soften the
    // scree slopes while coherent erosion channels cut across the snow line.
    UMaterialInterface* Tint=nullptr;
    if(FPackageName::DoesPackageExist(TEXT("/Game/Alpine/M_Lodge")))
        Tint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Alpine/M_Lodge.M_Lodge"));
    for(int Layer=0;Layer<3;++Layer){
        FAlpinBatch Range;
        const double Scale=Layer==0?1.:Layer==1?.59:.32;
        const double Depth=Layer==0?3240.:Layer==1?1780.:960.;
        const int32 Cols=Layer==0?1850:1100,Rows=Layer==0?240:142,Stride=Cols+1;
        const int32 Count=Stride*(Rows+1);
        Range.P.Reserve(Count);Range.I.Reserve(6*Cols*Rows);
        Range.N.Reserve(Count);Range.Colors.Reserve(Count);
        for(int32 I=0;I<=Rows;++I){
            const double T=double(I)/Rows;
            for(int32 J=0;J<=Cols;++J){
                const double Y=(double(J)/Cols-.5)*Depth*3.85;
                const double Q=Y/Scale+Layer*1627.;
                const double R=Q+185.*Noise(.0015*Q,1.7*T)+36.*Noise(.006*Q,3.*T);
                double Summit=240.;
                for(auto Peak:{FVector2D(-4580,1260),FVector2D(-3100,1030),FVector2D(-2050,1510),
                    FVector2D(-1560,1170),FVector2D(-810,880),FVector2D(210,645),FVector2D(1230,1220),
                    FVector2D(1660,1390),FVector2D(2880,890),FVector2D(3900,1360),FVector2D(4980,990)})
                    Summit=FMath::Max(Summit,Peak.Y-std::abs(R-Peak.X)*(R<Peak.X?.87:1.13));
                double Rock=0.;
                for(double F:{1.,2.1,4.4,9.3,19.5,41.})
                    Rock+=(.23-std::abs(Noise(R*.0029*F,T*2.7*F+7.4)))*305./std::pow(F,.86);
                const double Ridge=Depth*(1.+.13*Noise(Q*.00093,7.1));
                const double X=End+90.+T*Ridge;
                const double Z=Base-245.+T*(205.+Scale*((Layer==0?.79:Layer==1?.51:.40)*Summit+.64*Rock))
                    -Scale*std::sin(alpin::Pi*T)*(217.+Noise(Q*.002,T*2.)*121.);
                Range.P.Emplace(X*100.,Y*100.,Z*100.);
                if(I&&J){
                    const int32 K=Range.P.Num()-1;
                    Range.I.Append({K-Stride-1,K-Stride,K-1,K-1,K-Stride,K});
                }
            }
        }
        for(int32 K=0;K<Count;++K){
            const int32 J=K%Stride;
            const FVector Across=Range.P[J<Cols?K+1:K]-Range.P[J?K-1:K];
            const FVector Up=Range.P[K<Count-Stride?K+Stride:K]-Range.P[K>=Stride?K-Stride:K];
            const FVector N=FVector::CrossProduct(Up,Across).GetSafeNormal();
            Range.N.Add(N);
            const FVector P=Range.P[K]*.01;
            const double Grain=Noise(P.Y*.089,P.Z*.16);
            const double Beds=Noise(P.Y*.021,(P.Z+.27*P.Y)*.12);
            const double Cover=FMath::Clamp((N.Z+.08*Beds+.09*Grain-.665)*4.7,0.,1.);
            const auto Stone=FLinearColor(.083f,.105f,.14f)*float(1.+.44*Beds+.26*Grain);
            const auto Snow=FLinearColor(.73f,.84f,.96f)*float(.93+.07*Grain);
            auto Color=FMath::Lerp(Stone,Snow,float(Cover*Cover*(3.-2.*Cover)));
            Color=FMath::Lerp(Color,FLinearColor(.23f,.38f,.58f),float(.24-.092*Layer));
            Color.A=1.f;
            Range.Colors.Add(Color);
        }
        Upload(Range,FColor(185,207,230),Tint,false);
    }
}

static void Block(FAlpinBatch& B,FVector P,FVector X,FVector Y,FVector Z){
    for(int I:{-1,1}){
        auto Face=[&](FVector A,FVector U,FVector W){
            const FVector C=P+A*I;
            if(I>0)B.Tri(C-U-W,C+U-W,C+U+W);
            else B.Tri(C-U-W,C-U+W,C+U+W);
            if(I>0)B.Tri(C-U-W,C+U+W,C-U+W);
            else B.Tri(C-U-W,C+U+W,C+U-W);
        };
        Face(X,Y,Z);Face(Y,Z,X);Face(Z,X,Y);
    }
}

// A crossing above the piste. Towers and cabins stay outside the racing line.
template<class TSurface,class TUpload>
void Lift(double At,TSurface& Ground,TUpload& Upload,UInstancedStaticMeshComponent* Omega){
    FAlpinBatch Steel,Paint,Glass,Frost;
    const FVector Z(0,0,1),X(1,0,0),Y(0,1,0);
    const double Mid=alpin::center(At), H=Ground(At,Mid);
    auto Wire=[&](double D,int Lane){
        return FVector(At+D*.46+Lane*2.4,Mid+D,H+16.-.054*D+.00095*D*D)*100.;
    };
    for(int Side:{-1,1}){
        const double D=Side*54.;
        const FVector Top=Wire(D,0);
        const FVector Bottom(Top.X,Top.Y,100.*(Ground(Top.X*.01,Top.Y*.01)-2.));
        Steel.Segment(Bottom,Top,43,10);
        Block(Steel,Top,X*365,Y*32,Z*29);
        for(int Lane:{-1,1})Steel.Segment(Top-Z*275,Wire(D,Lane),17);
    }
    for(int Lane:{-1,1}){
        for(int D=-216;D<216;D+=6)Steel.Segment(Wire(D,Lane),Wire(D+6,Lane),3.,5);
        for(int N=-2;N<=2;++N){
            const double D=N*54.+Lane*13.+6.;
            const FVector Hook=Wire(D,Lane),Cab=Hook-Z*235.;
            const FVector A=FVector(1.,-.46,0.).GetSafeNormal(),B=FVector::CrossProduct(Z,A);
            if(Omega){
                if(Hook.Z>100.*Ground(Hook.X*.01,Hook.Y*.01)+650.)
                    Omega->AddInstance(FTransform(FRotator(0,B.Rotation().Yaw,0),Hook),true);
                continue;
            }
            Steel.Segment(Hook,Cab+Z*94.,8.);
            Block(Paint,Cab-Z*61.,A*106,B*114,Z*42);
            Block(Glass,Cab+Z*31.,A*104,B*112,Z*53);
            Block(Frost,Cab+Z*89.,A*111,B*118,Z*8);
            Block(Steel,Cab-Z*105.,A*84,B*91,Z*7);
            for(int Side:{-1,1})for(int K:{-1,0,1})
                Block(Steel,Cab+A*(Side*105.)+B*(K*109.)+Z*31.,A*3,B*4,Z*54);
        }
    }
    Upload(Steel,FColor(43,57,79));Upload(Paint,FColor(235,43,33));
    Upload(Glass,FColor(20,65,91));Upload(Frost,FColor(236,245,251));
}

// Mesh details are relative to the moving body parts. One mesh per attachment
// keeps the race number and the goggle strap aligned through every replay pose.
template<class TMaterial>
void RacingKit(AActor* Owner,const TArray<TObjectPtr<UStaticMeshComponent>>& Parts,TMaterial Material){
    const FColor Ink(12,27,51),Red(247,49,22),White(250,254,255),Gold(255,172,26),Aqua(14,206,227);
    auto Attach=[&](int Part){
        auto* Piece=NewObject<UProceduralMeshComponent>(Owner);
        Piece->SetupAttachment(Parts[Part].Get());
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCanEverAffectNavigation(false);
        Piece->RegisterComponent();
        return Piece;
    };
    auto Add=[&](UProceduralMeshComponent* Piece,FAlpinBatch& B,FColor Tint){
        const int Section=Piece->GetNumSections();
        Piece->CreateMeshSection_LinearColor(Section,B.P,B.I,B.N,B.UV,TArray<FLinearColor>(),B.Tangents,false,false);
        Piece->SetMaterial(Section,Material(Tint));
    };
    auto Band=[](FAlpinBatch& B,double Z0,double Z1,double R0,double R1){
        for(int I=0;I<32;++I){
            const double T=2.*alpin::Pi*I/32.,U=2.*alpin::Pi*(I+1)/32.;
            auto Point=[](double A,double Z,double R){return FVector(R*std::cos(A),R*std::sin(A),Z);};
            const FVector A=Point(T,Z0,R0),C=Point(U,Z1,R1);
            B.Tri(A,Point(U,Z0,R0),C);B.Tri(A,C,Point(T,Z1,R1));
        }
    };
    auto* Bib=Attach(1);
    FAlpinBatch Jersey,Trim,Waist,Number;
    Band(Waist,-34.,-23.,39.,46.);
    Band(Trim,-23.,-19.,46.,49.);
    Band(Jersey,-19.,0.,49.,52.);
    Band(Jersey,0.,15.,52.,52.);
    Band(Trim,15.,19.,52.,50.);
    Band(Waist,19.,28.,50.,43.);
    // The white bib is cylindrical at the centre, so wrap the digits onto it.
    auto Mark=[&](double X0,double Z0,double X1,double Z1){
        auto At=[](double X,double Z){return FVector(-53.*std::cos(X/53.),53.*std::sin(X/53.),Z);};
        const int Count=FMath::CeilToInt((X1-X0)/3.);
        for(int I=0;I<Count;++I){
            const double A=FMath::Lerp(X0,X1,double(I)/Count),B=FMath::Lerp(X0,X1,double(I+1)/Count);
            Number.Quad(At(A,Z0),At(B,Z0),At(B,Z1),At(A,Z1));
        }
    };
    Mark(-20,8,-3,12);Mark(-8,-1,-3,9);Mark(-20,-4,-3,0);
    Mark(-20,-13,-15,-3);Mark(-20,-15,-3,-11);
    Mark(2,8,19,12);Mark(14,-4,19,9);Mark(11,-15,16,-3);
    Add(Bib,Jersey,White);Add(Bib,Trim,Aqua);Add(Bib,Waist,Ink);Add(Bib,Number,Ink);
    auto* Helmet=Attach(2);
    FAlpinBatch Strap,Edge,Stripe;
    Band(Strap,-11.,6.,50.,51.);
    Band(Edge,6.,10.,51.,50.);
    Band(Edge,-15.,-11.,48.,50.);
    for(int I=0;I<24;++I){
        auto Top=[](int K,double Y){
            const double A=K*alpin::Pi/24.;
            return FVector(50.6*std::cos(A),Y,50.6*std::sin(A));
        };
        Stripe.Quad(Top(I,-6.),Top(I,6.),Top(I+1,6.),Top(I+1,-6.));
    }
    Add(Helmet,Strap,Ink);Add(Helmet,Edge,White);Add(Helmet,Stripe,Gold);
    for(int Offset:{7,18}){
        auto* Boot=Attach(Offset+2);
        FAlpinBatch Buckles;
        for(int Level:{-23,13})Block(Buckles,FVector(0,0,Level),FVector(51,0,0),FVector(0,51,0),FVector(0,0,5));
        Add(Boot,Buckles,Gold);
        auto* Sleeve=Attach(Offset+6);
        FAlpinBatch Arm,Cuff;
        Band(Arm,-15.,1.,49.,51.);
        Band(Cuff,1.,10.,51.,50.);
        Add(Sleeve,Arm,White);Add(Sleeve,Cuff,Ink);
        auto* Thigh=Attach(Offset+4);
        FAlpinBatch Suit;
        Band(Suit,-15.,4.,49.,51.);
        Add(Thigh,Suit,Red);
    }
}
}
