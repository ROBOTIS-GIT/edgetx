/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * TinyUSB configuration for the RadioMaster Pocket (STM32F407, USB FS).
 */
#pragma once

#if !defined(CFG_TUSB_MCU)
  #define CFG_TUSB_MCU          OPT_MCU_STM32F4
#endif
#define CFG_TUSB_OS             OPT_OS_NONE
#define CFG_TUSB_RHPORT0_MODE   (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUD_VBUS_DETECT_HW  1
#define CFG_TUD_ENDPOINT0_SIZE  64
#define CFG_TUD_INTERFACE_MAX   2

#define CFG_TUD_MSC             1
#if defined(BOOT)
  #define CFG_TUD_MSC_EP_BUFSIZE  4096
#else
  #define CFG_TUD_MSC_EP_BUFSIZE  512

  #define CFG_TUD_HID             1
  #define CFG_TUD_HID_EP_BUFSIZE  64

  #define CFG_TUD_CDC             1
  #define CFG_TUD_CDC_RX_BUFSIZE  64
  #define CFG_TUD_CDC_TX_BUFSIZE  2048
#endif
