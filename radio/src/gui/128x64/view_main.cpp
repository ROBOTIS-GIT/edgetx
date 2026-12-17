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

#include "opentx.h"
#include "hal/adc_driver.h"
#include "hal/rotary_encoder.h"
#include "hal/switch_driver.h"

#include "switches.h"
#include "input_mapping.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#if defined(SDCARD)
#include "ff.h"
#endif

#define BIGSIZE       DBLSIZE
#if defined (PCBTARANIS)
  #define LBOX_CENTERX  (LCD_W/4 + 12)
  #define RBOX_CENTERX  (3*LCD_W/4 - 13)
#else
  #define LBOX_CENTERX  (LCD_W/4 + 10)
  #define RBOX_CENTERX  (3*LCD_W/4 - 10)
#endif
#define MODELNAME_X   (2*FW-2)
#define MODELNAME_Y   (0)
#define PHASE_X       (6*FW-2)
#define PHASE_Y       (2*FH)
#define PHASE_FLAGS   0
#define VBATT_X       (6*FW-1)
#define VBATT_Y       (2*FH)
#define VBATTUNIT_Y   (3*FH)
#define REBOOT_X      (2)
#define BAR_HEIGHT    (BOX_WIDTH-1l) // don't remove the l here to force 16bits maths on 9X
#define TRIM_LEN      21
#define TRIM_LH_X     (TRIM_LEN+4)
#define TRIM_LV_X     3
#define TRIM_RV_X     (LCD_W-4)
#define TRIM_RH_X     (LCD_W-TRIM_LEN-5)
#define TRIM_LH_NEG   (TRIM_LH_X+3*FW+1)
#define TRIM_LH_POS   (TRIM_LH_X-4*FW+3)
#define TRIM_RH_NEG   (TRIM_RH_X+3*FW+1)
#define TRIM_RH_POS   (TRIM_RH_X-4*FW+3)
#define RSSSI_X       (30)
#define RSSSI_Y       (31)
#define RSSI_MAX      105
#define CLOCK_X       53
#define CLOCK_Y       57

#if defined(ASTERISK) || (!defined(USE_WATCHDOG) && !defined(SIMU)) || defined(LOG_TELEMETRY) || \
    defined(LOG_BLUETOOTH) || defined(DEBUG_LATENCY)

static bool isAsteriskDisplayed() {
  return true;
}

#else

#include "hal/abnormal_reboot.h"

static bool isAsteriskDisplayed() {
  return UNEXPECTED_SHUTDOWN();
}
#endif

void drawExternalAntennaAndRSSI()
{
#if defined(INTERNAL_MODULE_PXX1) && defined(EXTERNAL_ANTENNA)
  if (isModuleXJT(INTERNAL_MODULE) && isExternalAntennaEnabled()) {
    lcdDrawText(VBATT_X - 1, VBATT_Y + 8, "E", TINSIZE);
  }
#endif

  if (TELEMETRY_RSSI() > 0) {
    auto warningRSSI = g_model.rfAlarms.warning;
    int8_t value = TELEMETRY_RSSI() - warningRSSI;
    uint8_t step = (RSSI_MAX - warningRSSI) / 4;
    for (uint8_t i = 1; i < 5; i++) {
      if (value > step * (i - 1)) {
        lcdDrawFilledRect(RSSSI_X + i * 4, RSSSI_Y - 2 * i + 1, 3, 2 * i - 1, SOLID, 0);
      }
    }
  }
}

void drawPotsBars()
{
  uint8_t max_pots = adcGetMaxInputs(ADC_INPUT_FLEX);
  uint8_t offset = adcGetInputOffset(ADC_INPUT_FLEX);
  uint8_t configured_pots = 0;

  for (uint8_t i = 0; i < max_pots; i++) {
    if (IS_POT_SLIDER_AVAILABLE(i)) {
      configured_pots ++;
    }
  }

  uint8_t lines = configured_pots > 3 ? 2 : 1;
  uint8_t cols =  configured_pots > 4 ? 3 : configured_pots % 2 ? 3 : 2;
  coord_t xstart =  LCD_W / 2 - (cols % 2 ? 5 : 3);

  for (uint8_t i = 0; i < max_pots; i++) {
    if (IS_POT_SLIDER_AVAILABLE(i)) {
      coord_t x = xstart + (i % cols) * 5;
      coord_t y = lines == 1 ? (LCD_H - 8) : i >= cols ? (LCD_H - 8) : (LCD_H - 8 - BAR_HEIGHT / 2 - 1);
      auto v = calibratedAnalogs[offset + i] + RESX;
      uint8_t len = (v * (BAR_HEIGHT - (lines - 1)) / (RESX * 2 * lines)) + 1l;
      V_BAR(x, y, len);
    }
  }
}

void doMainScreenGraphics()
{
#if defined(SURFACE_RADIO)
  drawWheel(RBOX_CENTERX, calibratedAnalogs[ADC_MAIN_ST]);
  drawThrottle(LBOX_CENTERX, calibratedAnalogs[ADC_MAIN_TH]);
#else
  int16_t calibStickVert = calibratedAnalogs[ADC_MAIN_LV];
  if (g_model.throttleReversed &&
      inputMappingConvertMode(ADC_MAIN_LV) == inputMappingGetThrottle()) {
    calibStickVert = -calibStickVert;
  }
  drawStick(LBOX_CENTERX, calibratedAnalogs[ADC_MAIN_LH], calibStickVert);

  calibStickVert = calibratedAnalogs[ADC_MAIN_RV];
  if (g_model.throttleReversed &&
      inputMappingConvertMode(ADC_MAIN_RV) == inputMappingGetThrottle()) {
    calibStickVert = -calibStickVert;
  }
  drawStick(RBOX_CENTERX, calibratedAnalogs[ADC_MAIN_RH], calibStickVert);
#endif

  drawPotsBars();
}

void displayTrims(uint8_t phase)
{
#if defined(SURFACE_RADIO)
  static uint8_t x[] = {TRIM_RH_X, TRIM_LH_X, TRIM_RV_X, TRIM_LV_X, TRIM_LV_X};
  static uint8_t vert[] = {0, 0, 1, 1, 1};
#else
  static uint8_t x[] = {TRIM_LH_X, TRIM_LV_X, TRIM_RV_X, TRIM_RH_X, TRIM_LH_X, TRIM_LV_X, TRIM_RH_X, TRIM_RV_X};
  static uint8_t vert[] = {0, 1, 1, 0, 0, 1, 0, 1};
#endif

  bool squareMarker = (keysGetMaxTrims() <= 4);

  for (uint8_t i = 0; i < keysGetMaxTrims(); i++) {

    if (getRawTrimValue(phase, i).mode == TRIM_MODE_NONE || getRawTrimValue(phase, i).mode == TRIM_MODE_3POS)
      continue;

    coord_t ym;
    uint8_t stickIndex = inputMappingConvertMode(i);
    coord_t xm = x[stickIndex];
    uint8_t att = ROUND;
    int16_t val = getTrimValue(phase, i);

    int16_t dir = val;
    bool exttrim = false;
    if (val < TRIM_MIN || val > TRIM_MAX) {
      exttrim = true;
    }
    val = (val * TRIM_LEN) / TRIM_MAX;
    if (val < -TRIM_LEN) {
      val = -TRIM_LEN;
    }
    else if (val > TRIM_LEN) {
      val = TRIM_LEN;
    }

    uint8_t nx, ny;
    LcdFlags nFlg = TINSIZE;

    if (vert[i]) {
      ym = 31;
      if (!getPixel(xm, ym))
        lcdDrawSolidVerticalLine(xm, ym - TRIM_LEN, TRIM_LEN * 2 + 1);
      if (squareMarker) {
        if (i != 2 || !g_model.thrTrim) {
          lcdDrawSolidVerticalLine(xm - 1, ym - 1, 3);
          lcdDrawSolidVerticalLine(xm + 1, ym - 1, 3);
        }
        ym -= val;
        lcdDrawFilledRect(xm - 3, ym - 3, 7, 7, SOLID, att | ERASE);
        if (dir >= 0) {
          lcdDrawSolidHorizontalLine(xm - 1, ym - 1, 3);
        }
        if (dir <= 0) {
          lcdDrawSolidHorizontalLine(xm - 1, ym + 1, 3);
        }
        if (exttrim) {
          lcdDrawSolidHorizontalLine(xm - 1, ym, 3);
        }
      }
      else {
        ym -= val;
        if ((i > 3 && xm < LCD_W / 2) || (i < 4 && xm > LCD_W / 2) ) {
          lcdDrawSolidVerticalLine(xm - 1, ym, 1);
          lcdDrawSolidVerticalLine(xm - 2, ym - 1, 3);
          lcdDrawSolidVerticalLine(xm - 3, ym - 2, 5);
        }
        else {
          lcdDrawSolidVerticalLine(xm + 1, ym, 1);
          lcdDrawSolidVerticalLine(xm + 2, ym - 1, 3);
          lcdDrawSolidVerticalLine(xm + 3, ym - 2, 5);
        }
      }
      nx = dir > 0 ? 12 : 52;
      ny = xm - 2;
      nFlg |= VERTICAL;
    }
    else {
      ym = 60;
      if (!getPixel(xm, ym))
        lcdDrawSolidHorizontalLine(xm - TRIM_LEN, ym, TRIM_LEN * 2 + 1);
      if (squareMarker) {
        lcdDrawSolidHorizontalLine(xm - 1, ym - 1, 3);
        lcdDrawSolidHorizontalLine(xm - 1, ym + 1, 3);
        xm += val;
        lcdDrawFilledRect(xm - 3, ym - 3, 7, 7, SOLID, att | ERASE);
        if (dir >= 0) {
          lcdDrawSolidVerticalLine(xm + 1, ym - 1, 3);
        }
        if (dir <= 0) {
          lcdDrawSolidVerticalLine(xm - 1, ym - 1, 3);
        }
        if (exttrim) {
          lcdDrawSolidVerticalLine(xm, ym - 1, 3);
        }
      }
      else {
        xm += val;
        if (i > 3) {
          lcdDrawSolidHorizontalLine(xm, ym + 1, 1);
          lcdDrawSolidHorizontalLine(xm - 1, ym + 2, 3);
          lcdDrawSolidHorizontalLine(xm - 2, ym + 3, 5);
        }
        else {
          lcdDrawSolidHorizontalLine(xm, ym - 1, 1);
          lcdDrawSolidHorizontalLine(xm - 1, ym - 2, 3);
          lcdDrawSolidHorizontalLine(xm - 2, ym - 3, 5);
        }
      }
      nx = xm < LCD_W / 2 ? (dir > 0 ? TRIM_LH_POS : TRIM_LH_NEG)
                          : (dir > 0 ? TRIM_RH_POS : TRIM_RH_NEG);
      ny = ym - 2;
    }
    if (g_model.displayTrims != DISPLAY_TRIMS_NEVER && dir != 0 && i < 4) {
      if (g_model.displayTrims == DISPLAY_TRIMS_ALWAYS ||
          (trimsDisplayTimer > 0 && (trimsDisplayMask & (1 << i)))) {
        lcdDrawNumber(nx, ny, -abs(dir), nFlg | (dir < 0 ? RIGHT : 0));
      }
    }
    if (squareMarker)
      lcdDrawSquare(xm - 3, ym - 3, 7, att);
  }
}

void displayBattVoltage()
{
#if defined(BATTGRAPH)
  putsVBat(VBATT_X - 8, VBATT_Y + 1, RIGHT);
  lcdDrawSolidFilledRect(VBATT_X - 25, VBATT_Y + 9, 21, 5);
  lcdDrawSolidVerticalLine(VBATT_X - 4, VBATT_Y + 10, 3);
  uint8_t count = GET_TXBATT_BARS(20);

  #if defined(HARDWARE_CHARGING_STATE)
  if (IS_CHARGING_STATE()) {
    count = (get_tmr10ms() & 127u) * count / 128;
  }
#endif
  for (uint8_t i = 0; i < count; i += 2) {
#if defined(USB_CHARGER)
    if ((i >= count - 2) && usbChargerLed() && BLINK_ON_PHASE)  // Blink last segment on charge
      continue;
#endif
    lcdDrawSolidVerticalLine(VBATT_X - 24 + i, VBATT_Y + 10, 3);
  }
  if (!IS_TXBATT_WARNING() || BLINK_ON_PHASE)
    lcdDrawSolidFilledRect(VBATT_X - 26, VBATT_Y, 24, 15);
#else
  LcdFlags att = (IS_TXBATT_WARNING() ? BLINK|INVERS : 0) | BIGSIZE;
  putsVBat(VBATT_X-1, VBATT_Y, att|NO_UNIT);
  lcdDrawChar(VBATT_X, VBATTUNIT_Y, 'V');
#endif
}

static int8_t k1FindTelemetrySensor(const char *label)
{
  for (uint8_t i = 0; i < MAX_TELEMETRY_SENSORS; i++) {
    if (strncmp(g_model.telemetrySensors[i].label, label, TELEM_LABEL_LEN) == 0) {
      return i;
    }
  }

  return -1;
}

static bool k1TelemetryValue(const char *label, int32_t &value)
{
  const int8_t index = k1FindTelemetrySensor(label);
  if (index < 0 || !telemetryItems[index].isAvailable() || telemetryItems[index].isOld()) {
    return false;
  }

  value = telemetryItems[index].value;
  return true;
}

static int16_t k1RadioBatteryPercent()
{
  return GET_TXBATT_BARS(100);
}

static void drawK1BatteryLine(coord_t x, coord_t y, const char *label, int16_t percent, LcdFlags flags)
{
  char text[12];
  if (percent >= 0) {
    snprintf(text, sizeof(text), "%s [%d%%]", label, percent);
  }
  else {
    snprintf(text, sizeof(text), "%s [--%%]", label);
  }

  lcdDrawText(x, y, text, flags);
}

enum K1LinkStatus {
  K1_LINK_OK,
  K1_LINK_NO_BATT,
  K1_LINK_WEAK,
  K1_LINK_LOST,
};

static bool k1BatteryTelemetryAvailable()
{
  int32_t value = 0;
  return k1TelemetryValue("Bat%", value) || k1TelemetryValue("RxBt", value);
}

static K1LinkStatus k1LinkStatus()
{
  int32_t value = 0;
  if (k1TelemetryValue("RQly", value)) {
    if (value <= 0) {
      return K1_LINK_LOST;
    }
    else if (value < 70) {
      return K1_LINK_WEAK;
    }

    return k1BatteryTelemetryAvailable() ? K1_LINK_OK : K1_LINK_NO_BATT;
  }

  return K1_LINK_LOST;
}

static const char * k1LinkStatusText(K1LinkStatus status)
{
  switch (status) {
    case K1_LINK_OK:
      return "OK";
    case K1_LINK_NO_BATT:
      return "NO BATT";
    case K1_LINK_WEAK:
      return "WEAK";
    default:
      return "LOST";
  }
}

static int16_t k1RobotBatteryPercent(K1LinkStatus linkStatus)
{
  if (linkStatus == K1_LINK_LOST) {
    return -1;
  }

  int32_t value = 0;
  if (!k1TelemetryValue("Bat%", value)) {
    return -1;
  }

  if (value < 0) {
    value = 0;
  }
  else if (value > 100) {
    value = 100;
  }

  return value;
}

static void drawK1LinkStatus(coord_t x, coord_t y, K1LinkStatus status, LcdFlags flags)
{
  lcdDrawText(x, y, "Link ", flags);
  lcdDrawText(x + getTextWidth("Link ", 0, flags),
              y,
              k1LinkStatusText(status),
              flags | (status == K1_LINK_OK ? 0 : BLINK));
}

static void drawK1BatteryStatus(coord_t x, coord_t y, LcdFlags flags)
{
  const K1LinkStatus linkStatus = k1LinkStatus();
  lcdDrawFilledRect(x - 1, y, LCD_W - x + 1, 25, SOLID, ERASE);
  drawK1BatteryLine(x, y, "K1", k1RobotBatteryPercent(linkStatus), flags);
  drawK1BatteryLine(x, y + 8, "RC", k1RadioBatteryPercent(), flags | (IS_TXBATT_WARNING() ? BLINK : 0));
  drawK1LinkStatus(x, y + 16, linkStatus, flags);
}

constexpr uint8_t K1_MODE_GVAR = 0;
constexpr uint8_t K1_MODE_FM = 0;
constexpr uint8_t K1_MODE_MIN_COUNT = 10;
constexpr uint8_t K1_MODE_DEFAULT_COUNT = 20;
constexpr uint8_t K1_MODE_MAX_COUNT = 200;
constexpr uint8_t K1_MODE_NAME_LENGTH = 21;

struct K1ModeEntry {
  char name[K1_MODE_NAME_LENGTH];
  int16_t value;
};

// Keep 20 fallback modes, using the same zero-based slot mapping as SD modes.
static const K1ModeEntry k1DefaultModes[K1_MODE_DEFAULT_COUNT] = {
  { "Mimic_squat", -100 },
  { "Mimic_dance1", -99 },
  { "Mimic_dance2", -98 },
  { "Mimic_custom1", -97 },
  { "Mimic_custom2", -96 },
  { "Mimic_custom3", -95 },
  { "Mimic_custom4", -94 },
  { "Mimic_custom5", -93 },
  { "Mimic_custom6", -92 },
  { "Mimic_custom7", -91 },
  { "Mimic_custom8", -90 },
  { "Mimic_custom9", -89 },
  { "Mimic_custom10", -88 },
  { "Mimic_custom11", -87 },
  { "Mimic_custom12", -86 },
  { "Mimic_custom13", -85 },
  { "Mimic_custom14", -84 },
  { "Mimic_custom15", -83 },
  { "Mimic_custom16", -82 },
  { "Mimic_custom17", -81 },
};

static K1ModeEntry k1Modes[K1_MODE_MAX_COUNT];
static uint8_t k1ModeCount = K1_MODE_DEFAULT_COUNT;
static bool k1ModesLoaded = false;
static bool k1ModeEdit = false;
static uint8_t k1ModeCursor = 0;
static K1ModeEntry k1SetupModes[K1_MODE_MAX_COUNT];
static uint8_t k1SetupModeCount = K1_MODE_DEFAULT_COUNT;
static uint8_t k1SetupNameCursor = 0;

// Slots 0..199 map to -100..99 percent and 1000..1995 us (1% / 5 us steps).
static int16_t k1ModeValueForSlot(uint8_t index)
{
  return -100 + index;
}

static uint16_t k1ModePwmForSlot(uint8_t index)
{
  return 1000 + index * 5;
}

static void k1SetExtendedDefaultName(K1ModeEntry &mode, uint8_t index)
{
  snprintf(mode.name, sizeof(mode.name), "Mimic_custom%u",
           (unsigned)(index - 2));
}

static char * k1TrimModeField(char *text)
{
  while (*text != '\0' && isspace((unsigned char)*text)) {
    text++;
  }

  char *end = text + strlen(text);
  while (end > text && isspace((unsigned char)end[-1])) {
    *--end = '\0';
  }

  return text;
}

static void k1LoadDefaultModes()
{
  for (uint8_t i = 0; i < K1_MODE_DEFAULT_COUNT; i++) {
    k1Modes[i] = k1DefaultModes[i];
  }
  k1ModeCount = K1_MODE_DEFAULT_COUNT;
}

static bool k1ParseModeNumber(char *text, int32_t &value)
{
  char *start = k1TrimModeField(text);
  char *end = nullptr;
  const long parsed = strtol(start, &end, 10);
  if (end == start) {
    return false;
  }

  end = k1TrimModeField(end);
  if (*end != '\0') {
    return false;
  }

  value = parsed;
  return true;
}

static bool k1ParseModeLine(char *line, K1ModeEntry &mode)
{
  char *name = k1TrimModeField(line);
  char *firstComma = strchr(name, ',');
  if (firstComma == nullptr) {
    return false;
  }
  *firstComma = '\0';

  char *pwmText = firstComma + 1;
  char *secondComma = strchr(pwmText, ',');
  if (secondComma == nullptr) {
    return false;
  }
  *secondComma = '\0';

  char *pctText = secondComma + 1;
  name = k1TrimModeField(name);
  const size_t nameLength = strlen(name);
  if (nameLength == 0 || nameLength >= K1_MODE_NAME_LENGTH) {
    return false;
  }

  int32_t ignoredPwm = 0;
  int32_t pct = 0;
  if (!k1ParseModeNumber(pwmText, ignoredPwm) ||
      !k1ParseModeNumber(pctText, pct) ||
      pct < -100 || pct > 100) {
    return false;
  }

  strncpy(mode.name, name, K1_MODE_NAME_LENGTH - 1);
  mode.name[K1_MODE_NAME_LENGTH - 1] = '\0';
  mode.value = pct;
  return true;
}

#if defined(SDCARD)
static const char K1_MODE_CONFIG_PATH[] = RADIO_PATH PATH_SEPARATOR "k1-modes.txt";
static const char K1_MODE_CONFIG_TMP_PATH[] = RADIO_PATH PATH_SEPARATOR "k1-modes.tmp";
static const char K1_MODE_CONFIG_BACKUP_PATH[] = RADIO_PATH PATH_SEPARATOR "k1-modes.bak";

static bool k1LoadModesFromSd()
{
  FIL file;
  if (f_open(&file, K1_MODE_CONFIG_PATH, FA_OPEN_EXISTING | FA_READ) != FR_OK) {
    return false;
  }

  uint8_t count = 0;
  bool ok = true;
  char line[96];

  while (f_gets(line, sizeof(line), &file) != nullptr) {
    char *trimmed = k1TrimModeField(line);
    if (*trimmed == '\0' || *trimmed == '#') {
      continue;
    }
    if (count >= K1_MODE_MAX_COUNT || !k1ParseModeLine(trimmed, k1SetupModes[count])) {
      ok = false;
      break;
    }
    count++;
  }

  f_close(&file);
  if (!ok || count < K1_MODE_MIN_COUNT || count > K1_MODE_MAX_COUNT) {
    return false;
  }

  for (uint8_t i = 0; i < count; i++) {
    k1Modes[i] = k1SetupModes[i];
    k1Modes[i].value = k1ModeValueForSlot(i);
  }
  k1ModeCount = count;
  return true;
}

static bool k1WriteModeText(FIL &file, const char *text)
{
  UINT written = 0;
  const UINT length = strlen(text);
  return f_write(&file, text, length, &written) == FR_OK && written == length;
}

static bool k1SaveSetupModesToSd()
{
  FIL file;
  f_unlink(K1_MODE_CONFIG_TMP_PATH);
  if (f_open(&file, K1_MODE_CONFIG_TMP_PATH, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) {
    return false;
  }

  bool ok = k1WriteModeText(file, "# Cyclo RadioMaster main screen mode table\r\n") &&
            k1WriteModeText(file, "# name,pwm,pct\r\n");
  char line[96];
  for (uint8_t i = 0; ok && i < k1SetupModeCount; i++) {
    if (k1SetupModes[i].name[0] == '\0') {
      ok = false;
      break;
    }

    const int length = snprintf(line, sizeof(line), "%s,%u,%d\r\n",
                                k1SetupModes[i].name,
                                (unsigned)k1ModePwmForSlot(i),
                                (int)k1ModeValueForSlot(i));
    ok = length > 0 && (size_t)length < sizeof(line) && k1WriteModeText(file, line);
  }

  if (ok) {
    ok = f_sync(&file) == FR_OK;
  }
  if (f_close(&file) != FR_OK) {
    ok = false;
  }
  if (!ok) {
    f_unlink(K1_MODE_CONFIG_TMP_PATH);
    return false;
  }

  f_unlink(K1_MODE_CONFIG_BACKUP_PATH);
  const FRESULT backupResult = f_rename(K1_MODE_CONFIG_PATH, K1_MODE_CONFIG_BACKUP_PATH);
  const bool hadExistingFile = backupResult == FR_OK;
  if (backupResult != FR_OK && backupResult != FR_NO_FILE) {
    f_unlink(K1_MODE_CONFIG_TMP_PATH);
    return false;
  }

  if (f_rename(K1_MODE_CONFIG_TMP_PATH, K1_MODE_CONFIG_PATH) != FR_OK) {
    if (hadExistingFile) {
      f_rename(K1_MODE_CONFIG_BACKUP_PATH, K1_MODE_CONFIG_PATH);
    }
    f_unlink(K1_MODE_CONFIG_TMP_PATH);
    return false;
  }

  return true;
}
#endif

static void k1EnsureModesLoaded()
{
  if (k1ModesLoaded) {
    return;
  }

  k1LoadDefaultModes();
#if defined(SDCARD)
  k1LoadModesFromSd();
#endif
  k1ModesLoaded = true;
}

static uint8_t k1NearestMode(int16_t value)
{
  k1EnsureModesLoaded();
  uint8_t best = 0;
  int16_t bestDiff = abs(value - k1Modes[0].value);

  for (uint8_t i = 1; i < k1ModeCount; i++) {
    const int16_t diff = abs(value - k1Modes[i].value);
    if (diff < bestDiff) {
      best = i;
      bestDiff = diff;
    }
  }

  return best;
}

static uint8_t k1SelectedMode()
{
  return k1NearestMode(GVAR_VALUE(K1_MODE_GVAR, K1_MODE_FM));
}

static void k1SyncModeCursor()
{
  k1ModeCursor = k1SelectedMode();
}

static void k1SetMode(uint8_t index)
{
  k1EnsureModesLoaded();
  if (index >= k1ModeCount) {
    index = k1ModeCount - 1;
  }

  k1ModeCursor = index;
  setGVarValue(K1_MODE_GVAR, k1Modes[index].value, K1_MODE_FM);
}

static void k1ChangeMode(int8_t delta)
{
  k1EnsureModesLoaded();
  int16_t next = (int16_t)k1ModeCursor + delta;
  next %= k1ModeCount;
  if (next < 0) next += k1ModeCount;

  k1SetMode(next);
}

static int8_t k1ModeScrollStep()
{
  const int8_t speed = rotaryEncoderGetAccel();
  if (speed >= ROTENC_HIGHSPEED) return 4;
  if (speed >= ROTENC_MIDSPEED) return 2;
  return 1;
}

static void k1BeginMimicSetup()
{
  k1EnsureModesLoaded();
  k1SetupModeCount = k1ModeCount;
  for (uint8_t i = 0; i < k1ModeCount; i++) {
    k1SetupModes[i] = k1Modes[i];
  }
  for (uint8_t i = k1ModeCount; i < K1_MODE_MAX_COUNT; i++) {
    k1SetExtendedDefaultName(k1SetupModes[i], i);
    k1SetupModes[i].value = k1ModeValueForSlot(i);
  }
  k1SetupNameCursor = 0;
}

static bool k1IsModeNameChar(int value)
{
  const char c = value;
  return c == ' ' || c == '-' || c == '_' ||
         (c >= '0' && c <= '9') ||
         (c >= 'A' && c <= 'Z') ||
         (c >= 'a' && c <= 'z');
}

static void k1TrimSetupModeName(char *name)
{
  for (int8_t i = K1_MODE_NAME_LENGTH - 2; i >= 0; i--) {
    if (name[i] == ' ') {
      name[i] = '\0';
    }
    else if (name[i] != '\0') {
      break;
    }
  }
}

static void k1EditSetupModeName(coord_t x, coord_t y, char *name, event_t event,
                                bool active, uint8_t oldEditMode)
{
  constexpr uint8_t visibleChars = (LCD_W - 18) / FW;
  uint8_t offset = 0;
  if (s_editMode > 0 && k1SetupNameCursor >= visibleChars) {
    offset = k1SetupNameCursor - visibleChars + 1;
  }

  const bool editing = active && s_editMode > 0;
  lcdDrawSizedText(x, y, name + offset, visibleChars,
                   active && !editing ? INVERS | FIXEDWIDTH : FIXEDWIDTH);
  if (!active) {
    return;
  }

  if (s_editMode <= 0) {
    k1SetupNameCursor = 0;
  }
  else {
    const uint8_t editedCursor = k1SetupNameCursor;
    char value = name[k1SetupNameCursor] ? name[k1SetupNameCursor] : ' ';
    if (IS_NEXT_EVENT(event) || IS_PREVIOUS_EVENT(event)) {
      value = checkIncDec(event, abs(value), ' ', 'z', 0, k1IsModeNameChar);
    }

    switch (event) {
      case EVT_KEY_BREAK(KEY_ENTER):
        if (s_editMode == EDIT_MODIFY_FIELD) {
          s_editMode = EDIT_MODIFY_STRING;
          k1SetupNameCursor = 0;
        }
        else if (k1SetupNameCursor < K1_MODE_NAME_LENGTH - 2) {
          k1SetupNameCursor++;
        }
        else {
          s_editMode = 0;
        }
        break;

      case EVT_KEY_LONG(KEY_ENTER):
        if (value == ' ') {
          s_editMode = 0;
          killEvents(event);
        }
        else if (value >= 'A' && value <= 'Z') {
          value = 'a' + value - 'A';
        }
        else if (value >= 'a' && value <= 'z') {
          value = 'A' + value - 'a';
        }
        break;
    }

    name[editedCursor] = value;
    name[K1_MODE_NAME_LENGTH - 1] = '\0';

    offset = k1SetupNameCursor >= visibleChars
                 ? k1SetupNameCursor - visibleChars + 1
                 : 0;
    const char cursorValue = name[k1SetupNameCursor]
                                 ? name[k1SetupNameCursor]
                                 : ' ';
    const coord_t cursorX = x + (k1SetupNameCursor - offset) * FW;
    lcdDrawChar(cursorX, y, cursorValue, ERASEBG | FIXEDWIDTH);
    if (BLINK_ON_PHASE) {
      lcdDrawSolidHorizontalLine(cursorX, y + FH - 1, FW);
    }
  }

  if (oldEditMode > 0 && s_editMode == 0) {
    k1TrimSetupModeName(name);
  }
}

static bool k1ApplyMimicSetup()
{
#if defined(SDCARD)
  if (!k1SaveSetupModesToSd()) {
    return false;
  }
#else
  return false;
#endif

  const uint8_t previousMode = k1SelectedMode();
  k1ModeCount = k1SetupModeCount;
  for (uint8_t i = 0; i < k1ModeCount; i++) {
    k1Modes[i] = k1SetupModes[i];
    k1Modes[i].value = k1ModeValueForSlot(i);
  }
  k1ModesLoaded = true;
  k1SetMode(min<uint8_t>(previousMode, k1ModeCount - 1));
  return true;
}

static void menuK1MimicSetup(event_t event)
{
  if (event == EVT_ENTRY) {
    k1BeginMimicSetup();
  }

  const uint8_t oldEditMode = s_editMode;
  SIMPLE_SUBMENU("MIMIC SETUP", k1SetupModeCount + 3);

  for (uint8_t row = 0; row < LCD_LINES - 1; row++) {
    const uint8_t item = row + menuVerticalOffset;
    const coord_t y = MENU_HEADER_HEIGHT + 1 + row * FH;
    const bool active = menuVerticalPosition == item;
    const LcdFlags attr = active ? (s_editMode > 0 ? BLINK | INVERS : INVERS) : 0;

    if (item == 0) {
      lcdDrawText(0, y, "Mode count");
      lcdDrawNumber(LCD_W - 1, y, k1SetupModeCount, RIGHT | attr);
      if (active && s_editMode > 0) {
        k1SetupModeCount = checkIncDec(event, k1SetupModeCount,
                                       K1_MODE_MIN_COUNT, K1_MODE_MAX_COUNT, 0);
      }
    }
    else if (item <= k1SetupModeCount) {
      const uint8_t modeIndex = item - 1;
      lcdDrawNumber(0, y, modeIndex + 1, LEADING0, 3);
      k1EditSetupModeName(4 * FW, y, k1SetupModes[modeIndex].name, event,
                          active, oldEditMode);
    }
    else if (item == k1SetupModeCount + 1) {
      lcdDrawText(LCD_W / 2, y, "Save & Apply", CENTERED | attr);
      if (active && event == EVT_KEY_BREAK(KEY_ENTER)) {
        s_editMode = 0;
        if (k1ApplyMimicSetup()) {
          AUDIO_WARNING2();
          POPUP_WARNING("Mimic modes saved");
        }
        else {
          AUDIO_WARNING1();
          POPUP_WARNING("SD write failed");
        }
      }
    }
    else if (item == k1SetupModeCount + 2) {
      lcdDrawText(LCD_W / 2, y, "Discard", CENTERED | attr);
      if (active && event == EVT_KEY_BREAK(KEY_ENTER)) {
        s_editMode = 0;
        popMenu();
      }
    }
  }
}

static int8_t k1FindSwitchIndex(const char *name)
{
  for (uint8_t i = 0; i < switchGetMaxSwitches(); i++) {
    if (SWITCH_EXISTS(i)) {
      const char *switchName = switchGetName(i);
      if (switchName != nullptr && strcmp(switchName, name) == 0) {
        return i;
      }
    }
  }

  return -1;
}

static bool k1IsSeHeld()
{
  static int8_t seIndex = -2;
  if (seIndex == -2) {
    seIndex = k1FindSwitchIndex("SE");
  }

  return seIndex >= 0 && switchGetPosition(seIndex) == SWITCH_HW_DOWN;
}

static const char * k1CurrentModeName()
{
  static int8_t scIndex = -2;
  static int8_t sbIndex = -2;
  if (scIndex == -2) {
    scIndex = k1FindSwitchIndex("SC");
    sbIndex = k1FindSwitchIndex("SB");
  }

  // Show the switch request, not the robot's reported state.
  if (scIndex < 0) {
    return "-";
  }

  switch (switchGetPosition(scIndex)) {
    case SWITCH_HW_UP:
      return "Damping";
    case SWITCH_HW_MID:
      return "ReadyPose";
    case SWITCH_HW_DOWN:
      break;
  }

  if (sbIndex >= 0) {
    switch (switchGetPosition(sbIndex)) {
      case SWITCH_HW_UP:
        return "Locomotion";
      case SWITCH_HW_DOWN:
        return "SelectedMode";
      case SWITCH_HW_MID:
        break;
    }
  }
  return "-";
}

static void drawK1ModePanel()
{
  k1EnsureModesLoaded();
  if (!k1ModeEdit) {
    k1SyncModeCursor();
  }

  char text[18];
  snprintf(text, sizeof(text), "Mode %02u/%02u",
           (unsigned)k1ModeCursor, (unsigned)(k1ModeCount - 1));

  lcdDrawFilledRect(0, 18, LCD_W, LCD_H - 18, SOLID, ERASE);
  lcdDrawText(2, 20, text, 0);
  lcdDrawText(2, 32, k1Modes[k1ModeCursor].name, 0);
  lcdDrawText(2, 44, k1CurrentModeName(), 0);
  lcdDrawText(LCD_W - 1, 54, k1ModeEdit ? "EDIT" : "VIEW",
              RIGHT | (k1ModeEdit ? BLINK : 0));
}

static constexpr uint8_t K1_QR_SIZE = 21;
static constexpr uint8_t K1_QR_SCALE = 2;
static constexpr coord_t K1_QR_X = (LCD_W - K1_QR_SIZE * K1_QR_SCALE) / 2;
static constexpr coord_t K1_QR_Y = 19;
static constexpr coord_t K1_DOCS_TITLE_X = 2;
static constexpr coord_t K1_DOCS_TITLE_Y = 2;
static constexpr coord_t K1_ROBOTIS_WORDMARK_W = 72;
static constexpr coord_t K1_ROBOTIS_WORDMARK_H = 13;

static const uint8_t k1RobotisWordmark[] = {
  K1_ROBOTIS_WORDMARK_W, K1_ROBOTIS_WORDMARK_H,
  0xff, 0xff, 0xff, 0x87, 0xe7, 0xe7, 0xe7, 0xe7, 0xe7, 0xff, 0x7e, 0xfc,
  0xfc, 0xfe, 0x1e, 0x0f, 0x0f, 0x07, 0x07, 0x0f, 0x1f, 0xfe, 0xfc, 0xff,
  0xff, 0xff, 0xff, 0xc7, 0xe7, 0xe7, 0xe7, 0xe7, 0xff, 0xff, 0xfe, 0xfc,
  0xfc, 0xfe, 0x1e, 0x0f, 0x07, 0x07, 0x07, 0x0f, 0xfe, 0xfc, 0xfc, 0xf7,
  0x07, 0x07, 0xff, 0xff, 0xff, 0xff, 0x07, 0x07, 0x07, 0x07, 0xff, 0xff,
  0xff, 0x7e, 0xff, 0xe7, 0xe7, 0xe7, 0xe7, 0xe7, 0xe7, 0xe7, 0xc3, 0x80,
  0x1f, 0x1f, 0x1f, 0x00, 0x01, 0x03, 0x07, 0x0f, 0x1e, 0x1c, 0x18, 0x11,
  0x07, 0x0f, 0x0f, 0x1e, 0x1e, 0x1c, 0x1c, 0x1e, 0x1f, 0x0f, 0x07, 0x1f,
  0x1f, 0x1f, 0x1f, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1f, 0x1f, 0x0f, 0x07,
  0x07, 0x0f, 0x1f, 0x1e, 0x1c, 0x1c, 0x1c, 0x1e, 0x0f, 0x0f, 0x07, 0x01,
  0x00, 0x00, 0x1f, 0x1f, 0x1f, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x1f,
  0x1f, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1f, 0x0f, 0x07,
};

// QR payload: HTTPS://DOCS.ROBOTIS.COM
// The scheme/host are uppercase so the code fits in a scan-friendly Version 1 QR.
static const uint32_t k1QrDocsRobotis[K1_QR_SIZE] = {
  0b111111100010001111111,
  0b100000100111101000001,
  0b101110101111001011101,
  0b101110100011101011101,
  0b101110100011101011101,
  0b100000100100101000001,
  0b111111101010101111111,
  0b000000001100000000000,
  0b111011111011011000100,
  0b001011011111000101111,
  0b010110110110010110000,
  0b110100001101110000000,
  0b110111101001111010001,
  0b000000001110001110001,
  0b111111101111111111101,
  0b100000101000001110010,
  0b101110101011110010110,
  0b101110100101000000010,
  0b101110101001000100001,
  0b100000101100010001011,
  0b111111101110100101001,
};

static void drawK1DocsQrPage()
{
  lcdDrawFilledRect(0, 0, LCD_W, LCD_H, SOLID, ERASE);
  lcdDraw1bitBitmap(K1_DOCS_TITLE_X, K1_DOCS_TITLE_Y, k1RobotisWordmark, 0);

  coord_t docsX = K1_DOCS_TITLE_X + K1_ROBOTIS_WORDMARK_W + 5;
  const uint8_t docsWidth = getTextWidth("Docs", 0, MIDSIZE);
  if (docsX + docsWidth > LCD_W - 1) {
    docsX = LCD_W - 1 - docsWidth;
  }
  lcdDrawText(docsX, K1_DOCS_TITLE_Y, "Docs", MIDSIZE);

  for (uint8_t row = 0; row < K1_QR_SIZE; row++) {
    const uint32_t bits = k1QrDocsRobotis[row];
    for (uint8_t col = 0; col < K1_QR_SIZE; col++) {
      if (bits & (1u << (K1_QR_SIZE - 1 - col))) {
        lcdDrawFilledRect(K1_QR_X + col * K1_QR_SCALE,
                          K1_QR_Y + row * K1_QR_SCALE,
                          K1_QR_SCALE,
                          K1_QR_SCALE);
      }
    }
  }
}

static void k1MoveMainView(bool forward)
{
  const uint8_t viewBase = g_eeGeneral.view & 0x0f;

  if (forward) {
    if (viewBase == VIEW_INPUTS) {
      g_eeGeneral.view = VIEW_TIMER2;
    }
    else if (viewBase == VIEW_TIMER2) {
      g_eeGeneral.view = VIEW_CHAN_MONITOR;
    }
    else {
      g_eeGeneral.view = VIEW_INPUTS;
    }
  }
  else {
    if (viewBase == VIEW_INPUTS) {
      g_eeGeneral.view = VIEW_CHAN_MONITOR;
    }
    else if (viewBase == VIEW_TIMER2) {
      g_eeGeneral.view = VIEW_INPUTS;
    }
    else {
      g_eeGeneral.view = VIEW_TIMER2;
    }
  }

  k1ModeEdit = false;
  storageDirty(EE_GENERAL);
}

#if defined(RADIO_T8) || defined(RADIO_COMMANDO8)
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_LONG(KEY_ENTER)
#define EVT_KEY_PREVIOUS_VIEW          EVT_KEY_BREAK(KEY_PAGEUP)
#define EVT_KEY_NEXT_VIEW              EVT_KEY_FIRST(KEY_PAGEDN)
#define EVT_KEY_NEXT_PAGE              EVT_KEY_FIRST(KEY_PLUS)
#define EVT_KEY_PREVIOUS_PAGE          EVT_KEY_FIRST(KEY_MINUS)
#define EVT_KEY_MODEL_MENU             EVT_KEY_FIRST(KEY_MODEL)
#define EVT_KEY_GENERAL_MENU           EVT_KEY_FIRST(KEY_SYS)
#define EVT_KEY_TELEMETRY              EVT_KEY_LONG(KEY_PAGEUP)
#elif defined(NAVIGATION_X7_TX12)
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_LONG(KEY_ENTER)
#define EVT_KEY_PREVIOUS_VIEW          EVT_KEY_FIRST(KEY_PAGEUP)
#define EVT_KEY_NEXT_VIEW              EVT_KEY_FIRST(KEY_PAGEDN)
#define EVT_KEY_NEXT_PAGE              EVT_ROTARY_RIGHT
#define EVT_KEY_PREVIOUS_PAGE          EVT_ROTARY_LEFT
#define EVT_KEY_MODEL_MENU             EVT_KEY_FIRST(KEY_MODEL)
#define EVT_KEY_GENERAL_MENU           EVT_KEY_FIRST(KEY_SYS)
#define EVT_KEY_TELEMETRY              EVT_KEY_FIRST(KEY_TELE)
#elif defined(NAVIGATION_X7)  || defined(NAVIGATION_TBS)
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_LONG(KEY_ENTER)
#define EVT_KEY_NEXT_VIEW              EVT_KEY_BREAK(KEY_PAGE)
#define EVT_KEY_NEXT_PAGE              EVT_ROTARY_RIGHT
#define EVT_KEY_PREVIOUS_PAGE          EVT_ROTARY_LEFT
#define EVT_KEY_MODEL_MENU             EVT_KEY_BREAK(KEY_MENU)
#define EVT_KEY_GENERAL_MENU           EVT_KEY_LONG(KEY_MENU)
#define EVT_KEY_TELEMETRY              EVT_KEY_LONG(KEY_PAGE)
#elif defined(NAVIGATION_XLITE)
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_LONG(KEY_ENTER)
#define EVT_KEY_PREVIOUS_VIEW          EVT_KEY_BREAK(KEY_UP)
#define EVT_KEY_NEXT_VIEW              EVT_KEY_BREAK(KEY_DOWN)
#define EVT_KEY_NEXT_PAGE              EVT_KEY_BREAK(KEY_RIGHT)
#define EVT_KEY_PREVIOUS_PAGE          EVT_KEY_BREAK(KEY_LEFT)
#define EVT_KEY_MODEL_MENU             EVT_KEY_LONG(KEY_RIGHT)
#define EVT_KEY_GENERAL_MENU           EVT_KEY_LONG(KEY_LEFT)
#define EVT_KEY_TELEMETRY              EVT_KEY_LONG(KEY_DOWN)
#define EVT_KEY_STATISTICS             EVT_KEY_LONG(KEY_UP)
#else
#if defined(NAVIGATION_9X)
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_BREAK(KEY_ENTER)
#define EVT_KEY_LAST_MENU              EVT_KEY_LONG(KEY_ENTER)
#else
#define EVT_KEY_CONTEXT_MENU           EVT_KEY_BREAK(KEY_MENU)
#define EVT_KEY_LAST_MENU              EVT_KEY_LONG(KEY_MENU)
#endif
#define EVT_KEY_PREVIOUS_VIEW          EVT_KEY_BREAK(KEY_UP)
#define EVT_KEY_NEXT_VIEW              EVT_KEY_BREAK(KEY_DOWN)
#define EVT_KEY_NEXT_PAGE              EVT_KEY_BREAK(KEY_RIGHT)
#define EVT_KEY_PREVIOUS_PAGE          EVT_KEY_BREAK(KEY_LEFT)
#define EVT_KEY_MODEL_MENU             EVT_KEY_LONG(KEY_RIGHT)
#define EVT_KEY_GENERAL_MENU           EVT_KEY_LONG(KEY_LEFT)
#define EVT_KEY_TELEMETRY              EVT_KEY_LONG(KEY_DOWN)
#define EVT_KEY_STATISTICS             EVT_KEY_LONG(KEY_UP)
#endif

void onMainViewMenu(const char * result)
{
  if (result == STR_RESET_TIMER1) {
    timerReset(0);
  }
  else if (result == STR_RESET_TIMER2) {
    timerReset(1);
  }
#if TIMERS > 2
  else if (result == STR_RESET_TIMER3) {
    timerReset(2);
  }
#endif
  else if (result == STR_VIEW_NOTES) {
    pushModelNotes();
  }
  else if (result == STR_RESET_SUBMENU) {
    POPUP_MENU_START(onMainViewMenu, 5, STR_RESET_FLIGHT, STR_RESET_TIMER1, STR_RESET_TIMER2, STR_RESET_TIMER3, STR_RESET_TELEMETRY);
  }
  else if (result == STR_RESET_TELEMETRY) {
    telemetryReset();
  }
  else if (result == STR_RESET_FLIGHT) {
    flightReset();
  }
  else if (result == STR_STATISTICS) {
    chainMenu(menuStatisticsView);
  }
  else if (result == STR_ABOUT_US) {
    chainMenu(menuAboutView);
  }
}

void drawSmallSwitch(coord_t x, coord_t y, int width, unsigned int index)
{
  if (SWITCH_EXISTS(index)) {
    int val = getValue(MIXSRC_FIRST_SWITCH + index);

    if (val >= 0) {
      lcdDrawSolidHorizontalLine(x, y, width);
      lcdDrawSolidHorizontalLine(x, y + 2, width);
      y += 4;
      if (val > 0) {
        lcdDrawSolidHorizontalLine(x, y, width);
        lcdDrawSolidHorizontalLine(x, y + 2, width);
        y += 4;
      }
    }

    lcdDrawChar(width == 5 ? x + 1 : x, y, 'A' + index, SMLSIZE);
    y += 7;

    if (val <= 0) {
      lcdDrawSolidHorizontalLine(x, y, width);
      lcdDrawSolidHorizontalLine(x, y + 2, width);
      if (val < 0) {
        lcdDrawSolidHorizontalLine(x, y + 4, width);
        lcdDrawSolidHorizontalLine(x, y + 6, width);
      }
    }
  }
}

void menuMainView(event_t event)
{
  uint8_t view = g_eeGeneral.view;
  uint8_t view_base = view & 0x0f;

  if (view_base != VIEW_INPUTS && view_base != VIEW_TIMER2 && view_base != VIEW_CHAN_MONITOR) {
    g_eeGeneral.view = view = VIEW_INPUTS;
    view_base = VIEW_INPUTS;
    storageDirty(EE_GENERAL);
  }
  else if (view_base == VIEW_INPUTS && view != VIEW_INPUTS) {
    g_eeGeneral.view = view = VIEW_INPUTS;
    storageDirty(EE_GENERAL);
  }
  else if (view_base == VIEW_TIMER2 && view != VIEW_TIMER2) {
    g_eeGeneral.view = view = VIEW_TIMER2;
    storageDirty(EE_GENERAL);
  }

  switch (event) {
    case EVT_ENTRY:
      killEvents(KEY_EXIT);
      killEvents(KEY_UP);
      killEvents(KEY_DOWN);
      k1ModeEdit = false;
      break;

      /* TODO if timer2 is OFF, it's possible to use this timer2 as in er9x...
      case EVT_KEY_BREAK(KEY_MENU):
        if (view_base == VIEW_TIMER2) {
          Timer2_running = !Timer2_running;
          AUDIO_KEY_PRESS();
        }
      break;
      */
    case EVT_KEY_NEXT_PAGE:
    case EVT_KEY_PREVIOUS_PAGE:
      if (view_base == VIEW_INPUTS) {
        if (k1ModeEdit) {
          const int8_t step = k1ModeScrollStep();
          k1ChangeMode(event == EVT_KEY_PREVIOUS_PAGE ? -step : step);
        }
        else {
          k1SyncModeCursor();
        }
      }
      else if (view_base == VIEW_CHAN_MONITOR) {
        g_eeGeneral.view = (g_eeGeneral.view + (4 * ALTERNATE_VIEW) + ((event == EVT_KEY_PREVIOUS_PAGE) ? -ALTERNATE_VIEW : ALTERNATE_VIEW)) % (4 * ALTERNATE_VIEW);
      }
      break;

    case EVT_KEY_BREAK(KEY_ENTER):
      if (view_base == VIEW_INPUTS) {
        if (!k1ModeEdit) {
          k1SyncModeCursor();
        }
        k1ModeEdit = !k1ModeEdit;
        killEvents(event);
      }
      break;

    case EVT_KEY_CONTEXT_MENU:
      killEvents(event);

      if (modelHasNotes()) {
        POPUP_MENU_ADD_ITEM(STR_VIEW_NOTES);
      }

      POPUP_MENU_START(onMainViewMenu, 3, STR_RESET_SUBMENU, STR_STATISTICS, STR_ABOUT_US);
      break;

#if defined(EVT_KEY_LAST_MENU)
    case EVT_KEY_LAST_MENU:
      pushMenu(lastPopMenu());
      killEvents(event);
      break;
#endif

    case EVT_KEY_MODEL_MENU:
#if defined(K1_DISABLE_MAIN_VIEW_MDL)
      // Keep short MDL disabled, but allow the long-press event to follow.
#else
      pushMenu(menuModelSelect);
      killEvents(event);
#endif
      break;

#if defined(K1_DISABLE_MAIN_VIEW_MDL)
    case EVT_KEY_LONG(KEY_MODEL):
      k1ModeEdit = false;
      pushMenu(menuK1MimicSetup);
      killEvents(event);
      break;
#endif

    case EVT_KEY_GENERAL_MENU:
      pushMenu(menuTabGeneral[0].menuFunc);
      killEvents(event);
      break;

#if defined(EVT_KEY_PREVIOUS_VIEW)
      // TODO try to split those 2 cases on 9X
    case EVT_KEY_PREVIOUS_VIEW:
      k1MoveMainView(false);
      break;

    case EVT_KEY_NEXT_VIEW:
      k1MoveMainView(true);
      break;
#else
    case EVT_KEY_NEXT_VIEW:
      k1MoveMainView(true);
      break;
#endif

#if defined(EVT_KEY_STATISTICS)
    case EVT_KEY_STATISTICS:
      chainMenu(menuStatisticsView);
      killEvents(event);
      break;
#endif

    case EVT_KEY_TELEMETRY:
      k1ModeEdit = false;
      chainMenu(menuViewTelemetry);
      killEvents(event);
      break;


    case EVT_KEY_FIRST(KEY_EXIT):
      if (k1ModeEdit) {
        k1ModeEdit = false;
        killEvents(event);
      }
#if defined(GVARS)
      if (gvarDisplayTimer > 0) {
        gvarDisplayTimer = 0;
      }
#endif
      break;
  }

  if (k1IsSeHeld()) {
    lcdClear();
    drawK1BootName();
    return;
  }

  switch (view_base) {
    case VIEW_CHAN_MONITOR:
      menuChannelsViewCommon(event);
      break;

    case VIEW_OUTPUTS_VALUES:
    case VIEW_OUTPUTS_BARS:
      // scroll bar
      lcdDrawHorizontalLine(38, 34, 54, DOTTED);
      lcdDrawSolidHorizontalLine(38 + (g_eeGeneral.view / ALTERNATE_VIEW) * 13, 34, 13, SOLID);
      for (uint8_t i = 0; i < 8; i++) {
        uint8_t x0, y0;
        uint8_t chan = 8 * (g_eeGeneral.view / ALTERNATE_VIEW) + i;
        int16_t val = channelOutputs[chan];

        if (view_base == VIEW_OUTPUTS_VALUES) {
          x0 = (i % 4 * 9 + 3) * FW / 2;
#if LCD_H >= 96
          y0 = i / 4 * FH * 2 + 50;
#else
          y0 = i / 4 * FH + 40;
#endif
          if (g_eeGeneral.ppmunit == PPM_US) {
            lcdDrawNumber(x0 + 4 * FW, y0, PPM_CH_CENTER(chan) + val / 2, RIGHT);
          } else if (g_eeGeneral.ppmunit == PPM_PERCENT_PREC1) {
            lcdDrawNumber(x0 + 4 * FW, y0, calcRESXto1000(val), RIGHT | PREC1);
          } else {
            lcdDrawNumber(x0+4*FW , y0, calcRESXto1000(val)/10, RIGHT); // G: Don't like the decimal part*
          }
        }
        else {
          constexpr coord_t WBAR2 = (50 / 2);
          x0 = i < 4 ? LCD_W / 4 + 2 : LCD_W * 3 / 4 - 2;
#if LCD_H >= 96
          y0 = 45 + (i % 4) * 10;
#else
          y0 = 38 + (i % 4) * 5;
#endif

          const uint16_t lim = (g_model.extendedLimits ? (512 * (long) LIMIT_EXT_PERCENT / 100) : 512) * 2;
          int8_t len = (abs(val) * WBAR2 + lim / 2) / lim;

          if (len > WBAR2)
            len = WBAR2; // prevent bars from going over the end - comment for debugging
          lcdDrawHorizontalLine(x0 - WBAR2, y0, WBAR2 * 2 + 1, DOTTED);
          lcdDrawSolidVerticalLine(x0, y0 - 2, 5);
          if (val > 0)
            x0 += 1;
          else
            x0 -= len;
          lcdDrawSolidHorizontalLine(x0, y0 + 1, len);
          lcdDrawSolidHorizontalLine(x0, y0 - 1, len);
        }
      }
      break;

    case VIEW_TIMER2:
      drawK1DocsQrPage();
      break;

    case VIEW_INPUTS:
      if (view == VIEW_INPUTS) {
        drawK1ModePanel();
      }
      else {
        // Logical Switches
        uint8_t index = 0;
        uint8_t y = LCD_H - 20;
        for (uint8_t line = 0; line < 2; line++) {
          for (uint8_t column = 0; column < MAX_LOGICAL_SWITCHES / 2; column++) {
            int8_t len = getSwitch(SWSRC_FIRST_LOGICAL_SWITCH + index) ? 10 : 1;
            uint8_t x = (16 + 3 * column);
            lcdDrawSolidVerticalLine(x - 1, y - len, len);
            lcdDrawSolidVerticalLine(x, y - len, len);
            index++;
          }
          y += 12;
        }
      }
      break;
  }

  if (view_base != VIEW_TIMER2 && view_base != VIEW_CHAN_MONITOR) {
    // Keep the product title independent from the per-radio startup serial.
    lcdDrawText(MODELNAME_X, MODELNAME_Y, "AI Sapiens", BOLD);

    drawK1BatteryStatus(77, 0, SMLSIZE);

    // K1 custom: trim buttons are used for e-stop, so hide native trim sliders.

    // And ! in case of unexpected shutdown
    if (isAsteriskDisplayed()) {
      lcdDrawChar(REBOOT_X, 1, '!', INVERS|BLINK);
    }
  }

#if defined(GVARS)
  if (gvarDisplayTimer > 0) {
    gvarDisplayTimer--;
    warningText = STR_GLOBAL_VAR;
    drawMessageBox(warningText);
    lcdDrawSizedText(16, 5 * FH, g_model.gvars[gvarLastChanged].name, LEN_GVAR_NAME, 0);
    lcdDrawText(16 + 6 * FW, 5 * FH, "[", BOLD);
    drawGVarValue(lcdLastRightPos, 5 * FH, gvarLastChanged, GVAR_VALUE(gvarLastChanged, getGVarFlightMode(mixerCurrentFlightMode, gvarLastChanged)),
                  LEFT | BOLD);
    if (g_model.gvars[gvarLastChanged].unit) {
      lcdDrawText(lcdLastRightPos, 5 * FH, "%", BOLD);
    }
    lcdDrawText(lcdLastRightPos, 5 * FH, "]", BOLD);
    warningText = nullptr;
  }
#endif

#if defined(DSM2)
  if (moduleState[0].mode == MODULE_MODE_BIND) {
    // Issue 98
    lcdDrawText(15 * FW, 0, "BIND", 0);
  }
#if defined(RTCLOCK)
  else if (view_base != VIEW_TIMER2 && view_base != VIEW_CHAN_MONITOR && view_base != VIEW_INPUTS) {
    drawRtcTime(CLOCK_X, CLOCK_Y, LEFT|TIMEBLINK);
  }
#endif
#else
#if defined(RTCLOCK)
  if (view_base != VIEW_TIMER2 && view_base != VIEW_CHAN_MONITOR && view_base != VIEW_INPUTS) {
    drawRtcTime(CLOCK_X, CLOCK_Y, LEFT|TIMEBLINK);
  }
#endif
#endif
}

#undef EVT_KEY_CONTEXT_MENU
#undef EVT_KEY_PREVIOUS_VIEW
#undef EVT_KEY_NEXT_VIEW
#undef EVT_KEY_NEXT_PAGE
#undef EVT_KEY_PREVIOUS_PAGE
#undef EVT_KEY_MODEL_MENU
#undef EVT_KEY_GENERAL_MENU
#undef EVT_KEY_LAST_MENU
#undef EVT_KEY_TELEMETRY
#undef EVT_KEY_STATISTICS
