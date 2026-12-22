/*
 * Copyright (C) EdgeTX
 * Modified by ROBOTIS for AI Sapiens K1 on 2026-12-21.
 * Author: Eunsung Kim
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

#include "edgetx.h"
#include "hal/adc_driver.h"
#include "hal/rotary_encoder.h"
#include "hal/switch_driver.h"

#include "switches.h"
#include "input_mapping.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "sdcard.h"

#define MODELNAME_X (2 * FW - 2)
#define MODELNAME_Y 0
#define REBOOT_X 2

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

  // EdgeTX 2.12 disables FatFs string functions. Parse bounded lines across
  // read boundaries and publish the table only after the entire file passes.
  size_t length = 0;
  auto finishLine = [&]() {
    line[length] = '\0';
    length = 0;
    char *trimmed = k1TrimModeField(line);
    if (*trimmed == '\0' || *trimmed == '#') {
      return true;
    }
    if (count >= K1_MODE_MAX_COUNT || !k1ParseModeLine(trimmed, k1SetupModes[count])) {
      return false;
    }
    count++;
    return true;
  };

  char chunk[128];
  while (ok) {
    UINT bytes = 0;
    if (f_read(&file, chunk, sizeof(chunk), &bytes) != FR_OK) {
      ok = false;
      break;
    }
    if (bytes == 0) {
      if (length != 0) ok = finishLine();
      break;
    }
    for (UINT i = 0; i < bytes && ok; ++i) {
      if (chunk[i] == '\n') ok = finishLine();
      else if (!chunk[i] || length >= sizeof(line) - 1) ok = false;
      else line[length++] = chunk[i];
    }
  }

  if (f_close(&file) != FR_OK || !ok || count < K1_MODE_MIN_COUNT) {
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

  // FatFs f_close also syncs the file. Do not replace the table on failure.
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

static void k1EnsureModesLoaded()
{
  if (k1ModesLoaded) {
    return;
  }

  k1LoadDefaultModes();
  k1LoadModesFromSd();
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
  if (!k1SaveSetupModesToSd()) {
    return false;
  }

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

static bool k1IsSeHeld()
{
  static const int8_t seIndex = switchGetIndexFromName("SE");

  return seIndex >= 0 && switchGetPosition(seIndex) == SWITCH_HW_DOWN;
}

static const char * k1CurrentModeName()
{
  static const int8_t scIndex = switchGetIndexFromName("SC");
  static const int8_t sbIndex = switchGetIndexFromName("SB");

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

void menuK1MainView(event_t event, bool showAsterisk)
{
  uint8_t view = g_eeGeneral.view;
  uint8_t view_base = view & 0x0f;

  if (view_base != VIEW_INPUTS && view_base != VIEW_TIMER2 && view_base != VIEW_CHAN_MONITOR) {
    view_base = VIEW_INPUTS;
  }
  if (view_base != VIEW_CHAN_MONITOR && view != view_base) {
    g_eeGeneral.view = view_base;
    storageDirty(EE_GENERAL);
  }

  switch (event) {
    case EVT_ENTRY:
      killEvents(KEY_EXIT);
      killEvents(KEY_UP);
      killEvents(KEY_DOWN);
      k1ModeEdit = false;
      break;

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
      if (modelHasNotes()) {
        POPUP_MENU_ADD_ITEM(STR_VIEW_NOTES);
      }

      POPUP_MENU_START(onMainViewMenu, 3, STR_RESET_SUBMENU, STR_STATISTICS, STR_ABOUT_US);
      break;

    case EVT_KEY_MODEL_MENU:
      break;
    case EVT_KEY_LONG(KEY_MODEL):
      k1ModeEdit = false;
      pushMenu(menuK1MimicSetup);
      killEvents(event);
      break;

    case EVT_KEY_GENERAL_MENU:
      pushMenu(menuTabGeneral[0].menuFunc);
      break;

    case EVT_KEY_PREVIOUS_VIEW:
    case EVT_KEY_NEXT_VIEW:
      k1MoveMainView(event == EVT_KEY_NEXT_VIEW);
      break;

    case EVT_KEY_TELEMETRY:
      k1ModeEdit = false;
      chainMenu(menuViewTelemetry);
      break;

    case EVT_KEY_FIRST(KEY_EXIT):
      if (k1ModeEdit) {
        k1ModeEdit = false;
        killEvents(event);
      }
      gvarDisplayTimer = 0;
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
    case VIEW_TIMER2:
      drawK1DocsQrPage();
      break;
    case VIEW_INPUTS:
      drawK1ModePanel();
      lcdDrawText(MODELNAME_X, MODELNAME_Y, "AI Sapiens", BOLD);
      drawK1BatteryStatus(77, 0, SMLSIZE);
      if (showAsterisk) {
        lcdDrawChar(REBOOT_X, 1, '!', INVERS | BLINK);
      }
      break;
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
#endif
}
