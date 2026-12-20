<p align="center">
  <img src="legends.svg" width="100%" alt="Ski Downhill Legends · Stelvio, Bormio · 28 Dec 2026">
</p>

<p align="center">
  <strong>Every hundredth counts.</strong> &nbsp; Downhill ski racing for Windows · Unreal Engine 5.9 · C++
</p>

<p align="center">
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/releases/download/v0.1.0-preview.1/SkiDownhillLegends-Windows-x64.zip"><strong>Download for Windows</strong></a> &nbsp; · &nbsp;
  <a href="#race-from-source">Build from source</a> &nbsp; · &nbsp;
  <a href="#race-tv">Race TV</a> &nbsp; · &nbsp;
  <a href="#controls">Controls</a> &nbsp; · &nbsp;
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/wiki">Wiki (DE)</a> &nbsp; · &nbsp;
  <a href="#deutsch">Deutsch</a> &nbsp; · &nbsp;
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/issues/new">Share your time</a>
</p>

**Bormio, Italy · Men's downhill** &nbsp; [Training on 26–27 December · Race on Monday, 28 December 2026 at 11:30 CET](https://www.fis-ski.com/DB/general/event-details.html?eventid=62997&racecodex=0024&seasoncode=2027&sectorcode=AL)

![A racer in a low tuck carving out of the forest on the Stelvio, with snow spraying off the skis](screenshots/stelvio-carve.png)

*Stelvio in Modern · Captured in Unreal Engine with the Classic racer and local scenery. The public source build generates the mountain. The Windows preview uses a simpler skier.*

## Race the Stelvio

Can you beat **1:46.308** through **40 gates**? Our training pilot gained **2.177 seconds** by turning earlier, taking a tighter line and absorbing four crests. Hold **Space** about 0.8 seconds before the first crest and release it after takeoff. Then watch your landing at quarter speed with **V** and **Y**.

| ![The first red gates and the valley below the start](screenshots/stelvio-start.png) | ![The skier airborne above the first roll with the mountains behind](screenshots/stelvio-jump.png) |
|:---:|:---:|
| **Out of the start** · 50 km/h | **First jump** · 128 km/h |
| ![Bib number one leaning into the turn below the lift](screenshots/stelvio-line.png) | ![Looking uphill through the red Bormio finish arch between the stands](screenshots/stelvio-finish.png) |
| **After gate 10** · 118 km/h | **Finish approach** · 118 km/h |

The speeds come from the replay shown here. The [training benchmark](../Docs/Modern-Fahrphysik.md) uses the February 2026 course reference. The [December gate positions](../Config/Rennfokus.json) are still unconfirmed.

## Race TV

![Stelvio chase camera showing the training pilot nine hundredths ahead at the split](screenshots/stelvio-tv.png)

The green **−0.09** on the right means the training pilot is nine hundredths ahead of the comparison run. Red means you are behind. The race clock is at the bottom right.

- **H** switches between the race broadcast and the gameplay HUD.
- **F8** switches between classic TV graphics and detailed analysis with a speed or time-gap chart.
- **C** changes cameras. In a replay, press **J** to jump to the next takeoff.

## Windows quick start

**Windows x64 preview · 319 MB** · Extract the entire ZIP and run **Ski Downhill Legends.exe**. The unsigned preview uses a simple procedural skier. [Release notes and checksum](https://github.com/Diamonblack/SkiDownhillLegends/releases/tag/v0.1.0-preview.1)

**In the Windows menu** · Select **Stelvio** for Bormio. The linked course picker shows the current source build. The older Windows preview lists nine courses.

1. Use **Tab** / **Shift+Tab** or **↓** / **↑** to move the white outline. Press **Enter** on the course name to open the [course picker](screenshots/courses.png). Choose **Stelvio** with **↑** / **↓** and confirm with **Enter**.
2. On **Wetter** (weather), use **←** / **→** to change the setting directly. **F1** opens the controls from the main menu. **Esc** closes the open panel or exits from the main menu. **F11** maximizes or restores the window.
3. Focus **Abfahrt starten** (start race) and press **Enter** to launch the game.

**On the piste** · Press **Enter** again at the gate to start your run. Steer with **A** / **D**. [All race and replay controls](#controls)

## Join the project

[Windows downloads](https://github.com/Diamonblack/SkiDownhillLegends/releases) · [Report a bug or idea](https://github.com/Diamonblack/SkiDownhillLegends/issues/new/choose) · [Starter tasks](https://github.com/Diamonblack/SkiDownhillLegends/labels/good%20first%20issue) · [Contribution guide](CONTRIBUTING.md)

Playtest a course, help improve the German race menu or compare two replays. English and German are welcome. Read the [license](../LICENSE.md) and [asset notices](../NOTICE.md) before reusing material.

We used to spend whole evenings on one *Ski Challenge* course, chasing a hundredth of a second. When the original PC game ended, we missed that feeling. So we started building **Ski Downhill Legends**.

## Race from source

This is a playable **Windows prototype**. You need **Unreal Engine 5.9** and **Visual Studio** with the **Game development with C++** workload. There is no standalone installer yet.

1. [Download the source ZIP](https://github.com/Diamonblack/SkiDownhillLegends/archive/refs/heads/main.zip) and extract it, or clone this repository.
2. Open PowerShell in the folder containing `Build-Unreal.ps1`. Set `$engine` to your Unreal installation and run the commands below.
3. Press **Enter** at the start gate. Use **A** and **D** to steer, **W** to tuck and **S** to brake.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.9'
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Stelvio -Procedural -Run
```

**Windows race menu** · With the same prerequisites, run `.\Launcher\Build.ps1` in PowerShell and double-click **Ski Downhill Legends.exe** in the project folder. If Unreal is installed in a custom folder, set the environment variable `UE_5_9_ROOT` to that folder before launching. The menu is in German.

**Choose your racer** &nbsp; · &nbsp; Classic starts with bib **1** by default. Add `-Rider Sport` or `-Rider Woman` to the launch command to switch racers.

<details>
<summary><strong>Watch a reference run on the Stelvio</strong></summary>

Use the same PowerShell window. Press **Enter** during the replay to start your own run from the top.

```powershell
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Stelvio -Demo
```

</details>

<details>
<summary><strong>Check the build without opening a game window</strong></summary>

```powershell
.\Build-Unreal.ps1 -EngineRoot $engine -RacingMode Modern -Piste Stelvio -Smoke
```

Look for `ALPIN_SMOKE_OK`. The training pilot drives a run and the simulation replays the recorded inputs to verify the result.

</details>

<details>
<summary><strong>Included assets and project scope</strong></summary>

The public build supports offline racing on the built-in Modern courses. The `-Procedural` flag selects the generated mountain. The simulation records inputs at 100 Hz for replays.

The build script verifies the [Remaster 2027 archives](../Remaster2027/) and unpacks the selected racer, animations, materials, skis and poles into `Content/`. Existing files are preserved.

The Unreal project and module are named `AlpinRacing`. Imported tracks, the rest of the local asset library, research files, import tools and the Cup server are excluded. Legacy mode and SC16 tracks require separate local files.

</details>

## Controls

| On the piste | Key | Replay and camera | Key |
|:---|:---|:---|:---|
| Start / restart | `Enter` / `R` | Replay your run | `V` |
| Steer | `A` `D` or `←` `→` | Cycle cameras | `C` |
| Tuck / brake | `W` / `S` | Toggle quarter speed | `Y` |
| Toggle ghost | `G` | Seek to the next jump | `J` |
| Pause / resume | `P` | Toggle TV graphics | `H` |
| Toggle team radio | `M` | Classic TV / analysis | `F8` |

## Deutsch

[Windows-Downloads](https://github.com/Diamonblack/SkiDownhillLegends/releases) · [Fehler und Ideen melden](https://github.com/Diamonblack/SkiDownhillLegends/issues/new/choose) · [Mitentwickeln](CONTRIBUTING.md)

**Jede Hundertstel zählt.** Früher haben wir bei *Ski Challenge* ganze Abende damit verbracht, die schnellste Linie zu finden. Dieses Gefühl wollen wir mit Ski Downhill Legends zurück auf den PC bringen.

**Bormio · Stelvio** · [Training am 26. und 27. Dezember, Abfahrt am Montag, 28. Dezember 2026 um 11:30 Uhr MEZ](https://www.fis-ski.com/DB/general/event-details.html?eventid=62997&racecodex=0024&seasoncode=2027&sectorcode=AL)

Schaffst du die **40 Tore in weniger als 1:46,308**? Diese [Trainingszeit](../Docs/Modern-Fahrphysik.md) stammt aus dem Spiel. Die Torsetzung basiert auf der Referenz vom Februar 2026. Für Dezember steht sie noch aus.

Die Bilder zeigen die lokale Entwicklungsversion mit Classic und der Bormio-Kulisse. Der öffentliche Quellcode erzeugt die Berglandschaft prozedural.

**Direkt spielen** · [Windows-ZIP herunterladen](https://github.com/Diamonblack/SkiDownhillLegends/releases/download/v0.1.0-preview.1/SkiDownhillLegends-Windows-x64.zip), komplett entpacken und **Ski Downhill Legends.exe** öffnen. Die Vorschau enthält einen einfachen Fahrer.

**Im Windows-Menü** · Wähle **Stelvio** für Bormio. Die verlinkte Streckenauswahl zeigt den aktuellen Entwicklungsstand. Die ältere Windows-Vorschau enthält neun Streckenvarianten.

1. Mit **Tab** / **Umschalt+Tab** oder **↓** / **↑** verschiebst du den weißen Rahmen. Drücke auf dem Streckennamen **Enter**, um die [Streckenauswahl](screenshots/courses.png) zu öffnen. Wähle **Stelvio** mit **↑** / **↓** und bestätige mit **Enter**.
2. Auf **Wetter** wechselst du mit **←** / **→** direkt die Einstellung. **F1** öffnet im Hauptmenü die Steuerung. **Esc** schließt die offene Ansicht oder beendet im Hauptmenü den Launcher. **F11** wechselt zwischen maximiertem Fenster und normaler Fenstergröße.
3. Wähle **Abfahrt starten** und drücke **Enter**, um das Spiel zu öffnen.

**Auf der Piste** · Drücke am Starttor erneut **Enter**. Lenke mit **A/D**, geh mit **W** in die Hocke und bremse mit **S**. Mit **V** siehst du deinen Lauf noch einmal. Wechsle mit **C** die Kamera und prüfe mit **Y** in Zeitlupe, wo du Tempo verloren hast.

- **Selbst kompilieren** &nbsp; [Anleitung für Windows](#race-from-source). Du brauchst Unreal Engine 5.9 und Visual Studio mit der Workload „Spieleentwicklung mit C++“.
- **Fahrer wählen** &nbsp; Das Skript entpackt die benötigten Dateien automatisch. Du startest mit Classic (Startnummer 1). Für die anderen Modelle ergänze den Befehl um `-Rider Sport` oder `-Rider Woman`.
- **Rennübertragung** &nbsp; Mit **H** wechselst du zur TV-Ansicht und mit **F8** zwischen klassischer Einblendung und detaillierter Analyse. Beim Zeitvergleich bedeutet Grün Vorsprung und Rot Rückstand.

---

<p align="center">
  <strong>How did your run go?</strong><br>
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/issues/new">Post your time or tell us which gate gave you trouble</a>
  &nbsp; · &nbsp; <a href="#race-from-source">Back to the start</a>
</p>
