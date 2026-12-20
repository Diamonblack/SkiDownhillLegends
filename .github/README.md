<p align="center">
  <img src="legends.svg" width="100%" alt="Ski Downhill Legends · Stelvio, Bormio · 28 Dec 2026">
</p>

<p align="center">
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/releases/download/v0.1.0-preview.1/SkiDownhillLegends-Windows-x64.zip"><strong>Download Windows preview</strong></a> &nbsp; · &nbsp;
  <a href="#race-from-source"><strong>Build the latest version</strong></a> &nbsp; · &nbsp;
  <a href="#in-motion">Gameplay</a> &nbsp; · &nbsp;
  <a href="#controls">Controls</a> &nbsp; · &nbsp;
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/wiki">Wiki (DE)</a> &nbsp; · &nbsp;
  <a href="#deutsch">Deutsch</a>
</p>

[![A skier cutting a turn at speed on the Stelvio, with a cloud of snow trailing the outside ski](screenshots/stelvio-turn.webp)](screenshots/stelvio-turn.webp)

<p align="center">
  <strong>Stelvio &nbsp; / &nbsp; Bormio, Italy</strong> &nbsp; · &nbsp; 40 gates &nbsp; · &nbsp; 1,023 m vertical drop &nbsp; · &nbsp; 1:51.696 to beat
</p>

**Ski Downhill Legends** is a downhill racing game for Windows built with Unreal Engine 5.9 and C++. Pick a line, tuck through the fast sections and use the replay to find the turn that cost you time.

The [Windows preview](#windows-quick-start) has a simpler skier. The [current source build](#race-from-source) includes the rider editor and generates the mountain procedurally. The screenshots and replay show the local development build with the full Bormio scenery.

## In motion

[![Stelvio replay from the chase camera and trackside, including a jump and the finish in Bormio](screenshots/stelvio-replay.webp)](https://raw.githubusercontent.com/Diamonblack/SkiDownhillLegends/main/.github/screenshots/stelvio-replay.mp4)

[Download the 12-second replay (1080p MP4, 17.4 MB)](https://raw.githubusercontent.com/Diamonblack/SkiDownhillLegends/main/.github/screenshots/stelvio-replay.mp4) · [Race TV](#race-tv) · [Rider editor](#rider-editor)

## Race the Stelvio

The reference run takes **1:51.696**. On the same course, the training pilot clocked **1:53.698** on a late line and **1:51.443** on a tighter line with timed presses over the crests. Try pressing **Space** about 0.8 seconds before the first crest. Use **V** to replay the run and **Y** to study the landing at quarter speed.

| [![Looking down the opening pitch toward the valley](screenshots/stelvio-valley.webp)](screenshots/stelvio-valley.webp) | [![Skis clear of the snow above the trees on the first jump](screenshots/stelvio-air.webp)](screenshots/stelvio-air.webp) |
|:---:|:---:|
| **The opening pitch** · 56 km/h | **First jump** · 125 km/h |
| [![Bib number one passing a Bormio banner with snow spraying off the edges](screenshots/stelvio-edge.webp)](screenshots/stelvio-edge.webp) | [![The red Bormio arch and timing line seen from the finish area](screenshots/stelvio-arch.webp)](screenshots/stelvio-arch.webp) |
| **After gate 26** · 119 km/h | **The finish** · Bormio |

Open a gallery image to see the **4K** screenshot. The speeds and [training times](../Docs/Modern-Fahrphysik.md) come from the game’s `geo2` layout. Earlier course revisions have separate records.

**Men’s downhill** · [Training on 26–27 December and race on 28 December 2026 at 11:30 CET](https://www.fis-ski.com/DB/general/event-details.html?eventid=62997&racecodex=0024&seasoncode=2027&sectorcode=AL). The current course uses a February reference. [December gate positions remain unconfirmed.](../Config/Rennfokus.json)

## Race TV

![The airborne racer above Bormio at 1:16.5 with three split times on the right](screenshots/stelvio-broadcast.webp)

At **1:16.5** the skier is travelling at **124 km/h**. The green **−0.03** on the right means a lead of three hundredths at the last split. Red means you’re behind.

Press **H** to switch between the broadcast and gameplay displays. **F8** changes the TV graphics, **C** changes cameras and **J** seeks to the next takeoff in a replay.

## Rider editor

| [![The suit colour selection in the start house](screenshots/stelvio-studio.webp)](screenshots/stelvio-studio.webp) | [![Portrait view with a blue helmet and mirrored goggles](screenshots/stelvio-portrait.webp)](screenshots/stelvio-portrait.webp) |
|:---:|:---:|
| **Race kit** · Suit, gloves and boots | **Portrait** · Face, helmet and goggles |

In the current source build, press **X** at the start gate. Use the arrow keys to change your kit, **Q** and **E** to rotate, and **C** for a close-up. Press **Enter** to save or **X** to discard changes. Your choices stay on this PC and have no effect on race physics.

## Windows quick start

[**Download the Windows x64 preview · 319 MB**](https://github.com/Diamonblack/SkiDownhillLegends/releases/download/v0.1.0-preview.1/SkiDownhillLegends-Windows-x64.zip) · Extract the entire ZIP and run **Ski Downhill Legends.exe**. The unsigned preview uses a simple procedural skier. [Release notes and checksum](https://github.com/Diamonblack/SkiDownhillLegends/releases/tag/v0.1.0-preview.1)

**In the Windows menu** · Select **Stelvio** for Bormio. The linked course picker shows the current source build. The older Windows preview lists nine courses.

1. Use **Tab** / **Shift+Tab** or **↓** / **↑** to move the white outline. Press **Enter** on the course name to open the [course picker](screenshots/courses.png). Choose **Stelvio** with **↑** / **↓** and confirm with **Enter**.
2. On **Wetter** (weather), use **←** / **→** to change the setting directly. **F1** opens the controls from the main menu. **Esc** closes the open panel or exits from the main menu. **F11** maximizes or restores the window.
3. Focus **Abfahrt starten** (start race) and press **Enter** to launch the game.

**Watch first** · On **Stelvio**, select **Wetter → Sonne** to enable **Testfahrt** for a reference run. Choose **Abfahrt starten** to drive yourself.

**On the piste** · Press **Enter** again at the gate to start your run. Steer with **A** / **D**. [All race and replay controls](#controls)

## Join the project

[Windows downloads](https://github.com/Diamonblack/SkiDownhillLegends/releases) · [Report a bug or idea](https://github.com/Diamonblack/SkiDownhillLegends/issues/new/choose) · [Starter tasks](https://github.com/Diamonblack/SkiDownhillLegends/labels/good%20first%20issue) · [Contribution guide](CONTRIBUTING.md)

Playtest a course, help improve the German race menu or compare two replays. English and German are welcome. Read the [license](../LICENSE.md) and [asset notices](../NOTICE.md) before reusing material.

We used to spend whole evenings on one *Ski Challenge* course, chasing a hundredth of a second. When the original PC game ended, we missed that feeling. So we started building **Ski Downhill Legends**.

## Race from source

This is a playable **Windows prototype**. You need **Unreal Engine 5.9** and **Visual Studio** with the **Game development with C++** workload. There is no standalone installer yet.

1. Clone the repository with [Git LFS](https://git-lfs.com/) installed. Run `git lfs pull` in the project folder to fetch the rider materials. The [source ZIP](https://github.com/Diamonblack/SkiDownhillLegends/archive/refs/heads/main.zip) may contain only pointers to these files.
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

Schaffst du die **40 Tore in weniger als 1:51,696**? Das ist die [Referenzzeit](../Docs/Modern-Fahrphysik.md) für die aktuelle Spielversion `geo2`. Die Torsetzung basiert auf der Referenz vom Februar 2026. Für Dezember steht sie noch aus.

Die [Spielszenen](#in-motion) und [4K-Bilder](#race-the-stelvio) zeigen die lokale Entwicklungsversion mit der Bormio-Kulisse. Der öffentliche Quellcode erzeugt die Berglandschaft prozedural.

**Direkt spielen** · [Windows-ZIP herunterladen](https://github.com/Diamonblack/SkiDownhillLegends/releases/download/v0.1.0-preview.1/SkiDownhillLegends-Windows-x64.zip), komplett entpacken und **Ski Downhill Legends.exe** öffnen. Die Vorschau enthält einen einfachen Fahrer.

**Im Windows-Menü** · Wähle **Stelvio** für Bormio. Die verlinkte Streckenauswahl zeigt den aktuellen Entwicklungsstand. Die ältere Windows-Vorschau enthält neun Streckenvarianten.

1. Mit **Tab** / **Umschalt+Tab** oder **↓** / **↑** verschiebst du den weißen Rahmen. Drücke auf dem Streckennamen **Enter**, um die [Streckenauswahl](screenshots/courses.png) zu öffnen. Wähle **Stelvio** mit **↑** / **↓** und bestätige mit **Enter**.
2. Auf **Wetter** wechselst du mit **←** / **→** direkt die Einstellung. **F1** öffnet im Hauptmenü die Steuerung. **Esc** schließt die offene Ansicht oder beendet im Hauptmenü den Launcher. **F11** wechselt zwischen maximiertem Fenster und normaler Fenstergröße.
3. Wähle **Abfahrt starten** und drücke **Enter**, um das Spiel zu öffnen.

**Erst zuschauen** · Stelle auf der **Stelvio** das **Wetter** auf **Sonne**. Mit **Testfahrt** siehst du dann den Referenzlauf. Mit **Abfahrt starten** fährst du selbst.

**Auf der Piste** · Drücke am Starttor erneut **Enter**. Lenke mit **A/D**, geh mit **W** in die Hocke und bremse mit **S**. Mit **V** siehst du deinen Lauf noch einmal. Wechsle mit **C** die Kamera und prüfe mit **Y** in Zeitlupe, wo du Tempo verloren hast.

- **Selbst kompilieren** &nbsp; [Anleitung für Windows](#race-from-source). Du brauchst Unreal Engine 5.9 und Visual Studio mit der Workload „Spieleentwicklung mit C++“.
- **Fahrer-Editor** &nbsp; Wenn du das Spiel selbst kompilierst, öffnest du am Start mit **X** den [Editor](#rider-editor). Ändere die Ausrüstung mit den Pfeiltasten, drehe den Fahrer mit **Q/E** und wechsle mit **C** ins Porträt. **Enter** speichert, **X** verwirft die Änderungen.
- **Fahrer wählen** &nbsp; Das Skript entpackt die benötigten Dateien automatisch. Du startest mit Classic (Startnummer 1). Für die anderen Modelle ergänze den Befehl um `-Rider Sport` oder `-Rider Woman`.
- **Rennübertragung** &nbsp; Mit **H** wechselst du zur TV-Ansicht und mit **F8** zwischen klassischer Einblendung und detaillierter Analyse. Beim Zeitvergleich bedeutet Grün Vorsprung und Rot Rückstand.

---

<p align="center">
  <strong>How did your run go?</strong><br>
  <a href="https://github.com/Diamonblack/SkiDownhillLegends/issues/new">Post your time or tell us which gate gave you trouble</a>
  &nbsp; · &nbsp; <a href="#race-from-source">Back to the start</a>
</p>
