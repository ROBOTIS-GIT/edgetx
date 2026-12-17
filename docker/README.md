<!--
Copyright (C) 2026 ROBOTIS CO., LTD.

SPDX-License-Identifier: GPL-2.0-only

Author: Eunsung Kim
-->

# K1 Docker Firmware Build

This wrapper uses the official EdgeTX development image and mounts this checkout
at `/src` inside the container.

Use this build path for K1 firmware bins so the generated firmware metadata
contains the current git commit. The `build` command always runs CMake configure
before compiling, which refreshes `radio/src/stamp.h`.

## Commands

```sh
./docker/container.sh start
./docker/container.sh enter
./docker/container.sh build SNPR50A1000
./docker/container.sh tag
./docker/container.sh stop
```

The optional build argument is the 11-character radio serial. It must use the
fixed `SNPR50A` prefix followed by exactly four digits. If omitted, the default
is `SNPR50A1000`. The Pocket LCD adds the `k1-` prefix and shows
`k1-SNPR50A1000` while the power button is held or while SE is held on the main
screen.

Set `EDGETX_K1_CONTAINER_NAME` and `EDGETX_K1_COMPOSE_PROJECT_NAME` when a
separate checkout needs an isolated builder. The defaults remain
`edgetx_k1_builder` and `edgetx_k1_firmware`.

When this checkout is a Git submodule, the wrapper detects the parent
repository's `.git` directory and adds a read-only mount so CMake can stamp the
real commit. Set `EDGETX_K1_PARENT_GIT_DIR` only for an unusual layout.
Submodule builds default to the isolated `cyclo_edgetx_k1_builder` container and
`cyclo_edgetx_k1_firmware` project.

`build` runs these commands inside the container:

```sh
cmake -S /src -B /src/build-k1-docker \
  -DPCB=X7 \
  -DPCBREV=POCKET \
  -DDEFAULT_MODE=1 \
  -DTRANSLATIONS=EN \
  -DRADIOMASTER_RELEASE=YES \
  -DK1_BOOT_NAME=SNPR50A1000

cmake --build /src/build-k1-docker --target firmware -j"$(nproc)"
```

The output firmware is written on the host at:

```sh
build-k1-docker/arm-none-eabi/firmware.bin
```

After building, verify the firmware string includes the current commit:

```sh
strings -a build-k1-docker/arm-none-eabi/firmware.bin | grep -E 'edgetx-pocket|RM Factory|GIT#|K1BOOT'
```

The binary contains both `GIT#` and `K1BOOT` metadata. Dashboard release
checks compare `GIT#` with the latest `k1-firmware/*` tag. Multiple
radio-specific binaries built from the same release commit therefore remain
the same firmware version, while `K1BOOT` identifies the intended radio.

## Firmware Release Tags

The Cyclo firmware dashboard checks the newest `k1-firmware/*` tag, not the
branch HEAD. After creating a firmware bin that should be offered as latest,
tag the commit embedded inside the bin:

```sh
./docker/container.sh build
./docker/container.sh tag
git push origin k1-firmware/YYYY-MM-DD-<commit>
```

`tag` reads `build-k1-docker/arm-none-eabi/firmware.bin`, extracts the embedded
git stamp, and creates an annotated tag pointing at that exact commit. You can
also build and tag in one step:

```sh
./docker/container.sh release
```
