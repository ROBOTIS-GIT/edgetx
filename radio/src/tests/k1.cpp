/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * Modified by ROBOTIS for AI Sapiens K1 on 2026-12-21 and 2026-12-22.
 * SPDX-License-Identifier: GPL-2.0-only
 * Author: Eunsung Kim
 */

#include "gtests.h"

#if defined(K1_POCKET)
#include "curves.h"
#include "fw_version.h"
#include "k1.h"
#include "location.h"
#include "hal/switch_driver.h"
#include "lua/lua_states.h"
#include "lua/lua_api.h"
#include "storage/sdcard_yaml.h"
#include "telemetry/crossfire.h"
#include "usb_joystick.h"
#include "crc.h"
#include "simulcd.h"

#include <chrono>
#include <filesystem>
#include <fstream>

extern ::testing::AssertionResult __luaExecStr(const char *);
void guiMain(event_t);
void perMain();
uint8_t createCrossfireChannelsFrame(uint8_t, uint8_t *, int16_t *);

namespace {

void outwardTrims(bool down, unsigned ticks)
{
  simuSetTrim(0, down);
  simuSetTrim(7, down);
  while (ticks--) evalMixes(1);
}

class PocketK1 : public EdgeTxTest
{
 protected:
  MenuHandlerFunc savedMenu = menuHandlers[menuLevel];
  uint8_t savedScreen = selectedTelemView;
  const char *sd = getenv("K1_TEST_SD");

  void SetUp() override
  {
    EdgeTxTest::SetUp();
    // The main menu caches the mode table on first use.
    if (sd && *sd) simuFatfsSetPaths(sd, nullptr);
    k1Init();
  }

  void mainLoop()
  {
    // The real main menu would cache the scratch card's missing mode table.
    menuHandlers[menuLevel] = [](event_t) {};
    perMain();
  }

  // Writable SD root without a saved stop.
  std::filesystem::path scratchSd()
  {
    const auto root = std::filesystem::path(TESTS_BUILD_PATH) / "k1-stop-scratch";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "RADIO");
    simuFatfsSetPaths(root.string().c_str(), nullptr);
    return root;
  }

  void TearDown() override
  {
    menuHandlers[menuLevel] = savedMenu;
    selectedTelemView = savedScreen;
    for (const char *name : {"SB", "SC", "SE"}) {
      int idx = switchGetIndexFromName(name);
      if (idx >= 0) simuSetSwitch(idx, -1);
    }
    outwardTrims(false, 1);
    if (k1IsActive()) outwardTrims(true, 301);
    outwardTrims(false, 51);
    simuFatfsSetPaths(TESTS_PATH, nullptr);
  }
};

TEST_F(PocketK1, StopIsIndependentOfGV2)
{
  GVAR_VALUE(1, 0) = 100;
  evalMixes(1);
  EXPECT_FALSE(k1IsActive());
  EXPECT_FALSE(k1DrawOverlay());
  // Neutral: a rebooted radio must not ask the HAT to release a stop.
  EXPECT_EQ(0, channelOutputs[11]);
  EXPECT_EQ(0, ex_chans[11]);
  EXPECT_TRUE(__luaExecStr("assert(type(getK1EstopState) == 'function' and "
                           "getK1EstopState() == false)"));

  // A short hold must not accumulate across releases.
  outwardTrims(true, 49);
  outwardTrims(false, 1);
  outwardTrims(true, 50);
  EXPECT_FALSE(k1IsActive());
  evalMixes(0);
  EXPECT_FALSE(k1IsActive());
  evalMixes(1);
  EXPECT_TRUE(k1IsActive());
  EXPECT_TRUE(__luaExecStr("assert(getK1EstopState() == true)"));
  GVAR_VALUE(1, 0) = -100;
  outwardTrims(true, 350);
  EXPECT_TRUE(k1DrawOverlay());
  EXPECT_EQ(1000, channelOutputs[11]);
  EXPECT_EQ(1000, ex_chans[11]);
  outwardTrims(false, 1);
  outwardTrims(true, 300);
  EXPECT_TRUE(k1IsActive());
  evalMixes(1);
  EXPECT_FALSE(k1IsActive());
  EXPECT_EQ(-1000, channelOutputs[11]);
  outwardTrims(true, 100);
  EXPECT_FALSE(k1IsActive());
  outwardTrims(false, 51);
  EXPECT_FALSE(k1DrawOverlay());
}

TEST_F(PocketK1, StopSurvivesPowerCycle)
{
  const auto file = scratchSd() / "RADIO/k1-estop.txt";
  outwardTrims(true, 51);
  outwardTrims(false, 1);
  ASSERT_TRUE(k1IsActive());
  mainLoop();
  k1Init();
  EXPECT_TRUE(k1IsActive());
  evalMixes(1);
  EXPECT_EQ(1000, channelOutputs[11]);
  EXPECT_EQ(1000, ex_chans[11]);
  EXPECT_TRUE(k1DrawOverlay());
  EXPECT_TRUE(__luaExecStr("assert(getK1EstopState() == true)"));

  // An unchanged state must not wear the card.
  std::filesystem::remove(file);
  mainLoop();
  EXPECT_FALSE(std::filesystem::exists(file));

  outwardTrims(true, 301);
  outwardTrims(false, 1);
  EXPECT_EQ(-1000, channelOutputs[11]);
  mainLoop();
  k1Init();
  evalMixes(1);
  EXPECT_FALSE(k1IsActive());
  EXPECT_EQ(0, channelOutputs[11]);
}

TEST_F(PocketK1, UnreadableSavedStopBootsNeutral)
{
  const auto file = scratchSd() / "RADIO/k1-estop.txt";
  for (const char *text : {"", "0", "x", "\xff"}) {
    SCOPED_TRACE(text);
    std::ofstream(file, std::ios::binary) << text;
    k1Init();
    evalMixes(1);
    EXPECT_FALSE(k1IsActive());
    EXPECT_EQ(0, channelOutputs[11]);
  }
}

TEST_F(PocketK1, FailedSaveKeepsStoppingAndRetries)
{
  const auto radio = scratchSd() / "RADIO";
  std::filesystem::remove_all(radio);
  outwardTrims(true, 51);
  outwardTrims(false, 1);
  mainLoop();
  EXPECT_EQ(1000, channelOutputs[11]);
  std::filesystem::create_directories(radio);
  mainLoop();  // Too soon: a broken card must not stall every UI cycle.
  EXPECT_FALSE(std::filesystem::exists(radio / "k1-estop.txt"));
  g_tmr10ms += 100;
  mainLoop();
  k1Init();
  EXPECT_TRUE(k1IsActive());
}

TEST_F(PocketK1, CustomBuildIdentification)
{
  const char *branch = "custom branch of EdgeTX";
  const char *version = "v" VERSION " (ROBOTIS K1)";
  EXPECT_LE(4 + getTextWidth(branch, 0, SMLSIZE), LCD_W);
  EXPECT_LE(4 + getTextWidth(version, 0, SMLSIZE), LCD_W);
  lcdClear();
  menuAboutView(0);
  lcdRefresh();
  lcdClear();
  lcdDrawText(4, 18, branch, SMLSIZE);
  lcdDrawText(4, 25, version, SMLSIZE);
  // Two small-font lines, followed by the original build stamp at row 32.
  for (int y = 18; y < 32; ++y) {
    for (int x = 0; x < LCD_W; ++x) {
      const int i = (y / 8) * LCD_W + x;
      ASSERT_EQ(0, (displayBuf[i] ^ simuLcdBuf[i]) & (1 << (y % 8)));
    }
  }

  const char *label = "ROBOTIS K1 custom branch";
  ASSERT_NE(nullptr, strrchr(vers_stamp, '\036'));
  EXPECT_STREQ(label, strrchr(vers_stamp, '\036') + 1);
  EXPECT_LE(FW + getTextWidth(label, 0, SMLSIZE), LCD_W);
  EXPECT_NE(nullptr, strstr(vers_stamp, "K1BOOT: " K1_BOOT_NAME));
  EXPECT_NE(nullptr, strstr(vers_stamp, VERSION " (" GIT_STR ")"));
}

TEST_F(PocketK1, SwitchLabelsAndSerial)
{
  const int sb = switchGetIndexFromName("SB");
  const int sc = switchGetIndexFromName("SC");
  const int se = switchGetIndexFromName("SE");
  ASSERT_GE(sb, 0);
  ASSERT_GE(sc, 0);
  ASSERT_GE(se, 0);
  g_eeGeneral.view = VIEW_INPUTS;
  const char *labels[][3] = {
      {"Damping", "Damping", "Damping"},
      {"ReadyPose", "ReadyPose", "ReadyPose"},
      {"Locomotion", "-", "SelectedMode"}};
  for (int c = -1; c <= 1; ++c) {
    for (int b = -1; b <= 1; ++b) {
      SCOPED_TRACE(labels[c + 1][b + 1]);
      simuSetSwitch(sc, c);
      simuSetSwitch(sb, b);
      lcdClear();
      menuK1MainView(EVT_ENTRY, false);
      // Compare the two LCD pages covering the requested-state line.
      uint8_t actual[2 * LCD_W];
      memcpy(actual, displayBuf + 5 * LCD_W, sizeof(actual));
      lcdClear();
      lcdDrawText(2, 44, labels[c + 1][b + 1], 0);
      for (int x = 0; x < LCD_W; ++x) {
        EXPECT_EQ(actual[x], displayBuf[5 * LCD_W + x]);
        EXPECT_EQ(actual[LCD_W + x] & 0x0f, displayBuf[6 * LCD_W + x] & 0x0f);
      }
    }
  }
  simuSetSwitch(se, 1);
  menuK1MainView(0, false);
  lcdRefresh();
  lcdClear();
  lcdDrawText(LCD_W / 2, LCD_H / 2 - FH, "k1-" K1_BOOT_NAME, MIDSIZE | CENTERED);
  EXPECT_EQ(0, memcmp(displayBuf, simuLcdBuf, DISPLAY_BUFFER_SIZE));
}

TEST_F(PocketK1, TelemetryWithStaleGV2AndCachedScripts)
{
  if (!sd || !*sd) GTEST_SKIP() << "Set K1_TEST_SD to the K1 package sdcard directory";
  ASSERT_EQ(nullptr, readModelYaml("model00.yml", reinterpret_cast<uint8_t*>(&g_model),
                                   sizeof(g_model)));
  loadCurves();
  GVAR_VALUE(1, 0) = 100;
  namespace fs = std::filesystem;
  const fs::path root = fs::path(TESTS_BUILD_PATH) / "k1-lua-scratch";
  const auto scripts = root / "SCRIPTS/TELEMETRY";
  fs::create_directories(scripts);
  fs::create_directories(root / "RADIO");
  fs::copy_file(fs::path(sd) / "RADIO/k1-modes.txt", root / "RADIO/k1-modes.txt",
                fs::copy_options::overwrite_existing);
  for (auto name : {"ROBOT", "K1BATT", "K1LINK", "K1RF"}) {
    auto file = std::string(name) + ".lua";
    fs::copy_file(fs::path(sd) / "SCRIPTS/TELEMETRY" / file, scripts / file,
                  fs::copy_options::overwrite_existing);
    fs::remove(scripts / (file + "c"));
  }
  simuFatfsSetPaths(root.string().c_str(), nullptr);
  menuHandlers[menuLevel] = menuViewTelemetry;
  luaInitMainState();
  for (int pass = 0; pass < 3; ++pass) {
    SCOPED_TRACE(pass);
#if defined(LUA_COMPILER)
    // The simulator prefers source. Explicitly exercise the radio's "bt"
    // path, including an incompatible cached ROBOT before K1BATT.
    if (pass == 2) {
      std::fstream cache(scripts / "ROBOT.luac",
                         std::ios::in | std::ios::out | std::ios::binary);
      ASSERT_TRUE(cache.seekp(4).put(0));
    }
    if (pass > 0) {
      // Simulated FAT timestamps may round down to the preceding two seconds.
      fs::last_write_time(scripts / "ROBOT.luac",
                          fs::last_write_time(scripts / "ROBOT.lua") + std::chrono::seconds(6));
      int base = lua_gettop(lsScripts);
      lua_pushinteger(lsScripts, 42);
      ASSERT_EQ(SCRIPT_OK, luaLoadScriptFileToState(
          lsScripts, "/SCRIPTS/TELEMETRY/ROBOT.lua", "bt"));
      ASSERT_EQ(base + 2, lua_gettop(lsScripts));
      EXPECT_EQ(42, lua_tointeger(lsScripts, -2));
      EXPECT_TRUE(lua_isfunction(lsScripts, -1));
      lua_settop(lsScripts, base);
      std::ifstream cache(scripts / "ROBOT.luac", std::ios::binary);
      ASSERT_TRUE(cache.seekg(4));
      EXPECT_GT(cache.get(), 0);
    }
#endif
    LUA_LOAD_MODEL_SCRIPTS();
    for (int tick = 0; tick < 100 && luaState != INTERPRETER_RUNNING; ++tick)
      luaTask(false);
    ASSERT_EQ(INTERPRETER_RUNNING, luaState);
    ASSERT_EQ(4, luaScriptsCount);
    for (int screen = 0; screen < 4; ++screen) {
      SCOPED_TRACE(screen);
      selectedTelemView = screen;
      ASSERT_EQ(SCRIPT_OK, scriptInternalData[screen].state);
      ASSERT_TRUE(isTelemetryScriptAvailable());
      EXPECT_FALSE(k1DrawOverlay());
      EXPECT_TRUE(luaTask(true));
      outwardTrims(true, 51);
      outwardTrims(false, 1);
      luaTask(false);
      EXPECT_TRUE(luaTask(true));
      guiMain(0);
      lcdClear();
      ASSERT_TRUE(k1DrawOverlay());
      EXPECT_EQ(0, memcmp(displayBuf, simuLcdBuf, DISPLAY_BUFFER_SIZE));
      EXPECT_EQ(1000, channelOutputs[11]);
      outwardTrims(true, 301);
      outwardTrims(false, 51);
      luaTask(false);
      EXPECT_TRUE(luaTask(true));
      EXPECT_FALSE(k1DrawOverlay());
      EXPECT_EQ(-1000, channelOutputs[11]);
      EXPECT_EQ(100, GVAR_VALUE(1, 0));
      ASSERT_EQ(SCRIPT_OK, scriptInternalData[screen].state);
    }
  }
  luaInit();
}

TEST_F(PocketK1, PackageModelAndAllSelectors)
{
  if (!sd || !*sd) GTEST_SKIP() << "Set K1_TEST_SD to the K1 package sdcard directory";
  ASSERT_EQ(nullptr, readModelYaml("model00.yml", reinterpret_cast<uint8_t*>(&g_model),
                                   sizeof(g_model)));
  loadCurves();  // Normally called by postModelLoad before the first mix.
  ASSERT_TRUE(usbJoystickExtMode());
  ASSERT_EQ(USBJOYS_CH_AXIS, g_model.usbJoystickCh[10].mode);
  ASSERT_EQ(USBJOYS_AXIS_WHEEL, g_model.usbJoystickCh[10].param);
  setupUSBJoystick();
  ASSERT_EQ(MODULE_TYPE_CROSSFIRE, g_model.moduleData[INTERNAL_MODULE].type);

  // A trace in the build directory lets the ELRS/HAT decoder replay real frames.
  std::ofstream frames(TESTS_BUILD_PATH "/k1-crsf.bin", std::ios::binary);
  ASSERT_TRUE(frames);
  g_eeGeneral.view = VIEW_INPUTS;
  GVAR_VALUE(0, 0) = -100;
  GVAR_VALUE(1, 0) = 100;
  menuK1MainView(EVT_ENTRY, false);
  menuK1MainView(EVT_KEY_BREAK(KEY_ENTER), false);
  // Boot, stopped, released.
  for (int ch12 : {0, 1000, -1000}) {
    if (ch12) {
      GVAR_VALUE(1, 0) = -ch12 / 10;
      outwardTrims(true, ch12 > 0 ? 51 : 301);
      outwardTrims(false, 1);
    }
    for (int slot = 0; slot < 200; ++slot) {
      SCOPED_TRACE(slot);
      ASSERT_EQ(slot - 100, GVAR_VALUE(0, 0));
      evalMixes(1);
      EXPECT_EQ(ch12, channelOutputs[11]);
      EXPECT_NEAR((slot - 100) * 10.24, channelOutputs[10], 1);
      auto hid = usbReport();
      ASSERT_GE(hid.size, 18);
      EXPECT_EQ(channelOutputs[10] + 1024, hid.ptr[16] | (hid.ptr[17] << 8));
      uint8_t frame[CROSSFIRE_FRAME_MAXLEN] = {};
      auto size = createCrossfireChannelsFrame(INTERNAL_MODULE, frame, channelOutputs);
      ASSERT_EQ(27, size);
      EXPECT_EQ(0x02, frame[25]);
      EXPECT_EQ(crc8(frame + 2, 24), frame[26]);
      frames.write(reinterpret_cast<char *>(frame), size);
      menuK1MainView(EVT_KEY_NEXT_PAGE, false);
    }
    EXPECT_EQ(-100, GVAR_VALUE(0, 0));
  }
  ASSERT_TRUE(frames);
  menuK1MainView(EVT_KEY_BREAK(KEY_ENTER), false);
}

}  // namespace
#endif
