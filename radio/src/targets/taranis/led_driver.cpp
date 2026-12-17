/*
 * Copyright (C) EdgeTX
 *
 * Modified by ROBOTIS for AI Sapiens K1.
 * Date: 2026-12-17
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

#include "board.h"
#include "timers_driver.h"

static uint8_t statusLedOverrideMask = STATUS_LED_OFF;
static tmr10ms_t statusLedOverrideTime = 0;
static tmr10ms_t statusLedOverrideDuration = 0;
static bool statusLedErrorActive = false;

static uint8_t statusLedReadyMask()
{
#if defined(MANUFACTURER_RADIOMASTER) || defined(MANUFACTURER_JUMPER) || defined(RADIO_COMMANDO8)
  return STATUS_LED_GREEN;
#else
  return STATUS_LED_BLUE;
#endif
}

static bool statusLedOverrideActive()
{
  if (statusLedOverrideDuration == 0) {
    return false;
  }

  if ((tmr10ms_t)(get_tmr10ms() - statusLedOverrideTime) >= statusLedOverrideDuration) {
    statusLedOverrideDuration = 0;
    return false;
  }

  return true;
}

void ledInit()
{
  GPIO_InitTypeDef GPIO_InitStructure;
  GPIO_InitStructure.GPIO_Mode = GPIO_Mode_OUT;
  GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;
  GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_UP;

#if defined(LED_GREEN_GPIO)
  GPIO_InitStructure.GPIO_Pin = LED_GREEN_GPIO_PIN;
  GPIO_Init(LED_GREEN_GPIO, &GPIO_InitStructure);
#endif

#if defined(LED_RED_GPIO)
  GPIO_InitStructure.GPIO_Pin = LED_RED_GPIO_PIN;
  GPIO_Init(LED_RED_GPIO, &GPIO_InitStructure);
#endif

#if defined(LED_BLUE_GPIO)
  GPIO_InitStructure.GPIO_Pin = LED_BLUE_GPIO_PIN;
  GPIO_Init(LED_BLUE_GPIO, &GPIO_InitStructure);
#endif

#if defined(FUNCTION_SWITCHES)
  RCC_AHB1PeriphClockCmd(FS_RCC_AHB1Periph, ENABLE);
  GPIO_InitStructure.GPIO_Mode = GPIO_Mode_OUT;
  GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;
  GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_UP;
  GPIO_InitStructure.GPIO_Pin = FSLED_GPIO_PIN_1 | FSLED_GPIO_PIN_2 | FSLED_GPIO_PIN_3 | FSLED_GPIO_PIN_4 | FSLED_GPIO_PIN_5 | FSLED_GPIO_PIN_6;
  GPIO_Init(FSLED_GPIO, &GPIO_InitStructure);
#endif
}

#if defined(FUNCTION_SWITCHES)
constexpr uint32_t fsLeds[] = {FSLED_GPIO_PIN_1, FSLED_GPIO_PIN_2,
                               FSLED_GPIO_PIN_3, FSLED_GPIO_PIN_4,
                               FSLED_GPIO_PIN_5, FSLED_GPIO_PIN_6};

void fsLedOff(uint8_t index)
{
  GPIO_FSLED_GPIO_OFF(FSLED_GPIO, fsLeds[index]);
}

void fsLedOn(uint8_t index)
{
  GPIO_FSLED_GPIO_ON(FSLED_GPIO, fsLeds[index]);
}

bool getFSLedState(uint8_t index)
{
  return (FSLED_GPIO->ODR & fsLeds[index]);
}
#endif

void ledOff()
{
#if defined(LED_RED_GPIO)
  GPIO_LED_GPIO_OFF(LED_RED_GPIO, LED_RED_GPIO_PIN);
#endif
#if defined(LED_BLUE_GPIO)
  GPIO_LED_GPIO_OFF(LED_BLUE_GPIO, LED_BLUE_GPIO_PIN);
#endif
#if defined(LED_GREEN_GPIO)
  GPIO_LED_GPIO_OFF(LED_GREEN_GPIO, LED_GREEN_GPIO_PIN);
#endif
}

void statusLedSetMask(uint8_t mask)
{
  ledOff();
#if defined(LED_RED_GPIO)
  if (mask & STATUS_LED_RED) {
    GPIO_LED_GPIO_ON(LED_RED_GPIO, LED_RED_GPIO_PIN);
  }
#endif
#if defined(LED_GREEN_GPIO)
  if (mask & STATUS_LED_GREEN) {
    GPIO_LED_GPIO_ON(LED_GREEN_GPIO, LED_GREEN_GPIO_PIN);
  }
#endif
#if defined(LED_BLUE_GPIO)
  if (mask & STATUS_LED_BLUE) {
    GPIO_LED_GPIO_ON(LED_BLUE_GPIO, LED_BLUE_GPIO_PIN);
  }
#endif
}

void ledRed()
{
  statusLedSetMask(STATUS_LED_RED);
}

void ledGreen()
{
  statusLedSetMask(STATUS_LED_GREEN);
}

void ledBlue()
{
  statusLedSetMask(STATUS_LED_BLUE);
}

void statusLedSetOverride(uint8_t mask, uint16_t duration10ms)
{
  statusLedOverrideMask = mask;
  statusLedOverrideTime = get_tmr10ms();
  statusLedOverrideDuration = duration10ms;

  if (!statusLedErrorActive) {
    statusLedSetMask(mask);
  }
}

void statusLedClearOverride()
{
  statusLedOverrideDuration = 0;
  statusLedApplyReady();
}

void statusLedBeginError()
{
  statusLedErrorActive = true;
  ledRed();
}

void statusLedEndError()
{
  statusLedErrorActive = false;
  statusLedApplyReady();
}

void statusLedShowBind()
{
  ledBlue();
}

void statusLedApplyReady()
{
  if (statusLedErrorActive) {
    ledRed();
  }
  else if (statusLedOverrideActive()) {
    statusLedSetMask(statusLedOverrideMask);
  }
  else {
    statusLedSetMask(statusLedReadyMask());
  }
}

void statusLedTick()
{
  static bool wasOverrideActive = false;
  bool isOverrideActive = statusLedOverrideActive();

  if (wasOverrideActive && !isOverrideActive && !statusLedErrorActive) {
    statusLedSetMask(statusLedReadyMask());
  }

  wasOverrideActive = isOverrideActive;
}
