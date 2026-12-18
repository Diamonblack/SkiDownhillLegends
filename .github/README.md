# SKI **DOWNHILL LEGENDS**

*Every hundredth counts.*

When the original *Ski Challenge* was discontinued on PC, we missed the thrill of racing the same course again and again to shave a hundredth of a second off our best time. We kept looking for a PC successor that captured that feeling with modern visuals and physics. We still haven't found one, so we started building **Ski Downhill Legends**.

## About the project

Ski Downhill Legends is a downhill ski racing prototype for Windows built with Unreal Engine 5.9 and C++. The source includes the race simulation, course profiles and procedural mountain generation.

## Run a race from source

Install Unreal Engine 5.9 and Visual Studio with the Game development with C++ workload. In PowerShell, set the path to your engine installation and run these commands from the repository root.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.9'
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Saslong -Smoke
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Saslong -Demo
```

The first command builds the editor target and runs a headless race. Look for `ALPIN_SMOKE_OK`. The second opens the replay. Press **Enter** to race, steer with **A/D** or the arrow keys, tuck with **W** and brake with **S**. Use `-Run` in place of `-Demo` to start at the gate.

On a fresh checkout the script selects a procedural rider, skis and terrain using Unreal's built-in shapes and materials. The training pilot generates the reference run in memory and checks it by replaying the inputs. No saved races or downloaded game content are required for this mode.

## Scope of this release

The Unreal project and module are named AlpinRacing. The repository excludes the local Content library, imported tracks, research files, import tools and Cup server. SC16 courses and Legacy mode require separate local files. The public build supports offline racing on the built-in Modern courses.
