# ROBOTIS AI Sapiens K1 RadioMaster Pocket Firmware

This repository contains the RadioMaster Pocket firmware for the ROBOTIS AI Sapiens K1 platform. It is a custom branch of [EdgeTX v2.12.6](https://github.com/EdgeTX/edgetx/releases/tag/v2.12.6) that adds motion selection, an emergency stop request, and robot battery and link status to the transmitter. ROBOTIS maintains this branch. It is not an official EdgeTX release.

> **For the AI Sapiens K1 only. Do not use this firmware for aircraft.**
> Read [Safety](#safety) before you install it.

For product information and documentation, visit:
  - [AI Sapiens](https://www.robotis.com/en/product/ecosystem-aisapiens.php)
  - [Documentation for AI Sapiens](https://docs.robotis.com/docs/systems/aisapiens/introduction)

To install the firmware and the matching SD card files, visit:
  - [AI Sapiens K1 RadioMaster SD Card Package](https://github.com/ROBOTIS-GIT/radiomaster_sdcard)

To explore the ROS 2 packages for the AI Sapiens, visit:
  - [AI Sapiens ROS 2 Packages](https://github.com/ROBOTIS-GIT/ai_sapiens)

For usage instructions and demonstrations, check out:
  - [Tutorial Videos](https://www.youtube.com/@ROBOTISOpenSourceTeam)

To learn more about EdgeTX, visit:
  - [EdgeTX](https://github.com/EdgeTX/edgetx)
  - [EdgeTX User Manual](https://manual.edgetx.org/)

## K1 features

| Feature | Control or display | Output |
| --- | --- | --- |
| Emergency stop request | Push both horizontal trims outward for 0.5 s. Release them, then hold for 3 s to clear. | CH12: 2000 us stop, 1000 us released, 1500 us until the first gesture |
| Motion selection | Press the roller to edit, then turn it. 200 slots, named in `RADIO/k1-modes.txt`. | CH11: `1000 + 5 * slot` us |
| Requested mode | SC and SB. The main screen shows Damping, ReadyPose, Locomotion or the selected motion. | CH6, CH7 |
| Robot status | Battery and link state on the main screen and the TELE pages | - |
| USB | Mass storage, joystick and serial through TinyUSB | - |

The screen shows what the transmitter requests. It does not confirm the state of the robot. Selecting a slot does not add a motion to the robot.

## Build

Docker Compose v2 and Git are required.

```bash
git clone --recursive https://github.com/ROBOTIS-GIT/edgetx.git
cd edgetx
git checkout <firmware.commit from manifest.json in the SD card package>
git submodule update --init --recursive
./docker/container.sh build SNPR50A0000
```

Replace `SNPR50A0000` with the serial number of your transmitter. The output is `build-k1-docker/arm-none-eabi/firmware.bin`, which contains the bootloader and the firmware. This branch supports the RadioMaster Pocket only; other STM32F4 radios stop with a CMake error. See the [build guide](docker/README.md) for the tests and the reproducible build settings.

## Safety

- The stop request is not an independent safety device. Always keep the physical e-stop of the robot within reach.
- Turning on the transmitter releases its own stop request, even if you set it before you turned the transmitter off. The physical e-stop of the robot stays active.
- The transmitter saves the last stop request on the SD card and sends it again after a power cycle. Without a saved stop, CH12 stays at 1500 us, which neither sets nor clears a stop.
- If the robot controller restarts, it forgets the transmitter stop until the link returns.
- Disconnect the drive power of the robot before you update, restart or test the transmitter.

## Support

Report problems with this branch in the [issues of this repository](https://github.com/ROBOTIS-GIT/edgetx/issues), not to the EdgeTX project. Include the version shown in **SYS > VERSION**. Do not post the serial number of your transmitter or a backup of its SD card.

## License

EdgeTX and the ROBOTIS changes to it are licensed under the [GNU General Public License v2.0](LICENSE). Bundled components keep their own licenses. See [NOTICE.md](NOTICE.md).

Some icon assets are provided by [ICONS8](https://icons8.com).
