# Contribute to Ski Downhill Legends

English and German are welcome. Du kannst Fehler, Ideen und Testläufe auch auf Deutsch melden.

## Playtest

[Report a bug or suggest a change](https://github.com/Diamonblack/SkiDownhillLegends/issues/new/choose). For a race report, include the course, weather, ski setup, time, missed gates and the build version. A replay or a short clip of the relevant turn helps. Remove private information from logs and screenshots.

## Make a small change

1. Pick a [starter issue](https://github.com/Diamonblack/SkiDownhillLegends/labels/good%20first%20issue) and comment with your approach. Discuss physics and data format changes before implementing them.
2. Fork the repository, clone your fork and create a branch, e.g. `git switch -c fix/course-picker`. Use the [Windows setup](README.md#race-from-source).
3. For the launcher run `.\Launcher\Build.ps1 -Check`. Inspect the PNG previews under `Saved\Menu`. For game changes run the following in PowerShell, adjusting the engine path.

```powershell
.\Build-Unreal.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.9' -RacingMode Modern -Piste Saslong -Smoke
```

Look for `ALPIN_SMOKE_OK`. For physics changes compare the same recorded inputs before and after. Report time, gate misses and replay differences. Keep the 100 Hz simulation independent of rendering.

4. Commit just the intended files and open a pull request against `main`. Include the command and observed result, or explain what you could not test. For a menu change attach a screenshot.

## Where to look

- `Launcher/` contains the Windows menu and its preview checks.
- `Source/AlpinRacing/Core/` contains the simulation and input recording.
- `Source/AlpinRacing/RaceTV.cpp` draws the broadcast graphics.

Read the [terms](../LICENSE.md) before contributing. Only submit material you have the right to contribute. Leave game exports, proprietary engine files, credentials, generated builds and local saves out of pull requests. Report security issues privately through GitHub if available. Never post credentials in an issue.
