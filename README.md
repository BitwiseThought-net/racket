# Diaphragm Pachinko

A 2D physics sandbox built in Unreal Engine (C++). A ball drops through randomised pachinko pins toward a
**diaphragm at the bottom of the field that flexes with your microphone audio**. Make noise and the diaphragm
bulges and vibrates, throwing the ball back up into the play area. Land balls in the U-shaped cups for points
(narrower cup = more points).

It is a code-only project: no art, maps or Blueprints to import. Everything is drawn with canvas primitives,
so the only platform-specific piece is the microphone backend. Supported: **Windows 10/11 (64-bit)** and
**Ubuntu Linux 22.04 / 24.04 (x86_64)**.

---

## Contents
1. [Requirements](#1-requirements)
2. [Setup](#2-setup)
3. [Building](#3-building)
4. [Running](#4-running)
5. [Controls](#5-controls)
6. [Configuring](#6-configuring)
7. [How it works](#7-how-it-works)
8. [Project layout](#8-project-layout)
9. [Troubleshooting](#9-troubleshooting)

---

## 1. Requirements

| | Windows | Ubuntu |
|---|---|---|
| OS | Windows 10 / 11, 64-bit | Ubuntu 22.04 or 24.04, x86_64 |
| Engine | Unreal Engine **5.4 or newer** (5.5 is preset) | same |
| Compiler | Visual Studio 2022 with the **"Game development with C++"** workload | Bundled clang toolchain that ships with Unreal Engine for Linux (nothing to install separately) |
| Other | A microphone (optional, see below) | A microphone, plus ALSA / PulseAudio / PipeWire (default on Ubuntu) |
| Disk | ~5 GB for the project build output, plus the engine | same |

No microphone? The game still runs: hold **Space** to simulate sound.

Engine access: Windows users install Unreal via the Epic Games Launcher. On Linux, either download the
prebuilt Linux engine from the Epic Games website or build the engine from source (GitHub access required,
see Epic's documentation).

## 2. Setup

### 2.1 Get the project
Unzip `DiaphragmPachinko.zip`. You should have a folder containing `DiaphragmPachinko.uproject`.

### 2.2 Match the engine version
The `.uproject` is set to engine `5.5`. If you have a different 5.x version (5.4 or newer):

* **Windows:** right-click `DiaphragmPachinko.uproject` > *Switch Unreal Engine version…* and pick yours.
* **Ubuntu / any:** open `DiaphragmPachinko.uproject` in a text editor and change `"EngineAssociation": "5.5"`
  to your version (for a source-built engine, use the empty string `""` or the engine's GUID).

### 2.3 Windows only: install Visual Studio
Install Visual Studio 2022 (Community is fine) and tick **Game development with C++**. In the optional components
also tick **.NET desktop development** and **Windows 10/11 SDK** if the installer does not select them.

### 2.4 Ubuntu only: set the engine path
Set `UE_ROOT` to the folder that contains `Engine/`:
```bash
export UE_ROOT=~/UnrealEngine      # adjust to your install
```
Add it to `~/.bashrc` to keep it between sessions.

### 2.5 Microphone permissions
* **Windows:** Settings > Privacy & security > Microphone. Turn on *Microphone access*, *Let apps access your
  microphone* and *Let desktop apps access your microphone*.
* **Ubuntu:** nothing to grant for native apps. Pick the right input in Settings > Sound > Input (or `pavucontrol`).
  The game always uses the system's **default** input device.

## 3. Building

### Option A: Open in the editor (easiest)
1. Double-click `DiaphragmPachinko.uproject` (Windows) or run:
   ```bash
   "$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$PWD/DiaphragmPachinko.uproject"
   ```
2. When asked *"Missing DiaphragmPachinko modules. Would you like to rebuild them now?"* choose **Yes**.
   The first compile takes a few minutes.

### Option B: Build from the command line
**Windows** (Developer PowerShell or cmd; adjust the engine path):
```bat
set UE_ROOT=C:\Program Files\Epic Games\UE_5.5
"%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" DiaphragmPachinkoEditor Win64 Development -Project="%CD%\DiaphragmPachinko.uproject"
```
**Ubuntu:**
```bash
"$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh" DiaphragmPachinkoEditor Linux Development -Project="$PWD/DiaphragmPachinko.uproject"
```

### Option C: IDE project files (for development)
* **Windows:** right-click the `.uproject` > *Generate Visual Studio project files*, open the `.sln`, set the
  configuration to **Development Editor** / **Win64**, and build.
* **Ubuntu:**
  ```bash
  "$UE_ROOT/Engine/Build/BatchFiles/Linux/GenerateProjectFiles.sh" -project="$PWD/DiaphragmPachinko.uproject" -game
  ```
  This produces files for VS Code / CLion / QtCreator.

### Packaging a standalone game (no editor needed to run)
Set `UE_ROOT`, then run the script for your OS from the project folder:

* **Windows:** `Scripts\build_package_windows.bat`  →  `Packaged\Windows\DiaphragmPachinko.exe`
* **Ubuntu:** `./Scripts/build_package_linux.sh`  →  `Packaged/Linux/DiaphragmPachinko.sh`

Packaging requires the engine's **Linux** (or **Windows**) target platform support and its cook content to be
installed. In the Epic Games Launcher, enable them under *Engine Options > Target Platforms*.

## 4. Running

* **In the editor:** after the build, press **Play** with *Selected Viewport* (the dropdown beside Play). The
  game takes over the viewport. Press **Esc** to stop.
* **Standalone:** launch the packaged executable. Windowed/fullscreen follows the usual Unreal switches, e.g.
  `DiaphragmPachinko.exe -windowed -ResX=1280 -ResY=1000`, or press **Alt+Enter** to toggle fullscreen.
* **Quick standalone test without packaging:**
  ```bash
  "$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$PWD/DiaphragmPachinko.uproject" -game -windowed -ResX=1000 -ResY=1000
  ```
  (use `UnrealEditor.exe` on Windows).

When the game starts, the side panel shows **Mic: ON (48000 Hz)** if the microphone was opened, or
**Mic: unavailable** if not. Speak, clap or whistle near the microphone and watch the cyan diaphragm flex.

A ball resting on a silent diaphragm waits for you to make noise. A ball stuck anywhere else (wedged between pins,
or resting in a cup) is popped loose after about 2.5 seconds.

## 5. Controls

| Input | Action |
|---|---|
| Microphone | Drives the diaphragm. Louder = bigger bulge and a harder kick |
| **Space** (hold) | Simulated sound, for testing or if there is no mic |
| **Up / Down** | Microphone sensitivity (a level meter in the side panel shows the input) |
| **N** or **B** | Add a ball at the top (max 10 at once, oldest is removed) |
| **Left click** | Drop a ball at the cursor |
| **R** | Generate a new random layout and reset the score |
| **Esc** | Quit |

## 6. Configuring

### 6.1 Microphone and sensitivity
* The game opens the **system default input device**. To use a different one, change the default in your OS
  sound settings *before* launching the game.
* If the diaphragm barely moves, press **Up** to raise sensitivity; if it is always maxed out, press **Down**.
  Watch the level meter: normal speaking should reach roughly half the bar.
* Default sensitivity and noise gate are in `Source/DiaphragmPachinko/DPGameMode.h` (`Sensitivity = 12.f`) and
  `DPGameMode.cpp` (`NoiseGate = 0.004`). Raise the gate if room noise moves the diaphragm when you are silent.

### 6.2 Physics and feel
All physics constants are in the `PachinkoConfig` namespace at the top of
`Source/DiaphragmPachinko/PachinkoSim.h`. Edit and rebuild:

| Constant | Effect |
|---|---|
| `Gravity` | How fast the ball falls (default 900) |
| `BallRadius`, `PinRadius` | Sizes. Keep `BallRadius` below half the narrowest pin gap |
| `PinRestitution`, `WallRestitution`, `CupRestitution`, `BallRestitution` | Bounciness (0 = dead, 1 = perfectly elastic) |
| `MembraneRestitution` | How bouncy the diaphragm is |
| `MembraneMaxDisp` | Max flex of the diaphragm at full drive |
| `MembraneMaxSpeed` | Max speed of the diaphragm surface. **This is the main "launch power" control** |
| `MembraneOmega`, `MembraneZeta` | Stiffness and damping of the diaphragm (lower omega = softer, laggier) |
| `WaveSpeed` | How fast audio ripples travel outward from the centre |
| `MaxBalls` | Ball cap |

### 6.3 Layout and scoring
In `FPachinkoSim::Generate` (`PachinkoSim.cpp`):
* `Widths[]` and `Scores[]` define the six cups. Narrower cups should carry larger scores.
* Pin count cap (`Pins.Num() < 150`), the spacing range (`Lerp(54, 100, T)`) and the vertical pin range
  (`PinTop` / `PinBottom`) control pin density.
* Cup height and vertical position ranges are the `Rand(...)` calls at the top of the function.

### 6.4 Engine/project settings
Project settings live in `Config/*.ini`. The defaults make the game start on the engine's built-in empty map with
`ADPGameMode` as the game mode (`DefaultEngine.ini`). Nothing needs changing for normal use.

## 7. How it works

* **Audio.** `MicInput` captures the default device through Unreal's `AudioCaptureCore` (RtAudio backend on both
  Windows and Linux). On the audio thread it reduces the stream to 480 "drive samples" per second, one per
  physics step: the signed mean (low-frequency waveform) and the RMS (loudness) of each window.
* **Drive mapping.** `DPGameMode::NextDrive` combines them as
  `tanh(sensitivity * (0.7·waveform + 0.9·loudness))` after the noise gate. The loudness term makes the
  diaphragm bulge upward with any sound; the waveform term adds visible vibration.
* **Diaphragm.** 65 spring-damper nodes chase the drive, with a delay that grows from the centre outwards so ripples
  travel across the surface; both ends are pinned. The ball collides with the moving polyline and inherits the
  surface's velocity, so a faster-moving membrane throws the ball harder.
* **Physics.** A small custom 2D solver runs at a fixed 480 steps per second (pins, cup walls, field walls,
  ball-ball collisions, diaphragm). It has no dependency on Unreal's physics engine, so behaviour is identical
  on Windows and Linux.
* **Rendering.** `ADPHUD` draws everything each frame with canvas lines, polygons, tiles and text.

## 8. Project layout

```
DiaphragmPachinko.uproject
Config/                      Engine/game/input settings
Scripts/                     Packaging scripts (Windows .bat, Ubuntu .sh)
Source/
  DiaphragmPachinko.Target.cs, DiaphragmPachinkoEditor.Target.cs
  DiaphragmPachinko/
    DiaphragmPachinko.Build.cs   Module dependencies
    PachinkoSim.*                Engine-independent 2D physics, layout and scoring
    MicInput.*                   Microphone capture
    DPGameMode.*                 Fixed-step loop, input, audio-to-drive mapping
    DPHUD.*                      All rendering
```

## 9. Troubleshooting

| Symptom | Fix |
|---|---|
| Compile errors in `MicInput.cpp` | The microphone API changed between engine versions. This file targets the UE 5.3+ `AudioCaptureCore` API (`OpenAudioCaptureStream`, `const void*` callback, `PCMAudioEncoding`). Adjust that one file to your engine's `AudioCaptureCore.h`, or use 5.4/5.5 |
| Side panel says **Mic: unavailable** | Check the OS microphone permission (Windows) or default input device (Ubuntu), close apps that hold the mic exclusively, and confirm the **AudioCapture** plugin is enabled (Edit > Plugins). Meanwhile hold **Space** to play |
| Diaphragm moves with no sound | Raise the noise gate in `DPGameMode.cpp`, or lower sensitivity with **Down** |
| Diaphragm barely reacts | Raise sensitivity with **Up**; check the OS input volume and that the right device is the default |
| Ball always hits the ceiling | Lower `MembraneMaxSpeed` in `PachinkoSim.h` |
| Ball rarely leaves the bottom | Raise `MembraneMaxSpeed` or `MembraneMaxDisp`, or lower `Gravity` |
| Editor complains about the startup map | File > New Level > *Empty*, save as `/Game/Maps/Main`, then set it under Project Settings > Maps & Modes > Default Maps (Game Default Map and Editor Startup Map) |
| "Engine modules are out of date" and rebuild fails | Make sure Visual Studio's C++ workload (Windows) is installed, or that `UE_ROOT` points at the right engine (Ubuntu) |
| Ubuntu: no sound input in the editor | Check `pactl info` / Settings > Sound for the default source; restart the editor after changing it |
| Packaged build is missing on Linux | Enable *Linux* under *Target Platforms* for your engine install, then rerun `Scripts/build_package_linux.sh` |

Not verified: this project was written without access to the Unreal toolchain, so it has not been compiled inside
the engine. The physics core was tested separately and is stable; the microphone and rendering code is the part to
watch on first build.
