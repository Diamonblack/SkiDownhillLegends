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
    // Folded, intersecting ridgelines. Each face is classified by exposure so
    // windblown rock shows through steep gullies and snow collects on shelves.
    for(int Layer=0;Layer<3;++Layer){
        FAlpinBatch Snow,Cliffs,Ice;
        const double Scale=Layer==0?1.:Layer==1?.68:.39;
        const double Distance=Layer==0?2670.:Layer==1?1580.:945.;
        const double Bias=Layer==0?0.:Layer==1?470.:-210.;
        constexpr int Cols=440, Rows=48;
        FVector Last[Cols+1]{};
        for(int I=0;I<=Rows;++I){
            const double T=double(I)/Rows;
            FVector Prev=FVector::ZeroVector,PrevBack=FVector::ZeroVector;
            for(int J=0;J<=Cols;++J){
                const double U=(J-Cols*.5)/Cols;
                const double Y=U*(6900.+Scale*5300.);
                const double Q=(Y+Bias)/Scale;
                const double R=Q+T*187.+Noise(.003*Q,T*2.7)*96.;
                double Crest=430.;
                for(auto Peak:{FVector2D(-3430,1100),FVector2D(-1920,1210),FVector2D(-1230,895),
                               FVector2D(-430,1320),FVector2D(210,824),FVector2D(1110,1500),
                               FVector2D(1670,1110),FVector2D(2690,1200),FVector2D(4100,1470)})
                    Crest=FMath::Max(Crest,Peak.Y-std::abs(R-Peak.X)*.94);
                const double Fold=Noise(.006*R,T*3.1+3.7)*154.+Noise(R*.016,T*6.)*74.+Noise(R*.047,T*11.)*38.;
                const double Z=Base-310.+T*(260.+Scale*(Crest*.89+Fold))+
                    Scale*std::sin(T*alpin::Pi)*(Fold+100.*Noise(Q*.004,1.3));
                const double X=End+Distance-(1.-T)*Distance*.81+Scale*(Fold*.68+Noise(.0025*Q,5.)*254.);
                const FVector P=FVector(X,Y,Z)*100.;
                if(I&&J){
                    auto Face=[&](FVector A,FVector B,FVector C){
                        FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
                        if(N.X>0.){Swap(B,C);N=-N;}
                        const double Drift=.62-.16*T+Noise(R*.012,T*7.7)*.15;
                        auto& Batch=N.Z<Drift?Cliffs:N.Z<Drift+.12?Ice:Snow;
                        Batch.Tri(A,B,C);
                    };
                    Face(PrevBack,Prev,Last[J]);Face(Last[J],Prev,P);
                }
                if(I)PrevBack=Last[J];
                Last[J]=P;Prev=P;
            }
        }
        Upload(Snow,FColor(211,228,249),nullptr,false);
        Upload(Ice,FColor(136,169,202),nullptr,false);
        Upload(Cliffs,Layer==0?FColor(69,92,124):FColor(48,72,97),nullptr,false);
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
void Lift(double At,TSurface& Ground,TUpload& Upload){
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
