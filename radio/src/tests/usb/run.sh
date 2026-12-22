#!/bin/sh
# Host test of the Pocket USB driver: radio/src/tests/usb/run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
tusb=$src/thirdparty/tinyusb/src
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/hal"
# These radio headers are replaced by stubs.h.
for h in stm32_hal.h stm32_hal_ll.h stm32_gpio.h hal/gpio.h hal/fatfs_diskio.h hal/storage.h \
         hal.h edgetx.h fw_version.h timers_driver.h usb_joystick.h debug.h memory_sections.h; do
  echo '#include "stubs.h"' > "$tmp/$h"
done
# Copied so that its includes find the stubs, not its neighbours.
cp "$src/targets/common/arm/stm32/usb_driver.cpp" "$src/targets/common/arm/stm32/tusb_config.h" "$tmp"
for image in firmware bootloader; do
  flags="-g -fsanitize=address,undefined -Wall -DSTM32F4 -DRADIO_POCKET -DUSBJ_EX -DUSB_SERIAL -DCFG_TUSB_MCU=OPT_MCU_NONE -DTUP_DCD_ENDPOINT_MAX=8
         -I$tmp -I$here -I$src/targets/taranis -I$tusb -I$src"
  [ $image = bootloader ] && flags="$flags -DBOOT"
  mkdir "$tmp/$image"
  (cd "$tmp/$image"
   ${CC:-gcc} $flags -c "$tusb/tusb.c" "$tusb/common/tusb_fifo.c" "$tusb/device/usbd.c" \
     "$tusb"/class/msc/msc_device.c "$tusb"/class/hid/hid_device.c "$tusb"/class/cdc/cdc_device.c
   ${CXX:-g++} -std=gnu++20 -Wno-volatile $flags -Wno-missing-field-initializers "$here/usb_test.cpp" \
     "$tmp/usb_driver.cpp" ./*.o -o usb_test)
  echo "== $image"
  "$tmp/$image/usb_test"
done
