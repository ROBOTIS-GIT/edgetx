/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Author: Eunsung Kim
 */

/*
 * K1 e-stop custom behavior.
 *
 * Uses the two trim hats pushed outward as a global e-stop gesture.
 */

#pragma once

#include <stdint.h>

void k1CheckBatteryAlarm();
void k1Wakeup(bool tick10ms);
bool k1IsActive();
bool k1OverlayVisible();
bool k1DrawOverlay();
int16_t k1ChannelValue();
