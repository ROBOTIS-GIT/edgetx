# ROBOTIS K1 firmware for RadioMaster Pocket

> [!WARNING]
> **For the ROBOTIS AI Sapiens K1 robot only. Do not use this firmware to fly
> drones or any other aircraft.**
>
> This is not stock EdgeTX. It skips the startup throttle warning, disables
> normal trim adjustments, and overrides CH12 after mixing for the K1 E-stop.

This branch adapts [EdgeTX](https://github.com/EdgeTX/edgetx) 2.10.0 for the
RadioMaster Pocket and the ROBOTIS K1. It adds a 128x64 main screen, a CH11
selector for up to 200 modes, and a dedicated CH12 E-stop signal.

The firmware source and the SD card configuration are separate. Use a matching
K1 model, Lua scripts, and mode table. The [k1_sdcard](k1_sdcard/) directory
contains voice prompts, not a complete SD card image.

## Build the Pocket firmware

On Linux with Git, Docker Engine, and Docker Compose v2 installed:

```sh
git clone --branch feature-k1-edgetx --single-branch --recurse-submodules https://github.com/ROBOTIS-GIT/edgetx.git
cd edgetx
./docker/container.sh build SNPR50A0000
```

Replace `SNPR50A0000` with the radio's serial number (`SNPR50A` followed by
four digits). The wrapper defaults to `SNPR50A1000` if no serial is supplied.
The startup screen displays this identifier with a `k1-` prefix. Hold SE on
the main screen to see it again.

The build targets `PCB=X7`, `PCBREV=POCKET` and writes
`build-k1-docker/arm-none-eabi/firmware.bin`. It does not flash the radio.
Check the Pocket target, Git revision, and boot name before installation:

```sh
strings -a build-k1-docker/arm-none-eabi/firmware.bin | grep -E 'edgetx-pocket|RM Factory|K1BOOT'
```

See the [Docker build guide](docker/README.md) for container options.

## Main screen

The line below the selected slot name shows the **request from the switches**,
not a confirmation of the robot's current state.

| SC (CH7) | SB (CH6) | Display |
| --- | --- | --- |
| Up | Any | `Damping` |
| Middle | Any | `ReadyPose` |
| Down | Up | `Locomotion` |
| Down | Middle | `-` |
| Down | Down | `SelectedMode` |

The link indicator shows `NO BATT` when `RQly` is at least 70 but neither
`Bat%` nor `RxBt` is available. The K1 and radio batteries are shown separately.

## CH11 mode table

The [Pocket main screen](radio/src/gui/128x64/view_main.cpp) reads
`/RADIO/k1-modes.txt` from the SD card. A valid table contains **10 to 200**
mode rows. If the file is missing or invalid, the firmware uses **20** built-in
slots. Hold MDL on the main screen to edit the count and names in
`MIMIC SETUP`.

Each row is `name,pwm,pct`. Use names of up to 20 bytes without commas.
Blank lines and lines starting with `#` do not count as slots. For example,
the first three rows of a table could be:

```text
# name,pwm,pct
Mimic_squat,1000,-100
Mimic_dance1,1005,-99
Mimic_dance2,1010,-98
```

Row order determines the zero-based slot `i`. For the K1 model, GV1 in flight
mode 0 is `-100 + i` percent and the nominal CH11 value is `1000 + 5 * i`
microseconds. Each step adds **5 microseconds** to CH11 and one percentage
point to GV1.

| Slot | CH11 (us) | GV1 (%) |
| ---: | ---: | ---: |
| 0 | 1000 | -100 |
| 1 | 1005 | -99 |
| 100 | 1500 | 0 |
| 199 | 1995 | 99 |

The firmware parses the numeric fields but derives the output from the slot
index. Keep both fields consistent with the formula for the Lua scripts and
match the robot's selector table to the same slot order.

## CH12 and trim inputs

[The K1 output handler](radio/src/k1.cpp) overrides CH12 after normal mixing.
It uses 1000 us for inactive and 2000 us for active. The two outward horizontal
trim inputs are reserved for this function; native trim adjustment is disabled.
The hold times are 0.5 seconds to activate and 3 seconds to deactivate.
The corresponding voice prompts are `/SOUNDS/en/k1activ_woman.wav` and
`/SOUNDS/en/k1deact_woman.wav`.

## License and modifications

This firmware is distributed under the [GNU GPL, version 2](LICENSE).
Modified by ROBOTIS for AI Sapiens K1.
Modification date: 2026-12-17.

See the [Pocket splash screen change notice](radio/src/bitmaps/128x64/splash.png.notice).

---

[![GitHub release (latest by date)](https://img.shields.io/github/v/release/Edgetx/edgetx)](https://github.com/EdgeTX/edgetx/releases/latest)
[![GitHub all releases](https://img.shields.io/github/downloads/EdgeTX/edgetx/total)](https://github.com/EdgeTX/edgetx/releases)
[![GitHub license](https://img.shields.io/github/license/Edgetx/edgetx)](https://github.com/EdgeTX/edgetx/blob/main/LICENSE)
[![Commit Tests](https://github.com/EdgeTX/edgetx/actions/workflows/actions.yml/badge.svg)](https://github.com/EdgeTX/edgetx/actions/workflows/actions.yml)
[![Gitpod ready-to-code](https://img.shields.io/badge/Gitpod-ready--to--code-blue?logo=gitpod)](https://gitpod.io/#https://github.com/edgetx/edgetx/tree/main)
[![Conventional Commits](https://img.shields.io/badge/Conventional%20Commits-1.0.0-%23FE5196?logo=conventionalcommits&logoColor=white)](https://conventionalcommits.org)
[![Discord](https://img.shields.io/discord/839849772864503828.svg?label=&logo=discord&logoColor=ffffff&color=7389D8&labelColor=6A7EC2)](https://discord.gg/wF9wUKnZ6H)
[![Support us on OpenCollective](https://img.shields.io/opencollective/all/edgetx)](https://opencollective.com/edgetx)

<p align="center">
<a href="https://raw.githubusercontent.com/EdgeTX/edgetx.github.io/master/docs/assets/logo.png"><img src="https://raw.githubusercontent.com/EdgeTX/edgetx.github.io/master/docs/assets/logo.png" align="center" height="150" width="150" ></a>

# Welcome to EdgeTX!
**The cutting edge open-source firmware for your R/C radio!**


### About EdgeTX
EdgeTX is the cutting edge of OpenTX. It is the place where innovative ideas and cutting-edge features are developed and field-tested by the enthusiasts of our hobby. EdgeTX is a community project – ideas from the community, developed by the community, and enjoyed by the community! The community will always have a say in what EdgeTX is and what EdgeTX will be in the future. Without community feedback and involvement EdgeTX cannot exist.

### Community
[Discord](https://discord.gg/wF9wUKnZ6H)   

[Facebook](https://www.facebook.com/groups/edgetx)

[Github Discussions](https://github.com/EdgeTX/edgetx/discussions)
  
### Navigation Links

> [Community Guidelines](https://github.com/EdgeTX/edgetx.github.io/wiki/Community-Guidlines)

> [Installation Guide](https://edgetx.gitbook.io/edgetx-user-manual/edgetx-how-to/update-from-opentx-to-edgetx)

> [Installation Video](https://www.youtube.com/watch?v=Y9OvW9XCjOs)

> [FAQ](https://github.com/EdgeTX/edgetx.github.io/wiki/Frequently-Asked-Questions)

> [Reporting Issues / Requesting features](https://github.com/EdgeTX/edgetx/issues/new/choose)

> [Development WIKI](https://github.com/EdgeTX/edgetx/wiki)

> [Lua Documentation Site](https://luadoc.edgetx.org/)
  
> [Flasher Info Page](https://github.com/EdgeTX/flasher) 

> [Flasher Downloads](https://github.com/EdgeTX/flasher/releases)

> [SD Card Info Page](https://github.com/EdgeTX/edgetx-sdcard)

> [SD Card Downloads](https://github.com/EdgeTX/edgetx-sdcard/releases)

> [Sound Packs Info Page](https://github.com/EdgeTX/edgetx-sdcard-sounds)

> [Sound Packs Downloads](https://github.com/EdgeTX/edgetx-sdcard-sounds/releases)

> [EdgeTX Build Environment Docker Images](https://github.com/EdgeTX/build-edgetx)


## Acknowledgements
Some icon assets provided by [ICONS8](https://icons8.com).</br>
Lua Documentation site powered with the kind support of [GitBook](https://www.gitbook.com).
