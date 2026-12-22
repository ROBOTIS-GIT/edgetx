/*
 * Copyright (C) EdgeTX
 * Modified by ROBOTIS for AI Sapiens K1 on 2026-12-22.
 *
 * Based on code named
 *   opentx - https://github.com/opentx/opentx
 *   th9x - http://code.google.com/p/th9x
 *   er9x - http://code.google.com/p/er9x
 *   gruvin9x - http://code.google.com/p/gruvin9x
 *
 * License GPLv2: http://www.gnu.org/licenses/gpl-2.0.html
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

// hal/usb_driver.h on TinyUSB, for the RadioMaster Pocket (STM32F407, USB FS).
// The whole stack, including the SD card access, runs in the USB interrupt.

#include "stm32_hal.h"
#include "stm32_hal_ll.h"
#include "stm32_gpio.h"
#include "hal/gpio.h"
#include "hal/usb_driver.h"
#include "hal/fatfs_diskio.h"
#include "hal/storage.h"
#include "hal.h"
#include "fw_version.h"
#include "debug.h"
#include "usb_descriptor.h"
#include "tusb.h"

#include <string.h>

#if !defined(BOOT)
#include "edgetx.h"
#include "timers_driver.h"
#include "usb_joystick.h"
#define WATCHDOG_SUSPEND(x) watchdogSuspend(x)
#else
#define WATCHDOG_SUSPEND(...)
#endif

#define BLOCK_SIZE FF_MAX_SS

static bool usbDriverStarted = false;
#if defined(BOOT)
static usbMode selectedUsbMode = USB_MASS_STORAGE_MODE;
#else
static usbMode selectedUsbMode = USB_UNSELECTED_MODE;
#endif

int getSelectedUsbMode() { return selectedUsbMode; }
void setSelectedUsbMode(int mode) { selectedUsbMode = usbMode(mode); }

int usbPlugged()
{
#if defined(DEBUG_DISABLE_USB) && !defined(BOOT)
  return false;
#endif

  static uint8_t debouncedState = 0;
  static uint8_t lastState = 0;
  uint8_t state = gpio_read(USB_GPIO_VBUS) ? 1 : 0;
  if (state == lastState)
    debouncedState = state;
  else
    lastState = state;
  return debouncedState;
}

extern "C" void OTG_FS_IRQHandler()
{
  DEBUG_INTERRUPT(INT_OTG_FS);
  tusb_int_handler(0, true);
  tud_task();
  if (tud_task_event_ready()) NVIC_SetPendingIRQ(OTG_FS_IRQn);
}

void usbInit()
{
  gpio_init_af(USB_GPIO_DM, USB_GPIO_AF, GPIO_PIN_SPEED_VERY_HIGH);
  gpio_init_af(USB_GPIO_DP, USB_GPIO_AF, GPIO_PIN_SPEED_VERY_HIGH);
  gpio_init(USB_GPIO_VBUS, GPIO_IN, GPIO_PIN_SPEED_LOW);
  usbPlugged();
  LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
  usbDriverStarted = false;
}

// Set by the host's "eject", until it loads the medium again or USB restarts
static bool ejected = false;

static void usbConnect()
{
  ejected = false;
  __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
  // tusb_deinit() leaves the peripheral's clocks gated
  __HAL_RCC_USB_OTG_FS_FORCE_RESET();
  __HAL_RCC_USB_OTG_FS_RELEASE_RESET();
  NVIC_SetPriority(OTG_FS_IRQn, 11);
  const tusb_rhport_init_t init = {.role = TUSB_ROLE_DEVICE,
                                   .speed = TUSB_SPEED_FULL};
  usbDriverStarted = tusb_init(0, &init);
}

void usbStart()
{
  if (selectedUsbMode == USB_UNSELECTED_MODE) return;
#if !defined(BOOT)
  if (selectedUsbMode == USB_JOYSTICK_MODE) setupUSBJoystick();
#endif
  usbConnect();
}

void usbStop()
{
  usbDriverStarted = false;
  tusb_deinit(0);
  NVIC_DisableIRQ(OTG_FS_IRQn);
  __HAL_RCC_USB_OTG_FS_CLK_DISABLE();
}

void tud_mount_cb()
{
  if (selectedUsbMode == USB_MASS_STORAGE_MODE) {
    // The radio released the card before it started USB
    disk_initialize(0);
  }
#if !defined(BOOT) && defined(USB_SERIAL)
  else if (selectedUsbMode == USB_SERIAL_MODE) {
    tud_sof_cb_enable(true);
  }
#endif
}

bool usbStarted() { return usbDriverStarted; }

// ---- descriptors ----

enum { STR_LANG, STR_MANUFACTURER, STR_PRODUCT, STR_SERIAL, STR_CONFIG, STR_ITF };

uint8_t const* tud_descriptor_device_cb()
{
  static tusb_desc_device_t desc;
  desc = {};
  uint16_t vid = 0x0483, pid = 0x5720;
  if (selectedUsbMode == USB_JOYSTICK_MODE) {
    vid = 0x1209;
    pid = 0x4F54;  // OpenTX, https://pid.codes
  } else if (selectedUsbMode == USB_SERIAL_MODE) {
    pid = 0x5740;
    // Required with the interface association in TUD_CDC_DESCRIPTOR
    desc.bDeviceClass = TUSB_CLASS_MISC;
    desc.bDeviceSubClass = MISC_SUBCLASS_COMMON;
    desc.bDeviceProtocol = MISC_PROTOCOL_IAD;
  }
  desc.bLength = sizeof(desc);
  desc.bDescriptorType = TUSB_DESC_DEVICE;
  desc.bcdUSB = 0x0200;
  desc.bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE;
  desc.idVendor = vid;
  desc.idProduct = pid;
  desc.bcdDevice = ((VERSION_MAJOR / 10) << 12) | ((VERSION_MAJOR % 10) << 8) |
                   ((VERSION_MINOR / 10) << 4) | (VERSION_MINOR % 10);
  desc.iManufacturer = STR_MANUFACTURER;
  desc.iProduct = STR_PRODUCT;
  desc.iSerialNumber = STR_SERIAL;
  desc.bNumConfigurations = 1;
  return (uint8_t const*)&desc;
}

#define CONFIG(itfs, len) \
  TUD_CONFIG_DESCRIPTOR(1, itfs, STR_CONFIG, TUD_CONFIG_DESC_LEN + (len), \
                        TUSB_DESC_CONFIG_ATT_SELF_POWERED, 100)

uint8_t const* tud_descriptor_configuration_cb(uint8_t)
{
  static const uint8_t msc[] = {CONFIG(1, TUD_MSC_DESC_LEN),
                                TUD_MSC_DESCRIPTOR(0, STR_ITF, 0x01, 0x81, 64)};
#if !defined(BOOT)
  if (selectedUsbMode == USB_JOYSTICK_MODE) {
    static uint8_t hid[TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN];
    const uint16_t len = usbReportDesc().size;
    const uint8_t size = usbReportSize();
    const uint8_t desc[] = {CONFIG(1, TUD_HID_DESC_LEN),
                            TUD_HID_DESCRIPTOR(0, STR_ITF, HID_ITF_PROTOCOL_NONE,
                                               len, 0x81, size, 1)};
    memcpy(hid, desc, sizeof(hid));
    return hid;
  }
  if (selectedUsbMode == USB_SERIAL_MODE) {
    static const uint8_t cdc[] = {
        CONFIG(2, TUD_CDC_DESC_LEN),
        TUD_CDC_DESCRIPTOR(0, STR_ITF, 0x82, 8, 0x01, 0x81, 64)};
    return cdc;
  }
#endif
  return msc;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t)
{
  static uint16_t buf[49];
  const char* str = nullptr;
  switch (index) {
    case STR_LANG:
      buf[0] = (TUSB_DESC_STRING << 8) | 4;
      buf[1] = 0x0409;
      return buf;
    case STR_MANUFACTURER: str = "OpenTX"; break;
    case STR_SERIAL: str = "00000000001B"; break;
    case STR_PRODUCT:
#if defined(BOOT)
      str = USB_NAME " Bootloader";
#else
      str = selectedUsbMode == USB_JOYSTICK_MODE ? USB_NAME " Joystick"
            : selectedUsbMode == USB_SERIAL_MODE ? USB_NAME " Serial Port"
                                                 : USB_NAME " Mass Storage";
#endif
      break;
#if defined(BOOT)
    case STR_CONFIG: str = "MSC Config"; break;
    case STR_ITF: str = "MSC Interface"; break;
#else
    case STR_CONFIG:
      str = selectedUsbMode == USB_JOYSTICK_MODE ? "HID Config"
            : selectedUsbMode == USB_SERIAL_MODE ? "VSP Config" : "MSC Config";
      break;
    case STR_ITF:
      str = selectedUsbMode == USB_JOYSTICK_MODE ? "HID Interface"
            : selectedUsbMode == USB_SERIAL_MODE ? "VSP Interface"
                                                 : "MSC Interface";
      break;
#endif
    default: return nullptr;
  }
  uint8_t n = 0;
  while (str[n] && n < DIM(buf) - 1) {
    buf[n + 1] = str[n];
    n++;
  }
  buf[0] = (TUSB_DESC_STRING << 8) | (2 * n + 2);
  return buf;
}

// ---- mass storage ----

void tud_msc_inquiry_cb(uint8_t, uint8_t vendor[8], uint8_t product[16],
                        uint8_t rev[4])
{
  static const char v[] = {USB_MANUFACTURER};
  static const char p[] = {USB_PRODUCT, 'R', 'a', 'd', 'i', 'o', ' ', ' ', ' '};
  memcpy(vendor, v, 8);
  memcpy(product, p, 16);
  memcpy(rev, "1.00", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t)
{
  return !ejected && storageIsPresent();
}

bool tud_msc_start_stop_cb(uint8_t, uint8_t, bool start, bool load_eject)
{
  if (start)
    ejected = false;
  else if (load_eject)
    ejected = true;
  return true;
}

void tud_msc_capacity_cb(uint8_t, uint32_t* count, uint16_t* size)
{
  static DWORD sectors = 0;
  if (sectors == 0 && storageGetDefaultDriver()->ioctl(0, GET_SECTOR_COUNT,
                                                       &sectors) != RES_OK) {
    sectors = 0;
  }
  *size = BLOCK_SIZE;
  *count = tud_msc_test_unit_ready_cb(0) ? sectors : 0;
}

// The endpoint buffers hold whole sectors, so the byte offset is always 0
int32_t tud_msc_read10_cb(uint8_t, uint32_t lba, uint32_t, void* buf, uint32_t len)
{
  WATCHDOG_SUSPEND(100 /*1s*/);
  auto drv = storageGetDefaultDriver();
  return drv->read(0, (uint8_t*)buf, lba, len / BLOCK_SIZE) == RES_OK ? (int32_t)len : -1;
}

int32_t tud_msc_write10_cb(uint8_t, uint32_t lba, uint32_t, uint8_t* buf, uint32_t len)
{
  WATCHDOG_SUSPEND(500 /*5s*/);
  auto drv = storageGetDefaultDriver();
  return drv->write(0, buf, lba, len / BLOCK_SIZE) == RES_OK ? (int32_t)len : -1;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const*, void*, uint16_t)
{
  tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
  return -1;
}

#if !defined(BOOT)
// ---- joystick ----

uint8_t const* tud_hid_descriptor_report_cb(uint8_t) { return usbReportDesc().ptr; }
uint16_t tud_hid_get_report_cb(uint8_t, uint8_t, hid_report_type_t, uint8_t*, uint16_t) { return 0; }
void tud_hid_set_report_cb(uint8_t, uint8_t, hid_report_type_t, uint8_t const*, uint16_t) {}

void usbJoystickRestart()
{
  if (!usbDriverStarted || selectedUsbMode != USB_JOYSTICK_MODE) return;
  usbStop();
  delay_ms(100);
  usbConnect();
}

void usbJoystickUpdate()
{
  usbReport_t ret = usbReport();
  uint32_t prim = __get_PRIMASK();
  __disable_irq();
  if (tud_hid_ready()) tud_hid_report(0, ret.ptr, ret.size);
  if (!prim) __enable_irq();
}

#if defined(USB_SERIAL)
// ---- serial ----

static void (*receiveDataCb)(uint8_t*, uint32_t) = nullptr;
static void (*baudRateCb)(uint32_t) = nullptr;
static bool cdcDtr = false;
static volatile uint32_t cdcHangups = 0;
static volatile uint32_t cdcBreaks = 0;

void tud_cdc_rx_cb(uint8_t)
{
  uint8_t buf[64];
  while (uint32_t len = tud_cdc_read(buf, sizeof(buf)))
    if (receiveDataCb) receiveDataCb(buf, len);
}
void tud_cdc_line_state_cb(uint8_t, bool dtr, bool)
{
  if (cdcDtr && !dtr) cdcHangups = cdcHangups + 1;
  cdcDtr = dtr;
}
void tud_cdc_line_coding_cb(uint8_t, cdc_line_coding_t const* c)
{
  if (baudRateCb) baudRateCb(c->bit_rate);
}
void tud_cdc_send_break_cb(uint8_t, uint16_t ms) { if (ms) cdcBreaks = cdcBreaks + 1; }

// Collect bytes for 15 frames (ms) instead of sending single byte packets.
// Low latency sends them on every frame, e.g. for serial passthrough.
static volatile bool cdcLowLatency = false;
void usbSerialSetLowLatency(bool enable) { cdcLowLatency = enable; }

void tud_sof_cb(uint32_t)
{
  static uint8_t frames = 0;
  if (++frames > 15 || cdcLowLatency) {
    frames = 0;
    tud_cdc_write_flush();
  }
}

uint32_t usbSerialHangupCount() { return cdcHangups; }
uint32_t usbSerialBreakCount() { return cdcBreaks; }
uint32_t usbSerialFreeSpace() { return tud_cdc_write_available(); }

static void usbSerialPutc(void*, uint8_t c)
{
  if (!tud_mounted()) return;
  // Called from several tasks, while the USB interrupt empties the buffer
  uint32_t prim = __get_PRIMASK();
  __disable_irq();
  tud_cdc_write_char(c);
  if (!prim) __enable_irq();
}
static uint32_t usbSerialBaudRate(void*)
{
  cdc_line_coding_t c;
  tud_cdc_get_line_coding(&c);
  return c.bit_rate;
}
static void usbSerialSetReceiveDataCb(void*, void (*cb)(uint8_t*, uint32_t)) { receiveDataCb = cb; }
static void usbSerialSetBaudRateCb(void*, void (*cb)(uint32_t)) { baudRateCb = cb; }
static void* usbSerialInit(void*, const etx_serial_init*) { return (void*)1; }

static const etx_serial_driver_t usbSerialDriver = {
  .init = usbSerialInit,
  .deinit = nullptr,
  .sendByte = usbSerialPutc,
  .sendBuffer = nullptr,
  .waitForTxCompleted = nullptr,
  .getByte = nullptr,
  .clearRxBuffer = nullptr,
  .getBaudrate = usbSerialBaudRate,
  .setReceiveCb = usbSerialSetReceiveDataCb,
  .setBaudrateCb = usbSerialSetBaudRateCb,
};
const etx_serial_port_t UsbSerialPort = {"USB-VCP", &usbSerialDriver, nullptr, nullptr};
#endif  // USB_SERIAL
#endif  // !BOOT
