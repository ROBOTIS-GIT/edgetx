/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * Modified by ROBOTIS for AI Sapiens K1 on 2026-12-21 and 2026-12-22.
 * SPDX-License-Identifier: GPL-2.0-only
 * Author: Eunsung Kim
 *
 * K1 e-stop custom behavior.
 *
 * This intentionally bypasses Lua/model setup for the safety path:
 * - outward trim gesture is read from raw trim buttons
 * - CH12 is forced directly at the final channel output
 * - the B/W UI overlay is drawn above every normal screen
 */

#include "k1.h"

#include "audio.h"
#include "edgetx.h"
#include "globals.h"
#include "hal/abnormal_reboot.h"
#include "sdcard.h"
#include "telemetry/crossfire.h"

#if defined(GUI) && !defined(COLORLCD)
#include "gui/gui_common.h"
#endif

namespace {

constexpr uint8_t K1_TRIM_LEFT_OUT = 0;   // left trim hat pushed left
constexpr uint8_t K1_TRIM_RIGHT_OUT = 7;  // right trim hat pushed right
constexpr uint8_t K1_TRIM_HINT_INPUTS = 8;

constexpr int16_t K1_ACTIVE_US = 2000;
constexpr int16_t K1_INACTIVE_US = 1000;
// Between the HAT's 1200/1800 us thresholds: neither sets nor releases a stop.
constexpr int16_t K1_NEUTRAL_US = 1500;
constexpr char K1_STOP_PATH[] = RADIO_PATH "/k1-estop.txt";
constexpr tmr10ms_t K1_SAVE_RETRY_TICKS = 100;  // 1s
constexpr char K1_ACTIVATE_SOUND[] = "/SOUNDS/en/k1activ_woman.wav";
constexpr char K1_DEACTIVATE_SOUND[] = "/SOUNDS/en/k1deact_woman.wav";

constexpr uint16_t K1_ACTIVATE_TICKS = 50;     // 0.5s at 10ms/tick
constexpr uint16_t K1_DEACTIVATE_TICKS = 300;  // 3.0s at 10ms/tick
constexpr uint16_t K1_HINT_TICKS = 50;         // 0.5s at 10ms/tick
constexpr uint16_t K1_RESULT_TICKS = 50;       // 0.5s at 10ms/tick
constexpr uint16_t K1_ACTIVATE_BEEP_TICKS = K1_ACTIVATE_TICKS / 4;
constexpr uint8_t K1_ACTIVATE_BEEP_COUNT = 4;

enum class K1Overlay : uint8_t {
  None,
  Hint,
  Arming,
  Activated,
  Disarming,
  Deactivated,
};

struct K1State {
  bool active = false;
  bool neutral = true;  // until the first gesture after boot
  bool comboWasDown = false;
  bool holdLatched = false;
  bool holdDeactivating = false;
  uint16_t holdTicks = 0;
  uint16_t overlayTicks = 0;
  uint8_t activateBeepStep = 0;
  K1Overlay overlay = K1Overlay::None;
};

K1State state;
bool savedStop = false;

constexpr struct {
  uint8_t percent;
  AUDIO_SOUNDS event;
} batteryAnnouncements[] = {
  {50, AU_ROBOT_BATTERY_50},
  {40, AU_ROBOT_BATTERY_40},
  {30, AU_ROBOT_BATTERY_30},
  {20, AU_ROBOT_BATTERY_20},
  {10, AU_ROBOT_BATTERY_10},
};


bool k1TrimOutwardCombo()
{
#if MAX_TRIMS >= 4
  return trimDown(K1_TRIM_LEFT_OUT) && trimDown(K1_TRIM_RIGHT_OUT);
#else
  return false;
#endif
}

bool k1AnyTrimInput()
{
#if MAX_TRIMS >= 4
  for (uint8_t i = 0; i < K1_TRIM_HINT_INPUTS; i++) {
    if (trimDown(i)) {
      return true;
    }
  }
#endif

  return false;
}

uint16_t k1HoldTarget()
{
  return state.holdDeactivating ? K1_DEACTIVATE_TICKS : K1_ACTIVATE_TICKS;
}

void k1SetOverlay(K1Overlay overlay, uint16_t ticks)
{
  state.overlay = overlay;
  state.overlayTicks = ticks;
}

void k1PlayActivateLoadingBeep()
{
  audioQueue.playTone(BEEP_DEFAULT_FREQ + 750, 60, 0, PLAY_NOW);
}

void k1MaybePlayActivateLoadingBeep()
{
  if (state.holdDeactivating || state.holdLatched ||
      state.activateBeepStep >= K1_ACTIVATE_BEEP_COUNT) {
    return;
  }

  const uint16_t nextBeepTick = state.activateBeepStep * K1_ACTIVATE_BEEP_TICKS;
  if (state.holdTicks >= nextBeepTick) {
    k1PlayActivateLoadingBeep();
    state.activateBeepStep += 1;
  }
}

void k1PlayActivatedSound()
{
  audioQueue.playFile(K1_ACTIVATE_SOUND);
}

void k1PlayDeactivatedSound()
{
  audioQueue.playFile(K1_DEACTIVATE_SOUND);
}

void k1UpdateState()
{
  const bool combo = k1TrimOutwardCombo();
  const bool trimInput = k1AnyTrimInput();

  if (combo) {
    if (!state.comboWasDown) {
      state.comboWasDown = true;
      state.holdLatched = false;
      state.holdDeactivating = state.active;
      state.holdTicks = 0;
      state.activateBeepStep = 0;
    }
    else if (state.holdTicks < 1000) {
      state.holdTicks += 1;
    }

    k1SetOverlay(state.holdDeactivating ? K1Overlay::Disarming
                                        : K1Overlay::Arming,
                 K1_HINT_TICKS);
    k1MaybePlayActivateLoadingBeep();

    if (state.holdLatched) {
      state.overlay = state.active ? K1Overlay::Activated
                                   : K1Overlay::Deactivated;
      return;
    }

    if (state.holdTicks >= k1HoldTarget()) {
      state.holdLatched = true;
      state.neutral = false;

      if (state.holdDeactivating) {
        state.active = false;
        k1PlayDeactivatedSound();
        k1SetOverlay(K1Overlay::Deactivated, K1_RESULT_TICKS);
      }
      else {
        state.active = true;
        k1PlayActivatedSound();
        k1SetOverlay(K1Overlay::Activated, K1_HINT_TICKS);
      }
    }

    return;
  }

  state.comboWasDown = false;
  state.holdLatched = false;
  state.holdDeactivating = false;
  state.holdTicks = 0;
  state.activateBeepStep = 0;

  if (trimInput) {
    k1SetOverlay(state.active ? K1Overlay::Activated : K1Overlay::Hint,
                 K1_HINT_TICKS);
  }
  else if (state.overlayTicks > 0) {
    state.overlayTicks -= 1;
  }

  if (state.active) {
    state.overlay = K1Overlay::Activated;
  }
  else if (state.overlayTicks == 0) {
    state.overlay = K1Overlay::None;
  }
}

uint8_t k1GaugePercent()
{
  if (state.overlay == K1Overlay::Arming ||
      state.overlay == K1Overlay::Disarming) {
    const uint16_t target = k1HoldTarget();
    uint16_t pct = (state.holdTicks * 100) / target;
    if (pct > 100) {
      pct = 100;
    }
    return state.holdDeactivating ? 100 - pct : pct;
  }

  return state.active ? 100 : 0;
}

#if defined(GUI) && !defined(COLORLCD)
constexpr coord_t K1_TRIM_ARROW_WIDTH = 9;
constexpr coord_t K1_TRIM_ICON_GAP = 5;
constexpr coord_t K1_TRIM_ACTION_GAP = 5;

const char * k1OverlayTitle()
{
  switch (state.overlay) {
    case K1Overlay::Hint:
      return "HOW TO USE";
    case K1Overlay::Arming:
      return "ACTIVATING";
    case K1Overlay::Activated:
      return "ACTIVATED";
    case K1Overlay::Disarming:
      return "DEACTIVATING";
    case K1Overlay::Deactivated:
      return "DEACTIVATED";
    default:
      return "";
  }
}

void k1DrawGauge(coord_t x, coord_t y, coord_t w, coord_t h, uint8_t pct)
{
  lcdDrawRect(x, y, w, h);

  coord_t fill = ((w - 2) * pct) / 100;
  if (fill > 0) {
    lcdDrawFilledRect(x + 1, y + 1, fill, h - 2);
  }
}

void k1DrawOverlayTitle()
{
  lcdDrawText(LCD_W / 2, 19, k1OverlayTitle(),
              SMLSIZE | CENTERED | (state.active ? BLINK : 0));
}

void k1DrawLeftArrow(coord_t x, coord_t y)
{
  lcdDrawLine(x, y, x + 8, y, SOLID, FORCE);
  lcdDrawLine(x, y, x + 4, y - 3, SOLID, FORCE);
  lcdDrawLine(x, y, x + 4, y + 3, SOLID, FORCE);
}

void k1DrawRightArrow(coord_t x, coord_t y)
{
  lcdDrawLine(x, y, x + 8, y, SOLID, FORCE);
  lcdDrawLine(x + 8, y, x + 4, y - 3, SOLID, FORCE);
  lcdDrawLine(x + 8, y, x + 4, y + 3, SOLID, FORCE);
}

void k1DrawTrimComboLine(coord_t y, const char * action, coord_t xOffset = 0)
{
  const LcdFlags flags = SMLSIZE;
  const coord_t plusWidth = getTextWidth("+", 0, flags);
  const coord_t actionWidth = getTextWidth(action, 0, flags);
  const coord_t comboWidth = K1_TRIM_ARROW_WIDTH + K1_TRIM_ICON_GAP +
                             plusWidth + K1_TRIM_ICON_GAP +
                             K1_TRIM_ARROW_WIDTH;
  const coord_t totalWidth = comboWidth + K1_TRIM_ACTION_GAP + actionWidth;
  const coord_t x = (LCD_W - totalWidth) / 2 + xOffset;
  const coord_t iconCenterY = y + 3;
  const coord_t plusX = x + K1_TRIM_ARROW_WIDTH + K1_TRIM_ICON_GAP;
  const coord_t rightArrowX = plusX + plusWidth + K1_TRIM_ICON_GAP;
  const coord_t actionX = rightArrowX + K1_TRIM_ARROW_WIDTH +
                          K1_TRIM_ACTION_GAP;

  k1DrawLeftArrow(x, iconCenterY);
  lcdDrawText(plusX, y, "+", flags);
  k1DrawRightArrow(rightArrowX, iconCenterY);
  lcdDrawText(actionX, y, action, flags);
}
#endif

}

void k1CheckBatteryAlarm()
{
#if defined(CROSSFIRE)
  // Previous valid battery band; the first sample establishes the baseline.
  static int8_t batteryBand = -1;

  if (!TELEMETRY_STREAMING()) {
    return;
  }

  int32_t remaining = -1;
  int32_t linkQuality = 0;
  for (uint8_t i = 0; i < MAX_TELEMETRY_SENSORS; ++i) {
    const auto &sensor = g_model.telemetrySensors[i];
    auto &item = telemetryItems[i];
    if (sensor.type != TELEM_TYPE_CUSTOM || sensor.subId != 0 ||
        sensor.unit != UNIT_PERCENT || sensor.prec != 0 ||
        !item.isAvailable() || item.isOld()) {
      continue;
    }
    // CRSF stores each frame's field index in the telemetry sensor instance.
    if (sensor.id == BATTERY_ID && sensor.instance == 3) {
      remaining = item.value;
    }
    else if (sensor.id == LINK_ID && sensor.instance == 2) {
      linkQuality = item.value;
    }
  }

  if (linkQuality <= 0 || linkQuality > 100 || remaining < 0 || remaining > 100) {
    return;
  }

  uint8_t band = 0;
  while (band < DIM(batteryAnnouncements) &&
         remaining <= batteryAnnouncements[band].percent) {
    ++band;
  }
  const bool crossedThreshold = batteryBand >= 0 && band > batteryBand;
  batteryBand = band;

  if (remaining <= 5) {
    audioEvent(AU_ROBOT_BATTERY_LOW);
  }
  else if (crossedThreshold) {
    audioEvent(batteryAnnouncements[band - 1].event);
  }
#endif
}

// Call once at boot, before the mixer starts. Only an explicit saved stop is
// restored; anything else stays neutral so that the HAT keeps its own state.
void k1Init()
{
  state = K1State();

  FIL file;
  char value = 0;
  UINT count = 0;
  if (f_open(&file, K1_STOP_PATH, FA_READ) == FR_OK) {
    if (f_read(&file, &value, 1, &count) != FR_OK || count != 1) {
      value = 0;
    }
    f_close(&file);
  }
  savedStop = state.active = value == '1';
}

// UI task only: the mixer has already sent the request and never waits for SD.
void k1SaveStop()
{
  static bool failed = false;
  static tmr10ms_t failedAt = 0;

  const bool active = state.active;
  if (active == savedStop || !sdMounted() || UNEXPECTED_SHUTDOWN() ||
      (failed && (tmr10ms_t)(get_tmr10ms() - failedAt) < K1_SAVE_RETRY_TICKS)) {
    return;
  }

  // An interrupted write leaves an empty file, which boots neutral.
  FIL file;
  UINT count = 0;
  bool ok = f_open(&file, K1_STOP_PATH, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
  if (ok) {
    ok = f_write(&file, active ? "1" : "0", 1, &count) == FR_OK && count == 1;
    ok = f_close(&file) == FR_OK && ok;
  }

  failed = !ok;
  if (ok) {
    savedStop = active;
  }
  else {
    failedAt = get_tmr10ms();
  }
}

void k1Wakeup(bool tick10ms)
{
  if (tick10ms) {
    k1UpdateState();
  }

  channelOutputs[K1_CHANNEL] = k1ChannelValue();
  ex_chans[K1_CHANNEL] = k1ChannelValue();
}

bool k1IsActive()
{
  return state.active;
}

bool k1OverlayVisible()
{
  return state.active || state.comboWasDown ||
         state.overlay != K1Overlay::None;
}

int16_t k1ChannelValue()
{
  const int16_t targetUs = state.active    ? K1_ACTIVE_US
                           : state.neutral ? K1_NEUTRAL_US
                                           : K1_INACTIVE_US;
  return 2 * (targetUs - PPM_CH_CENTER(K1_CHANNEL));
}

bool k1DrawOverlay()
{
  if (!k1OverlayVisible()) {
    return false;
  }

#if defined(GUI) && !defined(COLORLCD)
  const uint8_t pct = k1GaugePercent();

  lcdDrawFilledRect(0, 0, LCD_W, LCD_H, SOLID, ERASE);
  lcdDrawRect(0, 0, LCD_W, LCD_H);

  lcdDrawText(2, 1, "E-STOP", DBLSIZE);

  if (state.overlay == K1Overlay::Hint) {
    k1DrawTrimComboLine(20, "0.5s: ACTIVATE", -1);
    k1DrawTrimComboLine(31, "3s: DEACTIVATE");
  }
  else {
    k1DrawOverlayTitle();
  }

  k1DrawGauge(8, 42, LCD_W - 16, 10, pct);

  if (state.overlay == K1Overlay::Arming) {
    k1DrawTrimComboLine(54, "0.5s: ACTIVATE");
  }
  else if (state.overlay == K1Overlay::Disarming) {
    k1DrawTrimComboLine(54, "3s: DEACTIVATE");
  }
  else if (state.active) {
    k1DrawTrimComboLine(54, "3s: DEACTIVATE");
  }
  else if (state.overlay == K1Overlay::Deactivated) {
    lcdDrawText(LCD_W / 2, 54, "Released", SMLSIZE | CENTERED);
  }

#endif

  return true;
}
