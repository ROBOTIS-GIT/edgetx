# ROBOTIS K1 Pocket build: custom branch of EdgeTX v2.12.6

Modified by ROBOTIS for AI Sapiens K1 on 2026-12-21 and 2026-12-22.
Read the [K1 features and safety notes](../README.md) and the
[notices](../NOTICE.md) first.

## Firmware and bootloader

Use Docker Compose v2, Git and the official `ghcr.io/edgetx/edgetx-dev:2.12.0`
toolchain. The image tag describes the builder; the source checkout selects
the firmware version. To reproduce an existing SD package, start a fresh
checkout at the full `firmware.commit` in its `manifest.json`, not the
latest branch tip. For a new candidate, record the clean revision you build.
From the checkout root:

```sh
git submodule update --init --recursive
git rev-parse HEAD
git submodule status --recursive
git status --short
./docker/container.sh build                       # generic SNPR50A0000
./docker/container.sh build SNPR50A1000           # example named build
docker image inspect ghcr.io/edgetx/edgetx-dev:2.12.0 --format '{{json .RepoDigests}}'
```

Each build replaces the outputs under `build-k1-docker/arm-none-eabi/`.
Use `firmware.bin` for the application update. `bootloader.bin` is a
separate build artifact, not an additional installation step. The helper
does not write to the radio, SD, or ELRS module. It reconfigures CMake on
every build, checks the Git and serial stamps, and prints both SHA-256 sums.
Reject dirty builds for packaging. A named build has a different checksum
from the default package: never put one in another unit's package.

```sh
strings -a build-k1-docker/arm-none-eabi/firmware.bin | grep -E 'edgetx-pocket|K1BOOT|EdgeTX \('
git describe --always --abbrev=8 --match= --dirty
```

The `edgetx-pocket-2.12.6 (<git>)` stamp and `K1BOOT: SNPR50Axxxx` identify
code and device separately. The LCD adds the lowercase `k1-` prefix.
The wrapper starts its service if needed. Use `./docker/container.sh enter`
to inspect it and `./docker/container.sh stop` to remove it. Standalone
defaults are `edgetx_k1_builder_212` and `edgetx_k1_firmware_212`;
submodule builds prefix both with `cyclo_` and mount the parent Git directory
read-only. Override `EDGETX_K1_CONTAINER_NAME` and
`EDGETX_K1_COMPOSE_PROJECT_NAME` for simultaneous checkouts.

Equivalent configuration in the container:

```sh
out=/src/build-k1-docker/arm-none-eabi
cmake -S /src -B "$out" \
  -DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain/arm-none-eabi.cmake \
  -DEdgeTX_SUPERBUILD=OFF -DNATIVE_BUILD=OFF \
  -DPCB=X7 -DPCBREV=POCKET -DDEFAULT_MODE=1 -DTRANSLATIONS=EN \
  -DRADIOMASTER_RELEASE=OFF -DK1_BOOT_NAME=SNPR50A0000
cmake --build "$out" --target firmware -j"$(nproc)"
```

## Host regression tests

Mount the paired SD repository's `sdcard/` at `/sdcard` read-only in the
builder or map `K1_TEST_SD` to an equivalent directory in the container.
Use a separate native build tree. For offline builds mount GoogleTest
v1.14.0 and pass `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/gtest`.

```sh
cmake -S /src -B /src/build-k1-native \
  -DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain/native.cmake \
  -DEdgeTX_SUPERBUILD=OFF -DNATIVE_BUILD=ON -DPCB=X7 -DPCBREV=POCKET \
  -DDEFAULT_MODE=1 -DTRANSLATIONS=EN -DDISABLE_COMPANION=ON \
  -DALL_LANGUAGES=OFF -DCMAKE_DISABLE_FIND_PACKAGE_SDL2=ON
cmake --build /src/build-k1-native --target gtests-radio -j8
cd /src/build-k1-native
K1_TEST_SD=/sdcard ./gtests-radio
```

Check that the `PocketK1` tests run rather than skip. They exercise the
native stop state, screen output, cached Lua fallback, the packaged model,
all 200 CH11 slots, CH12, USB reports and CRSF frames. They do not test a
physical radio, RF reception or robot. For radio-style cache precedence,
repeat in a fresh build tree with the additional CMake argument
`'-DCMAKE_CXX_FLAGS:STRING=-DLUA_SCRIPT_LOAD_MODE=\"bt\"'`.

The USB driver has its own host test, which acts as the PC for mass storage,
joystick and serial, in both the firmware and the bootloader variant:

```sh
/src/radio/src/tests/usb/run.sh
```

`./docker/container.sh tag` creates a local `k1-firmware/*` tag for a released
build. It does not push the tag.
