/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * Modified by ROBOTIS for AI Sapiens K1 on 2026-12-21 and 2026-12-22.
 * SPDX-License-Identifier: GPL-2.0-only
 * Author: Eunsung Kim
 *
 * K1 e-stop custom behavior.
 *
 * Uses the two trim hats pushed outward as a global e-stop gesture.
 */

#pragma once

#include <stdint.h>

#if defined(K1_POCKET)
constexpr uint8_t K1_CHANNEL = 11;  // CH12, zero based
void k1CheckBatteryAlarm();
void k1Init();
void k1SaveStop();
void k1Wakeup(bool tick10ms);
bool k1IsActive();
bool k1OverlayVisible();
bool k1DrawOverlay();
int16_t k1ChannelValue();
#else
inline void k1CheckBatteryAlarm() {}
inline void k1Init() {}
inline void k1SaveStop() {}
inline void k1Wakeup(bool) {}
inline bool k1DrawOverlay() { return false; }
#endif
