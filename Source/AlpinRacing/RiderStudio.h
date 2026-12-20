#pragma once
#include "CoreMinimal.h"

// Presentation only. No link to Setup, control sampling, race tapes or the Cup.
struct FRiderStudio {
    enum Field : int32 { Model, Face, Skin, Beard, Suit, Pattern, Helmet, Lens, Strap, Gloves, Boots, Count };
    struct FLook {
        uint8 Value[Count]={};
        FString Encode() const;
        bool Decode(const FString& Text);
        void Change(int32 Row,int32 Delta);
        void Shuffle();
    };
    FLook Initial,Committed,Draft;
    FString Path,Error;
    bool Open=false,Portrait=false;
    int32 Row=0;
    float Angle=22.f;
#if !UE_BUILD_SHIPPING
    int32 Capture=0;
#endif
    bool Read();
    bool Write();
};
