# SKI **DOWNHILL LEGENDS**

*Every hundredth counts.*

A downhill ski racing prototype for Windows built with Unreal Engine 5.9 and C++. The source includes the race simulation, course profiles and procedural mountain generation.

## Build the editor target

Install Unreal Engine 5.9 and Visual Studio with the Game development with C++ workload. From the repository root, run PowerShell with your local engine path.

```powershell
.\Build-Unreal.ps1 -EngineRoot 'E:\Epic Games\UE_5.9'
```

The internal Unreal module and project file retain the name AlpinRacing. This source release excludes the local Content library, research files and Cup server. A fresh checkout lacks the rider, equipment and scenery assets used by the full game.
