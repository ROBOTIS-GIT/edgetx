/*
 * Copyright (C) 2026 ROBOTIS CO., LTD.
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Runs the Pocket USB driver and TinyUSB on the PC against a fake USB
 * peripheral, acting as the host. Run with run.sh.
 */
#include "stubs.h"
#include "tusb.h"
#include "device/dcd.h"
#include "hal/usb_driver.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

typedef std::vector<uint8_t> Bytes;

#define CHECK(x) \
  do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

// ---- fake peripheral ----

struct Endpoint {
  uint8_t* buffer;
  tu_fifo_t* fifo;
  uint16_t size;
  bool open, busy, stalled;
};
static Endpoint eps[16][2];
static std::function<void()> pending;
static bool connected, sofEnabled;
static int irqs;

static Endpoint& ep(uint8_t addr) { return eps[addr & 0x0f][addr >> 7]; }

extern "C" {
bool dcd_init(uint8_t, const tusb_rhport_init_t*)
{
  CHECK(fake.reset);  // dcd_deinit() leaves the real peripheral's clocks gated
  fake.reset = false;
  connected = true;
  return true;
}
bool dcd_deinit(uint8_t) { memset(eps, 0, sizeof(eps)); return true; }
void dcd_int_handler(uint8_t) { auto event = pending; pending = nullptr; if (event) event(); }
void dcd_int_enable(uint8_t) {}
void dcd_int_disable(uint8_t) {}
void dcd_set_address(uint8_t port, uint8_t) { dcd_edpt_xfer(port, 0x80, nullptr, 0, true); }
void dcd_remote_wakeup(uint8_t) {}
void dcd_connect(uint8_t) { connected = true; }
void dcd_disconnect(uint8_t) { connected = false; }
void dcd_sof_enable(uint8_t, bool en) { sofEnabled = en; }
bool dcd_edpt_open(uint8_t, tusb_desc_endpoint_t const* d) { ep(d->bEndpointAddress) = {nullptr, nullptr, 0, true, false, false}; return true; }
void dcd_edpt_close_all(uint8_t) { memset(&eps[1], 0, sizeof(eps) - sizeof(eps[0])); }
bool dcd_edpt_xfer(uint8_t, uint8_t addr, uint8_t* buf, uint16_t size, bool)
{
  CHECK(!ep(addr).busy);
  ep(addr).buffer = buf; ep(addr).fifo = nullptr; ep(addr).size = size; ep(addr).busy = true;
  return true;
}
bool dcd_edpt_xfer_fifo(uint8_t, uint8_t addr, tu_fifo_t* ff, uint16_t size, bool)
{
  CHECK(!ep(addr).busy);
  ep(addr).buffer = nullptr; ep(addr).fifo = ff; ep(addr).size = size; ep(addr).busy = true;
  return true;
}
bool dcd_edpt_iso_alloc(uint8_t, uint8_t, uint16_t) { return false; }
bool dcd_edpt_iso_activate(uint8_t, tusb_desc_endpoint_t const*) { return false; }
uint32_t tusb_time_millis_api() { return 0; }
void dcd_edpt_stall(uint8_t, uint8_t addr) { ep(addr).stalled = true; ep(addr).busy = false; }
void dcd_edpt_clear_stall(uint8_t, uint8_t addr) { ep(addr).stalled = false; }
}

static void interrupt(std::function<void()> event)
{
  pending = event;
  irqs++;
  OTG_FS_IRQHandler();
}

// ---- host ----

static Bytes in(uint8_t addr)
{
  Endpoint& e = ep(addr);
  CHECK(e.busy);
  Bytes data(e.size);
  if (e.fifo) CHECK(tu_fifo_read_n(e.fifo, data.data(), e.size) == e.size);
  else if (e.size) memcpy(data.data(), e.buffer, e.size);
  e.busy = false;
  interrupt([=] { dcd_event_xfer_complete(0, addr, data.size(), XFER_RESULT_SUCCESS, true); });
  return data;
}

static void out(uint8_t addr, const Bytes& data)
{
  Endpoint& e = ep(addr);
  CHECK(e.busy && data.size() <= e.size);
  if (e.fifo) tu_fifo_write_n(e.fifo, data.data(), data.size());
  else if (!data.empty()) memcpy(e.buffer, data.data(), data.size());
  e.busy = false;
  interrupt([=] { dcd_event_xfer_complete(0, addr, data.size(), XFER_RESULT_SUCCESS, true); });
}

static Bytes control(uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                     uint16_t length, const Bytes& data = {})
{
  const uint8_t setup[8] = {type, request, uint8_t(value), uint8_t(value >> 8),
                            uint8_t(index), uint8_t(index >> 8), uint8_t(length), uint8_t(length >> 8)};
  ep(0x80).stalled = ep(0).stalled = false;
  interrupt([&] { dcd_event_setup_received(0, setup, true); });
  Bytes reply;
  if ((type & 0x80) && length) {
    while (true) {
      CHECK(!ep(0x80).stalled);
      Bytes part = in(0x80);
      reply.insert(reply.end(), part.begin(), part.end());
      if (part.size() < 64 || reply.size() == length) break;
    }
    out(0, {});
  } else {
    if (length) out(0, data);
    CHECK(!ep(0x80).stalled);
    in(0x80);
  }
  return reply;
}

static Bytes descriptor(uint8_t type, uint8_t index, uint16_t length = 255, uint8_t recipient = 0x80)
{
  return control(recipient, 6, (type << 8) | index, type == 3 && index ? 0x0409 : 0, length);
}

static std::string text(uint8_t index)
{
  Bytes d = descriptor(3, index);
  CHECK(d.size() >= 2 && d[0] == d.size() && d[1] == 3);
  std::string s;
  for (size_t i = 2; i < d.size(); i += 2) s += char(d[i]);
  return s;
}

static void plugIn(int mode)
{
  setSelectedUsbMode(mode);
  usbStart();
  CHECK(usbStarted() && connected);
  interrupt([] { dcd_event_bus_reset(0, TUSB_SPEED_FULL, true); });
  control(0, 5, 7, 0, 0);
}
static void configure() { control(0, 9, 1, 0, 0); }

static void unplug()
{
  usbStop();
  CHECK(!usbStarted() && !connected);
}

// Interfaces and endpoints as "class/sub/protocol" and "address:type:size:interval".
static std::string layout(const Bytes& c)
{
  CHECK(c.size() >= 9 && c[2] + (c[3] << 8) == int(c.size()));
  char item[40];
  std::vector<std::string> list;
  std::string prefix;
  for (size_t i = 0; i < c.size(); i += c[i]) {
    CHECK(c[i]);
    if (c[i + 1] == 4) {
      snprintf(item, sizeof(item), "%d/%d", c[i + 5], c[i + 6]);
      prefix = item;
    } else if (c[i + 1] == 5) {
      snprintf(item, sizeof(item), " %02x:%d:%d", c[i + 2], c[i + 3], c[i + 4] + (c[i + 5] << 8));
      list.push_back(prefix + item);
    }
  }
  std::sort(list.begin(), list.end());
  std::string all;
  for (auto& s : list) all += s + ";";
  return all;
}

static Bytes checkIds(uint16_t vid, uint16_t pid, const char* product)
{
  Bytes d = descriptor(1, 0, 18);
  CHECK(d.size() == 18 && d[7] == 64 && d[17] == 1);
  CHECK((d[8] | d[9] << 8) == vid && (d[10] | d[11] << 8) == pid);
  CHECK(d[12] == 0x12 && d[13] == 0x02);
  CHECK(text(d[14]) == "OpenTX" && text(d[15]) == product && text(d[16]) == "00000000001B");
  Bytes c = descriptor(2, 0);
  CHECK((c[7] & 0xC0) == 0xC0 && c[8] == 50);  // self powered, 100 mA
  return c;
}

// ---- mass storage ----

static uint8_t scsi(Bytes command, Bytes* reply, const Bytes& data = {}, uint32_t length = 0)
{
  if (ep(0x01).stalled) control(0x02, 1, 0, 0x01, 0);  // after a failed write
  Bytes cbw = {'U', 'S', 'B', 'C', 1, 2, 3, 4};
  for (int i = 0; i < 4; i++) cbw.push_back(length >> (8 * i));
  cbw.push_back(reply ? 0x80 : 0);
  cbw.push_back(0);
  cbw.push_back(command.size());
  command.resize(16);
  cbw.insert(cbw.end(), command.begin(), command.end());
  out(0x01, cbw);
  for (size_t sent = 0; sent < data.size();) {
    size_t n = std::min<size_t>(ep(1).size, data.size() - sent);
    out(0x01, Bytes(data.begin() + sent, data.begin() + sent + n));
    sent += n;
  }
  uint32_t got = 0;
  while (true) {
    if (ep(0x81).stalled) control(0x02, 1, 0, 0x81, 0);
    Bytes part = in(0x81);
    if (part.size() == 13 && !memcmp(part.data(), "USBS", 4)) {
      CHECK(!memcmp(&part[4], "\1\2\3\4", 4));
      return part[12];
    }
    CHECK(reply);
    reply->insert(reply->end(), part.begin(), part.end());
    got += part.size();
    CHECK(got <= length);
  }
}

static Bytes rw(uint8_t op, uint32_t lba, uint16_t n)
{
  return {op, 0, uint8_t(lba >> 24), uint8_t(lba >> 16), uint8_t(lba >> 8), uint8_t(lba), 0,
          uint8_t(n >> 8), uint8_t(n), 0};
}

static void testStorage(const char* product)
{
  fake.initialized = 0;
  fake.present = true;
  plugIn(USB_MASS_STORAGE_MODE);
  Bytes c = checkIds(0x0483, 0x5720, product);
  CHECK(layout(c) == "8/6 01:2:64;8/6 81:2:64;");
  CHECK(text(c[6]) == "MSC Config" && text(c[17]) == "MSC Interface");
  // The SD driver was released when the radio closed its own file system.
  configure();
  CHECK(fake.initialized == 1);

  CHECK(control(0xA1, 0xFE, 0, 0, 1) == Bytes{0});  // one drive
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 0);
  Bytes r;
  CHECK(scsi({0x12, 0, 0, 0, 36, 0}, &r, {}, 36) == 0);
  CHECK(r.size() == 36 && r[1] == 0x80);
  CHECK(std::string(r.begin() + 8, r.end()) == "RM_TX   " "RMPocketRadio   " "1.00");
  r.clear();
  CHECK(scsi({0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0}, &r, {}, 8) == 0);
  CHECK((r == Bytes{0, 0, 0, 0xff, 0, 0, 2, 0}));  // 256 sectors of 512 bytes

  // Longer than any endpoint buffer, not starting at zero.
  Bytes data(40 * 512);
  for (size_t i = 0; i < data.size(); i++) data[i] = i * 7 + i / 512;
  CHECK(scsi(rw(0x2A, 100, 40), nullptr, data, data.size()) == 0);
  CHECK(!memcmp(&fake.disk[100 * 512], data.data(), data.size()));
  CHECK(fake.disk[100 * 512 - 1] == 0 && fake.disk[140 * 512] == 0);
  r.clear();
  CHECK(scsi(rw(0x28, 100, 40), &r, {}, data.size()) == 0);
  CHECK(r == data);

  fake.fail = true;
  CHECK(scsi(rw(0x2A, 1, 1), nullptr, Bytes(512), 512) == 1);
  fake.fail = false;
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 0);

  // "Eject" must stick, or the desktop mounts the card again.
  CHECK(scsi({0x1B, 0, 0, 0, 2, 0}, nullptr) == 0);
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 1);
  CHECK(scsi({0x1B, 0, 0, 0, 3, 0}, nullptr) == 0);
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 0);
  CHECK(scsi({0x1B, 0, 0, 0, 2, 0}, nullptr) == 0);
  unplug();
  plugIn(USB_MASS_STORAGE_MODE);
  configure();
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 0);
  fake.present = false;
  CHECK(scsi({0, 0, 0, 0, 0, 0}, nullptr) == 1);
  unplug();
}

#if !defined(BOOT)
static void testJoystick()
{
  plugIn(USB_JOYSTICK_MODE);
  usbJoystickUpdate();  // not configured yet
  Bytes c = checkIds(0x1209, 0x4F54, "Radiomaster Pocket Joystick");
  CHECK(layout(c) == "3/0 81:3:19;");
  CHECK(c[33] == 1 && c[25] == 101);  // 1 ms, report descriptor length
  configure();
  Bytes d = control(0x81, 6, 0x2200, 0, 101);
  CHECK(d.size() == 101 && !memcmp(d.data(), fake.reportDesc, 101));
  fake.report[17] = 0x34;  // CH11 wheel axis, low byte
  usbJoystickUpdate();
  fake.report[17] = 0;
  usbJoystickUpdate();  // previous report still in flight: dropped, as before
  Bytes report = in(0x81);
  CHECK(report.size() == 19 && report[17] == 0x34);
  usbJoystickRestart();
  CHECK(usbStarted() && connected);
  unplug();
}

static Bytes received;
static uint32_t baud;

static void testSerial()
{
  auto drv = UsbSerialPort.uart;
  drv->sendByte(nullptr, 'x');  // unplugged: ignored
  // main.cpp installs the callbacks before it starts USB
  drv->setReceiveCb(nullptr, [](uint8_t* p, uint32_t n) { received.insert(received.end(), p, p + n); });
  drv->setBaudrateCb(nullptr, [](uint32_t b) { baud = b; });
  plugIn(USB_SERIAL_MODE);
  Bytes c = checkIds(0x0483, 0x5740, "Radiomaster Pocket Serial Port");
  CHECK(layout(c) == "10/0 01:2:64;10/0 81:2:64;2/2 82:3:8;");
  configure();
  control(0x21, 0x20, 0, 0, 7, {0x00, 0x08, 0x07, 0x00, 0, 0, 8});
  CHECK(baud == 460800 && drv->getBaudrate(nullptr) == 460800);
  out(0x01, {'h', 'i'});
  CHECK((received == Bytes{'h', 'i'}));

  auto frame = [] { if (sofEnabled) interrupt([] { dcd_event_sof(0, 0, true); }); };
  const uint32_t space = usbSerialFreeSpace();
  CHECK(space >= 2047);
  // Bytes are collected for about 15 ms, not sent one packet each.
  drv->sendByte(nullptr, 'a');
  drv->sendByte(nullptr, 'b');
  CHECK(usbSerialFreeSpace() == space - 2);
  frame();
  CHECK(!ep(0x81).busy);
  for (int i = 0; i < 16; i++) frame();
  CHECK((in(0x81) == Bytes{'a', 'b'}));
  CHECK(usbSerialFreeSpace() == space);
  // Passthrough asks for every frame.
  usbSerialSetLowLatency(true);
  drv->sendByte(nullptr, 'c');
  frame();
  CHECK((in(0x81) == Bytes{'c'}));
  usbSerialSetLowLatency(false);

  const uint32_t hangups = usbSerialHangupCount(), breaks = usbSerialBreakCount();
  control(0x21, 0x22, 1, 0, 0);
  CHECK(usbSerialHangupCount() == hangups);
  control(0x21, 0x22, 0, 0, 0);
  CHECK(usbSerialHangupCount() == hangups + 1);
  control(0x21, 0x23, 0xffff, 0, 0);
  control(0x21, 0x23, 0, 0, 0);
  CHECK(usbSerialBreakCount() == breaks + 1);
  // A bus reset from the host keeps the port usable.
  interrupt([] { dcd_event_bus_reset(0, TUSB_SPEED_FULL, true); });
  control(0, 5, 7, 0, 0);
  configure();
  out(0x01, {'!'});
  CHECK(received.size() == 3);
  unplug();
}
#endif

int main()
{
  usbInit();
  CHECK(!usbStarted());
#if defined(BOOT)
  CHECK(getSelectedUsbMode() == USB_MASS_STORAGE_MODE);
  testStorage("Radiomaster Pocket Bootloader");
#else
  usbStart();  // no mode selected yet
  CHECK(!usbStarted());
  testStorage("Radiomaster Pocket Mass Storage");
  testJoystick();
  testSerial();
  testStorage("Radiomaster Pocket Mass Storage");
#endif
  printf("PASS %d USB interrupts\n", irqs);
}
