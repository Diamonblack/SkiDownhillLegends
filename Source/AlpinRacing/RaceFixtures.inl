// Venue-independent models. Local X is the front, Z is up. All dimensions in metres.
// FScenery packs the painted faces of nearby fixtures into one non-colliding mesh.
struct FRaceFixtures : FScenery {
    const FColor Ink{19,31,50}, Metal{104,118,128}, White{240,245,248}, Pad{37,112,159}, Red{176,21,48};
    void Beam(FVector A,FVector B,double Width,FColor Tint,double Depth=0.){
        Block((A+B)*.5,FVector((B-A).Size(),Width,Depth>0.?Depth:Width),Tint,(B-A).Rotation());
    }
    void Drum(FVector A,FVector B,double R,double EndR,FColor Tint,int Steps=12){
        const FVector Axis=(B-A).GetSafeNormal();
        FVector U,V; Axis.FindBestAxisVectors(U,V);
        if(FVector::DotProduct(FVector::CrossProduct(U,V),Axis)<0.)V=-V;
        auto Rim=[&](int K){
            const double T=UE_DOUBLE_PI*2.*K/Steps;
            return U*std::cos(T)+V*std::sin(T);
        };
        for(int K=0;K<Steps;++K){
            const FVector L=Rim(K),H=Rim(K+1);
            Face(A+L*R,A+H*R,B+H*EndR,B+L*EndR,Tint);
            Face(A,A+H*R,A+L*R,A+L*R,Tint);
            Face(B,B+L*EndR,B+H*EndR,B+H*EndR,Tint);
        }
    }
    void Label(AActor* Owner,FVector At,FRotator Rotation,const TCHAR* Caption,double Height,FColor Tint){
        auto* Text=NewObject<UTextRenderComponent>(Owner);
        Text->SetupAttachment(Owner->GetRootComponent());
        Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Text->SetCanEverAffectNavigation(false);
        Text->SetCastShadow(false);
        Text->SetCullDistance(36000.f);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(float(Height*100.));
        Text->SetText(FText::FromString(Caption));
        Text->SetTextRenderColor(Tint);
        Text->SetRelativeLocationAndRotation(At*100.,Rotation);
        Text->RegisterComponent();
    }
    void Peaks(FVector Origin,FVector Across,double Scale,FColor Tint){
        const FVector Z(0,0,Scale),Y=Across*Scale;
        const FVector Points[]={Origin-Y*1.6-Z*.42,Origin-Y*.55+Z*.48,Origin+Y*.1-Z*.09,Origin+Y*.63+Z*.32,Origin+Y*1.55-Z*.42};
        for(int I0=0;I0<4;++I0)Beam(Points[I0],Points[I0+1],.13*Scale,Tint);
    }
    // A transportable start clock, shown at zero. It has no connection to race timing.
    void Clock(AActor* Owner,FVector Base){
        auto At=[&](double X,double Y,double Z){return Base+FVector(X,Y,Z);};
        for(int S:{-1,1}){
            Beam(At(0,S*.32,.46),At(-.23,S*.52,-.065),.04,Metal);
            Beam(At(0,S*.32,.46),At(.35,S*.42,-.22),.04,Ink);
            Block(At(-.23,S*.52,.015),FVector(.24,.09,.04),Ink);
        }
        Block(At(0,0,.79),FVector(.18,1.22,.72),Ink);
        Block(At(-.099,0,.89),FVector(.023,1.13,.37),FColor(9,15,19));
        Block(At(-.06,0,1.165),FVector(.32,1.28,.042),Metal);
        Label(Owner,At(-.12,0,.55),FRotator(0,180,0),TEXT("START"),.175,White);
        const FColor Lime(216,248,81);
        for(double Y:{-.345,.078,.345})for(int S:{-1,1}){
            Block(At(-.12,Y+S*.085,.89),FVector(.02,.026,.228),Lime);
            Block(At(-.12,Y,.89+S*.126),FVector(.02,.165,.025),Lime);
        }
        for(int S:{-1,1})Block(At(-.12,-.134,.89+S*.055),FVector(.02,.033,.033),Lime);
        Beam(At(0,0,1.12),At(0,0,1.63),.1,Metal);
        Drum(At(.11,0,1.63),At(-.095,0,1.63),.405,.42,Ink,40);
        Drum(At(-.096,0,1.63),At(-.11,0,1.63),.383,.383,White,40);
        const FVector Hub=At(-.124,0,1.63);
        for(int K=0;K<60;++K){
            const double T=UE_DOUBLE_PI*K/30.;
            const FVector D(0,std::sin(T),std::cos(T));
            Beam(Hub+D*(K%5?.335:.289),Hub+D*.36,K%5?.009:.022,Ink);
        }
        Beam(Hub,Hub+FVector(0,0,.275),.027,Ink);
        Beam(Hub,Hub+FVector(0,-.17,.085),.036,Ink);
        Beam(Hub-FVector(.012,0,0),Hub+FVector(-.012,.21,-.205),.015,Red);
        Drum(Hub,Hub-FVector(.035,0,0),.04,.04,Red);
    }
    void Panel(AActor* Owner,FVector Base,double Yaw,FColor Fabric,const TCHAR* Caption,double Width,double Height){
        const FRotator Rot(0,Yaw,0);
        const FVector X=Rot.Vector(),Y=Rot.RotateVector(FVector::RightVector),Z=FVector::UpVector;
        const FVector Mid=Base+Z*(Height*.5);
        Block(Mid,FVector(.16,Width,Height),Fabric,Rot);
        Block(Base+Z*Height,FVector(.21,Width+.06,.065),White,Rot);
        for(int S:{-1,1}){
            const FVector Foot=Base+Y*(S*(Width*.5-.19));
            Beam(Foot-Z*1.35,Foot+Z*Height,.09,Metal);
            Beam(Foot+Z*(Height*.85),Foot-X*1.2-Z*.65,.095,Ink);
        }
        Peaks(Mid+X*.12-Y*(Width*.33),Y,Height*.38,White);
        Label(Owner,Mid+X*.12+Y*(Width*.108),Rot,Caption,Height*.68,White);
    }
    void Mast(FVector Base,double Height,int Side){
        const FVector Z=FVector::UpVector,Y(0,Side,0);
        const FVector Top=Base+Z*Height;
        Drum(Base-Z*.6,Top,.31,.16,Metal);
        for(int S:{-1,1}){
            Block(Base+FVector(S*.64,0,.62),FVector(1.265,1.82,2.1),Pad);
            Block(Base+FVector(S*.64,0,1.68),FVector(1.22,1.77,.075),FColor(99,165,197));
        }
        for(double H:{.36,1.32})Block(Base+Z*H,FVector(2.59,1.845,.06),Ink);
        for(double H:{3.,7.,11.})Drum(Base+Z*H,Base+Z*(H+.12),.31,.31,Ink);
        Beam(Top-FVector(2.1,0,0),Top+FVector(2.1,0,0),.16,Ink);
        for(int J=-2;J<=2;++J){
            const FVector C0=Top+FVector(J*.82,0,0);
            Beam(C0,C0-Y*.48+Z*.38,.09,Metal);
            const FVector Back=C0-Y*.45+Z*.4,Axis=-Y*.88-Z*.48;
            Drum(Back,Back+Axis*.42,.16,.38,Ink);
            Drum(Back+Axis*.425,Back+Axis*.45,.333,.33,White);
        }
    }
    void Screen(AActor* Owner,FVector Base,int Side,const TCHAR* Caption){
        const FVector X=FVector::ForwardVector,Z=FVector::UpVector,Front(0,-Side,0);
        for(int S:{-1,1}){
            const FVector Foot=Base+X*(S*4.85);
            Beam(Foot-Z*2.7,Foot+Z*6.8,.32,Metal);
            Block(Foot+Z*.5,FVector(.92,1.,2.85),Pad);
            Beam(Foot+Z*4.2,Foot-Front*2.6-Z*1.5,.15,Metal);
        }
        for(double H:{5.46,6.12})Beam(Base-X*5.+Z*H,Base+X*5.+Z*H,.13,Metal);
        for(int K=0;K<20;++K){
            Beam(Base+X*(K*.48-4.8)+Z*(K%2?6.12:5.46),
                 Base+X*(K*.48-4.32)+Z*(K%2?5.46:6.12),.085,White);
        }
        const FVector C0=Base+Z*3.48;
        Block(C0,FVector(8.9,.4,3.98),Ink);
        Block(C0+Front*.21,FVector(8.55,.06,3.64),FColor(37,71,94));
        Peaks(C0+Front*.34+Z*.45,X,1.46,White);
        Label(Owner,C0+Front*.28-Z*.94,Front.Rotation(),Caption,.92,White);
    }
    // A row of individual impact pads with stitched seams, top rolls and a lower skirt.
    void Barrier(FVector Base,int Side,int Index){
        const FVector In(0,-Side,0),Z=FVector::UpVector;
        const FColor Cloth=Index%3==1?White:Pad;
        Block(Base+Z*.61,FVector(4.975,.35,1.34),Cloth);
        Block(Base+Z*1.295,FVector(5.,.39,.085),Ink);
        Block(Base+Z*.135+In*.18,FVector(5.,.05,.14),Ink);
        Block(Base+FVector(-2.455,0,.68),FVector(.075,.38,1.19),Metal);
        Peaks(Base+Z*.75+In*.24,FVector::ForwardVector,.84,Index%3==1?Red:White);
    }
    void CameraDeck(FVector Base,int Side){
        const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
        const FVector Deck=Base+Z*6.;
        for(int S:{-1,1}){
            for(int T:{-1,1}){
                const FVector Corner=Base+X*(1.35*S)+Y*(1.35*T);
                Beam(Corner-Z*1.9,Corner+Z*7.1,.092,Metal);
            }
            for(int K=0;K<3;++K){
                const FVector P0=Base+Z*(K*2.);
                for(FVector Axis:{X,Y}){
                    const FVector P1=P0+(X+Y-Axis)*(1.35*S);
                    Beam(P1-Axis*1.35,P1+Axis*1.35,.082,Metal);
                    Beam(P1-Axis*1.35,P1+Axis*1.35+Z*2.,.065,Metal);
                    Beam(P1+Axis*1.35,P1-Axis*1.35+Z*2.,.065,Metal);
                }
            }
            for(FVector Axis:{X,Y}){
                const FVector Edge=Deck+(X+Y-Axis)*(1.35*S);
                for(double H:{.56,1.07})Beam(Edge-Axis*1.35+Z*H,Edge+Axis*1.35+Z*H,.064,Metal);
            }
        }
        Block(Deck,FVector(3.1,3.1,.23),Ink);
        const FVector Head=Deck+Z*1.53,Look=FVector(-.8,-Side*.6,.08).GetSafeNormal();
        for(int K=0;K<3;++K){
            const double A=K*2.*UE_DOUBLE_PI/3.;
            Beam(Head,Deck+FVector(.68*std::cos(A),.68*std::sin(A),.1),.093,Ink);
        }
        const FVector Body=Head+Z*.28;
        Block(Body,FVector(1.08,.55,.61),Metal,Look.Rotation());
        Drum(Body+Look*.44,Body+Look*1.08,.21,.33,Ink);
        Drum(Body+Look*1.085,Body+Look*1.11,.25,.25,Pad);
        Block(Body-Look*.63+Z*.23,FVector(.19,.62,.44),Ink,Look.Rotation());
        Beam(Body-Look*.35,Body-Look*1.08-Z*.24,.062,Metal);
    }
};
