# Notices

## Origin

This is the ROBOTIS K1 custom branch of [EdgeTX v2.12.6](https://github.com/EdgeTX/edgetx/tree/d218bfefc2f8ab84aba8577e58529126fe724fa5).
EdgeTX and its contributors keep their copyrights. ROBOTIS changed the
firmware on 2026-12-21 and 2026-12-22 and licenses its changes under
GPL-2.0-only. Changed source files carry a dated notice.

ROBOTIS maintains and supports this branch, following option 3 of the
[EdgeTX manufacturer guidance](https://edgetx.org/edgetxsupport/). This is
not an endorsement by the EdgeTX project. The Pocket starts with a
[ROBOTIS splash screen](radio/src/bitmaps/128x64/k1_splash.png) instead of
the EdgeTX logo.

## Components in the Pocket firmware and bootloader

| Component | Version | License |
| --- | --- | --- |
| EdgeTX | 2.12.6 | [GPL-2.0](LICENSE) |
| [TinyUSB](https://github.com/hathach/tinyusb/tree/0.21.0) | 0.21.0, submodule | MIT |
| [Arm CMSIS](radio/src/thirdparty/CMSIS_4/Include/core_cm4.h) | 4.30 | BSD-3-Clause |
| [STM32F4 device files](https://github.com/STMicroelectronics/cmsis_device_f4/tree/v2.6.7) | 2.6.7 | BSD-3-Clause |
| [STM32F4 HAL and LL drivers](radio/src/thirdparty/STM32F4xx_HAL_Driver/LICENSE.md) | - | BSD-3-Clause |
| [FreeRTOS kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel/blob/dbf70559b27d39c1fdb68dfb9a32140b6a6777a0/LICENSE.md) | submodule | MIT |
| [FatFs](radio/src/thirdparty/FatFs/LICENSE.txt) | - | FatFs license |
| [Lua](radio/src/thirdparty/Lua/src/lua.h) | - | MIT |

The table lists the main components, not every file. The revisions of all
submodules are pinned in Git; see [.gitmodules](.gitmodules).

## When merging from upstream

- Do not bring back the STM32 USB Device Library or its `usbd_*` files.
  Its SLA0044 license is not compatible with the GPL.
- Do not replace the CMSIS files of the F4 build with the Apache-2.0
  versions. The FSF does not consider Apache-2.0
  [compatible with GPLv2](https://www.apache.org/licenses/GPL-compatibility.html).
  The newer files in `radio/src/thirdparty/CMSIS` are not compiled for the
  Pocket.

## Source code for released firmware

`firmware.commit` in the `manifest.json` of the
[SD card package](https://github.com/ROBOTIS-GIT/radiomaster_sdcard) names
the exact commit of each released binary. Together with its submodules and
the [build guide](docker/README.md), that commit is the complete
corresponding source. Keep the commits of superseded releases available.
