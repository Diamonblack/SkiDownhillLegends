// Paris TV time, not race time. Placements and dimensions are visual estimates.
// Use the actual terrain on both banks. Positive offsets are skier's right.
void BuildStelvioFixtures(AActor* Owner,const FAlpineRegion& Region,UMaterialInterface* Material){
    if(!Material)return;
    using namespace alpin::stelvio;
    const double End=alpin::Finish;
    auto Ground=[&](double X,double D){
        const double Y=alpin::center(X)+D;
        return FVector(X,Y,Region.Height(X,Y));
    };
    const FColor Green(16,87,68),Crimson(166,22,44),Navy(29,43,65);
    FRaceFixtures Start,Forest,Crest,Lower,Finish;
    // 00:02.36 and Ravelli 00:28. Leave the pole rests and the start gate clear.
    Start.Clock(Owner,Ground(.85,-3.42));
    for(int Side:{-1,1}){
        const FVector Foot=Ground(0,Side*1.14);
        Start.Block(Foot+FVector(0,0,.79),FVector(.29,.265,1.43),Navy);
        for(double Level:{.24,1.31})Start.Block(Foot+FVector(0,0,Level),FVector(.31,.28,.046),Start.White);
        Start.Block(Foot+FVector(0,0,1.535),FVector(.31,.28,.12),Start.White);
        Start.Peaks(Foot+FVector(-.16,0,.99),FVector::RightVector,.07,Start.White);
    }
    Start.Panel(Owner,Ground(79.,22.5),166.,Navy,TEXT("BORMIO"),8.,1.62);
    Start.Panel(Owner,Ground(101.,22.5),170.,Navy,TEXT("STELVIO"),8.,1.62);
    // 00:07.32 and 00:16.16. Stagger panels behind the fence along the wooded bend.
    Forest.Panel(Owner,Ground(670.,-23.),-165.,Green,TEXT("STELVIO"),8.,2.15);
    Forest.Panel(Owner,Ground(698.,-24.),-154.,Green,TEXT("BORMIO"),8.5,2.1);
    Forest.Panel(Owner,Ground(718.,-22.8),52.,Green,TEXT("STELVIO"),8.,2.25);
    // 00:57.00. The truss stands on the bank, never across the race line.
    Crest.Screen(Owner,Ground(1936.,-21.8),-1,TEXT("BORMIO"));
    Crest.Panel(Owner,Ground(1909.,-22.8),29.,Navy,TEXT("STELVIO"),8.,1.8);
    Lower.Panel(Owner,Ground(2724.,22.8),-32.,Green,TEXT("BORMIO"),8.,1.85);
    // 01:14.80. Descending sequence of boards opposite the padded mast line.
    for(double Gap:FinishSigns)
        Finish.Panel(Owner,Ground(End-Gap,24.6),-10.,Crimson,TEXT("STELVIO"),10.2,2.44);
    for(double Gap:{112.,71.,37.,8.})
        Finish.Mast(Ground(End-Gap,-28.5),16.8,-1);
    for(const auto& Site:CameraDecks)
        Finish.CameraDeck(Ground(End+Site.station,Site.offset),Site.offset>0.?1:-1);
    // Paris 01:21–01:24. Keep the centre of the braking apron clear.
    for(int S:{-1,1})for(int K=0;K<16;++K)
        Finish.Barrier(Ground(End+3.5+5.*K,18.79*S),S,K);
    const FVector Z=FVector::UpVector,Y=FVector::RightVector;
    const double Crown=FMath::Max(Ground(End,-ArchFoot).Z,Ground(End,ArchFoot).Z)+ArchRise;
    const FVector Centre(End,alpin::center(End),Crown);
    for(int S:{-1,1}){
        const FVector Foot=Ground(End,ArchFoot*S);
        const FVector Timing=Ground(End+.85,19.65*S);
        Finish.Block(Timing+Z*.38,FVector(.54,2.8,.94),Navy);
        Finish.Label(Owner,Timing+FVector(.285,0,.42),FRotator::ZeroRotator,TEXT("TIMING"),.42,Finish.White);
        for(int Face:{-1,1}){
            const FVector Out(Face,0,0);
            Finish.Peaks(Centre+Out*.65+Y*(S*12.7),Y,1.26,Finish.White);
            for(double H:{.75,1.12,3.8}){
                const double U=(H+.35)/(Crown-Foot.Z+.35);
                const FVector P0=Foot+Y*(S*2.65*U)+Z*H+Out*.625;
                Finish.Block(P0,FVector(.05,.96,.095),Finish.White);
            }
        }
    }
    int32 Triangles=0;
    for(FRaceFixtures* Zone:{&Start,&Forest,&Crest,&Lower,&Finish}){
        Zone->Send(Owner,Material,true);
        Triangles+=Zone->I.Num()/3;
    }
    UE_LOG(LogTemp,Display,TEXT("ALPINE_FIXTURES groups=5 triangles=%d collision=none"),Triangles);
}
