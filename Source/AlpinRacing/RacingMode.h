#pragma once
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Fixed for the lifetime of a race process. Content, controls, ghosts and
// native physics must all observe the same selection, including on restart.
namespace RacingMode {
inline bool SourceOnly(){
    static const bool Selected=FParse::Param(FCommandLine::Get(),TEXT("AlpinSourceOnly"));
    return Selected;
}
inline bool Remaster(){
    static const bool Selected=FParse::Param(FCommandLine::Get(),TEXT("AlpinRemaster"));
    return Selected;
}
inline bool Legacy(){
    static const bool Selected=[](){
        FString Mode;
        FParse::Value(FCommandLine::Get(),TEXT("RacingMode="),Mode);
        return Mode.Equals(TEXT("Legacy"),ESearchCase::IgnoreCase);
    }();
    return Selected;
}
}
