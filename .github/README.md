# SKI **DOWNHILL LEGENDS**

*Every hundredth counts.*

When the original *Ski Challenge* was discontinued on PC, we missed the thrill of racing the same course again and again to shave a hundredth of a second off our best time. We kept looking for a PC successor that captured that feeling with modern visuals and physics. We still haven't found one, so we started building **Ski Downhill Legends**.

## About the project

Ski Downhill Legends is a downhill ski racing prototype for Windows built with Unreal Engine 5.9 and C++. The source includes the race simulation, course profiles and procedural mountain generation.

## Build the editor target

Install Unreal Engine 5.9 and Visual Studio with the Game development with C++ workload. From the repository root, run PowerShell with your local engine path.

```powershell
.\Build-Unreal.ps1 -EngineRoot 'E:\Epic Games\UE_5.9'
```

The internal Unreal module and project file retain the name AlpinRacing. This source release excludes the local Content library, research files and Cup server. A fresh checkout lacks the rider, equipment and scenery assets used by the full game.
