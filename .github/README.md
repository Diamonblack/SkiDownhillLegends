# SKI DOWNHILL LEGENDS

**Every hundredth counts.** Downhill ski racing for Windows, built in C++ with Unreal Engine 5.9.

![The view from above the blue gate on Sonnenjoch, with the next turns winding through the trees](screenshots/sonnenjoch.png)

[Race from source](#race-from-source) · [Controls](#controls) · [Deutsch](#deutsch) · [Give feedback](https://github.com/Diamonblack/ski-downhill-legends/issues/new)

We used to spend whole evenings on one *Ski Challenge* course, chasing a hundredth of a second. When the original PC game ended, we missed that feeling. So we started building **Ski Downhill Legends**.

## Can you beat 1:11.195?

Our training pilot cleared all **20 gates on Sonnenjoch** in **1:11.195**. Try beating that time with the default setup. Start the turn a little earlier on your second run, then check your exit speed in the replay.

| ![Chase camera following the skier through a red gate](screenshots/line.png) | ![TV replay showing a 20 metre jump and a speed of 88.4 km/h](screenshots/replay.png) |
|:---:|:---:|
| **Chase camera** · Line up the next gate | **TV replay** · Check your landing |

These in-game shots show the procedural skier, skis and terrain on Sonnenjoch in Modern mode. We paused a reference run for the captures and hid the HUD in two shots. The race simulation runs at 100 Hz and records your inputs for replay.

## Race from source

This is a playable **Windows prototype**. You need **Unreal Engine 5.9** and **Visual Studio** with the **Game development with C++** workload. There is no standalone installer yet.

From the repository root, open PowerShell and set the path to your engine installation.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.9'
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Sonnenjoch -Run
```

Press **Enter** at the start gate. To watch a reference run first, try **Saslong**. Press **Enter** during the replay to take your own run from the top.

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

## Project scope

The public build supports offline racing on the built-in Modern courses. The project and module are named `AlpinRacing`. A fresh checkout builds the scenery and skier using Unreal's built-in shapes and materials. The local content library, imported tracks, research files, import tools and Cup server are excluded. Legacy mode and SC16 tracks require separate local files.

**How did your run go?** [Share your time or tell us which gate gave you trouble](https://github.com/Diamonblack/ski-downhill-legends/issues/new). Include the course, camera angle and what happened so we can replay the same section.
