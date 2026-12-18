# SKI DOWNHILL LEGENDS

**Every hundredth counts.** Downhill ski racing for Windows, built in C++ with Unreal Engine 5.9.

![Classic racer number 1 carving below the gondolas on Sonnenjoch](screenshots/sonnenjoch.png)

[Race from source](#race-from-source) · [Controls](#controls) · [Deutsch](#deutsch) · [Give feedback](https://github.com/Diamonblack/ski-downhill-legends/issues/new)

We used to spend whole evenings on one *Ski Challenge* course, chasing a hundredth of a second. When the original PC game ended, we missed that feeling. So we started building **Ski Downhill Legends**.

## Can you beat 1:11.195?

Our training pilot cleared all **20 gates on Sonnenjoch** in **1:11.195**. Try beating that time with the default setup. Start the turn a little earlier on your second run, then check your exit speed in the replay.

| ![The 2027 Classic racer in a downhill tuck with blue boots and a mirrored visor](screenshots/line.png) | ![TV replay with the race clock, speed and gate count](screenshots/replay.png) |
|:---:|:---:|
| **Classic 2027** · Racing tuck | **TV replay** · Check your speed |

Look for the red gondolas above the course. Follow the tracks behind your skis and watch where they break as you leave the snow. The simulation records your inputs at 100 Hz so you can replay each turn.

*Captured in Unreal Engine on Sonnenjoch with the included Classic 2027 racer, skis and poles. Two shots use a close-up camera with the HUD hidden.*

## Race from source

This is a playable **Windows prototype**. You need **Unreal Engine 5.9** and **Visual Studio** with the **Game development with C++** workload. There is no standalone installer yet.

From the repository root, open PowerShell and set the path to your engine installation.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.9'
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Sonnenjoch -Procedural -Run
```

Press **Enter** at the start gate. The `-Procedural` flag selects the generated mountain. The build script verifies the bundled archives and unpacks the selected racer and shared equipment into `Content/` automatically. It preserves existing files.

**Remaster 2027** includes three animated racers. Start with **Classic** (number 1) or add `-Rider Sport` or `-Rider Woman` to the command above.

To watch a reference run first, try **Saslong**. Press **Enter** during the replay to take your own run from the top.

```powershell
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Saslong -Demo
```

<details>
<summary>Check the build without opening a game window</summary>

```powershell
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Saslong -Smoke
```

Look for `ALPIN_SMOKE_OK`. The training pilot drives a run, then the simulation replays the recorded inputs to verify the result.

</details>

## Controls

| On the piste | Key | Replay and camera | Key |
|---|---|---|---|
| Start / restart | `Enter` / `R` | Replay your run | `V` |
| Steer | `A` `D` or `←` `→` | Cycle cameras | `C` |
| Tuck / brake | `W` / `S` | Toggle quarter speed | `Y` |
| Toggle ghost | `G` | Seek to the next jump | `J` |
| Pause / resume | `P` | Toggle TV graphics | `H` |

## Deutsch

**Jede Hundertstel zählt.** Wir haben früher ganze Abende damit verbracht, bei *Ski Challenge* die schnellste Linie zu finden. Dieses Gefühl wollen wir mit Ski Downhill Legends zurück auf den PC bringen.

Schaffst du die **20 Tore am Sonnenjoch in weniger als 1:11,195**? So lange hat unser Trainingsfahrer mit den Standardeinstellungen gebraucht. [So startest du das Rennen unter Windows.](#race-from-source) Drücke **Enter**, steuere mit **A/D**, geh mit **W** in die Hocke und bremse mit **S**. Mit **V** siehst du deinen Lauf noch einmal. Wechsle mit **C** die Kamera und prüfe mit **Y** in Zeitlupe, wo du Tempo verloren hast.

**Remaster 2027** enthält drei animierte Fahrermodelle mit Ski und Stöcken. Das Startskript entpackt die benötigten Dateien automatisch und lässt vorhandene Dateien unverändert. Standardmäßig fährst du mit **Classic** (Startnummer 1). Für die anderen Modelle ergänze den Startbefehl um `-Rider Sport` oder `-Rider Woman`.

## Project scope

The public build supports offline racing on the built-in Modern courses. The project and module are named `AlpinRacing`. The scenery is generated in code. The repository includes the Remaster 2027 racers, their animations, materials and equipment. Imported tracks, the rest of the local asset library, research files, import tools and the Cup server are excluded. Legacy mode and SC16 tracks require separate local files.

**How did your run go?** [Share your time or tell us which gate gave you trouble](https://github.com/Diamonblack/ski-downhill-legends/issues/new). Include the course, camera angle and what happened so we can replay the same section.
