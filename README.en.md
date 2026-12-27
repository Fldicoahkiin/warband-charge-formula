# Warband charge formula

[中文](README.md) · **English** · [Demo video](https://www.bilibili.com/video/BV1Sk2JzME8a/) · [Formula reference](docs/formula.md) · [Guide for AI agents](AGENTS.md)

In Mount & Blade: Warband a horse loses speed when it knocks someone down. How much is hard-coded in the engine: **only the horse's charge and the rider's riding skill count, speed does not, and at most 70% is kept**. This plugin replaces that rule with a formula you write yourself, using charge, relative speed and riding.

```ini
; charge_formula.ini
[settings]
use = energy

; Knocking a man down costs a fixed amount of energy: a faster, heavier horse loses less,
; a slow one is stopped
[formula energy]
cost   = 500
energy = charge * speed ^ 2
keep   = energy > cost ? sqrt(1 - cost / energy) : 0
```

Save the file and the next hit uses it. No restart.

![The same charger rides through a file of infantry at full speed. Left, the original formula: speed drops with every hit. Right, the formula above: about as many men go down and the speed holds](docs/assets/compare.webp)

This is the opening of the [demo video](https://www.bilibili.com/video/BV1Sk2JzME8a/) (in Chinese). The original file is on the [releases page](https://github.com/Fldicoahkiin/warband-charge-formula/releases).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/keep-en-dark.svg">
  <img alt="Speed kept against relative speed under both formulas. The original is flat, energy rises with speed" src="docs/assets/keep-en-light.svg" width="100%">
</picture>

- Works with the **original game 1.174** and with **WSE2** (32-bit and 64-bit), in every module, without touching module files.
- Single-player only. In multiplayer it stays out of the way.
- Does not modify the game's programs. After uninstalling, the folder is exactly as before.

<a id="install"></a>
## Install

1. Download the archive from the [release page](https://github.com/Fldicoahkiin/warband-charge-formula/releases) and unpack it.
2. Drag the Warband folder (the one with `mb_warband.exe`) onto `install.cmd`.
3. Open `charge_formula.ini` in the game folder, change `use = vanilla` to `use = energy` and save.
4. Start the game and ride someone down.

The default, `vanilla`, is identical to the original game, so nothing changes before step 3. Four formulas are included:

| Name | Effect |
|---|---|
| `vanilla` | The original rule |
| `linear` | 1% more per point of charge, 4% more per m/s. The easiest to edit |
| `energy` | Too slow and you are stopped, fast enough and you ride through |
| `heavy_cavalry` | Like `energy`, and horses with 20 or more charge never rear to a halt |

If nothing happens, read `charge_formula.log` in the game folder and see [Troubleshooting](#troubleshooting).

<a id="write-a-formula"></a>
## Write your own formula

A formula computes `keep`: the share of its speed the horse keeps after knocking one man down. 0 is a dead stop, 1 is no loss.

| Variable | Meaning | Typical |
|---|---|---|
| `charge` | Charge shown on the horse, including modifiers such as Heavy | 8–36 in Native |
| `speed` | Relative speed of horse and victim in m/s. Higher when he runs towards you, lower when he flees | 2–13 |
| `riding` | Riding skill of the rider | 0–10 |
| `horse_speed` `victim_speed` | Speed of each on its own, m/s | |
| `vanilla` | Result of the original rule | 0–0.7 |

Arithmetic, powers, comparisons, `condition ? a : b` and functions such as `min` `max` `clamp` `lerp` `sqrt` are available, and a formula can span several lines. Some examples:

```ini
keep = clamp(0.25 + 0.014 * charge + 0.014 * riding, 0, 0.9)   ; the original with the cap raised to 90%
keep = charge / (charge + 12)                                  ; share momentum by weight
keep = speed < 5 ? 0.2 : vanilla                               ; hard to push through a crowd at a trot
```

A second output, `rear`, controls another engine rule: a hit that costs more than 5.2 m/s and leaves less than 4.1 m/s makes the horse rear and stop. Set `rear = 0` to switch that off and let the formula alone decide the speed.

While tuning, set `log_hits = 1` and every hit is written to the log with all its numbers:

```text
hit horse=58290108 charge=32 speed=7.04503 horse_speed=7.04503 victim_speed=0 riding=5 has_rider=1 vanilla=0.7 -> keep=0.7 rear=1
```

The full syntax and more recipes are in the [formula reference](docs/formula.md) (Chinese; the code samples read the same).

<a id="supported-versions"></a>
## Supported versions

| Program | Tested |
|---|---|
| Original game `mb_warband.exe` | 1.174 |
| WSE2 64-bit `mb_warband_wse2_x64.exe` | 1.1.4.6, 1.1.5.0, 1.1.5.7, 1.1.5.8, 1.1.5.9 |
| WSE2 32-bit `mb_warband_wse2.exe` | 1.1.1.8, 1.1.4.6, 1.1.5.0, 1.1.5.7, 1.1.5.8, 1.1.5.9 |

The plugin searches the program for the formula at startup and does not depend on version numbers, so new WSE2 releases usually work as they are. When it cannot find the formula it changes nothing and says so in the log.

<a id="how-it-works"></a>
## How it works

When a horse runs into an enemy, the engine works out the speed it would have if it were fully blocked, then picks a value between that and the original speed using one coefficient. At startup the plugin finds, in memory, the spot where that coefficient is computed and inserts a callback there, which replaces it with the result of your formula. A man who has been knocked down no longer collides, so each man counts once and the result does not depend on the frame rate.

It is loaded through a proxy DLL. Warband loads the fmod sound library anyway; the installer puts a proxy in its place that passes every sound call on to the renamed original and brings the plugin along.

The engine's behaviour in full, how the search works, the alternatives considered and how to extend the plugin are in the [design notes](docs/design.md) (Chinese).

<a id="troubleshooting"></a>
## Troubleshooting

| What you see | What to do |
|---|---|
| No `charge_formula.log` | The plugin was not loaded, or the game folder is not writable. Run `install.cmd` again. A WSE2 update puts its own fmod back, so reinstall after updating |
| `this program is not supported` | The formula was not found in this version; the game runs unchanged. Please open an issue with the log and the version |
| `charge_formula.ini: line …` | A mistake in the formula, at that line and column. The last correct formula stays in use until it is fixed |
| `charge_formula.ini was not found` | Copy it from the `config` folder of the archive into the game folder |
| The horse stops dead before touching anyone | It was hit by a spear or another polearm. That is a separate engine rule which the formula does not affect |
| A missing `charge_formula_x64.dll` or `fmodex.dll` is reported at startup | Files were deleted by hand without putting fmod back. Install again, or uninstall |

**Uninstall**: open a terminal in the unpacked folder and run

```bat
.\install.cmd "D:\Games\MountBlade Warband" -Uninstall
```

A `charge_formula.ini` you have edited is left in place; delete it yourself if you do not need it. By hand: delete `fmodex.dll`, `fmodex_wse2.dll` and `fmodex64.dll`, rename each `*_original.dll` back, then delete the files starting with `charge_formula`.

<a id="with-other-mods"></a>
## With other mods

- Charge values changed by a module are read as they are.
- It can be installed together with [vehicle physics](https://github.com/Fldicoahkiin/warband-vehicle-physics); the two use different DLLs.
- To ship it with a module, include the whole archive and replace `config\charge_formula.ini` in it with your own. The installer never overwrites a `charge_formula.ini` that is already in the game folder, so ask players to delete an old one first.

<a id="build"></a>
## Build from source

Visual Studio 2022 and CMake 3.24 or later, no other dependencies:

```bash
cmake --preset win-x64
cmake --build --preset win-x64
ctest --preset win-x64
```

Use `win-x86` for 32-bit. The formula, configuration and search code also builds and tests on macOS and Linux; see [AGENTS.md](AGENTS.md#commands).

<a id="documentation"></a>
## Documentation

The detailed documents are in Chinese.

| Document | Contents |
|---|---|
| [Formula reference](docs/formula.md) | Syntax, variables, functions, recipes, errors |
| [Design notes](docs/design.md) | What the engine does, search and hook, alternatives, extending |
| [Development](docs/development.md) | Building, testing, layout, releasing |
| [References](docs/references.md) | External sources and what each supports |

<a id="license"></a>
## License

[MIT](LICENSE). This repository contains no files of the game, WSE2 or fmod and is not affiliated with TaleWorlds or the author of WSE2.
