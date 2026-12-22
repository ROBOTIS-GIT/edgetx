/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Arm CMSIS 4.30 (BSD) plus the CMSIS 5 names that EdgeTX and the ST HAL use.
 * CMSIS 5 itself is Apache-2.0, which does not combine with GPLv2.
 */
#pragma once

#include "Include/core_cm4.h"

#include <string.h>

#define NVIC_USER_IRQ_OFFSET 16

#define __WEAK __attribute__((weak))
#define __STATIC_FORCEINLINE __attribute__((always_inline)) static inline

#define __UNALIGNED_UINT32_READ(addr) \
  __extension__({ uint32_t v_; memcpy(&v_, (addr), 4); v_; })
#define __UNALIGNED_UINT32_WRITE(addr, val) \
  do { uint32_t v_ = (val); memcpy((addr), &v_, 4); } while (0)
