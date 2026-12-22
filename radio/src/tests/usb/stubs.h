/* Host replacements for the radio headers used by usb_driver.cpp. */
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

typedef unsigned char BYTE;
typedef unsigned long LBA_t, DWORD;
enum { RES_OK, RES_ERROR, GET_SECTOR_COUNT = 1, FF_MAX_SS = 512 };

struct Fake {
  uint8_t disk[256 * 512], report[19], reportDesc[101];
  bool present, fail;
  int initialized;
  bool reset;
};
inline Fake fake;

struct diskio_driver_t {
  int (*read)(BYTE, BYTE*, DWORD, unsigned);
  int (*write)(BYTE, const BYTE*, DWORD, unsigned);
  int (*ioctl)(BYTE, BYTE, void*);
};
inline const diskio_driver_t* storageGetDefaultDriver()
{
  static const diskio_driver_t drv = {
    [](BYTE, BYTE* b, DWORD s, unsigned n) -> int { memcpy(b, fake.disk + s * 512, n * 512); return fake.fail; },
    [](BYTE, const BYTE* b, DWORD s, unsigned n) -> int { if (!fake.fail) memcpy(fake.disk + s * 512, b, n * 512); return fake.fail; },
    [](BYTE, BYTE, void* p) -> int { *(DWORD*)p = 256; return RES_OK; }};
  return &drv;
}
inline bool storageIsPresent() { return fake.present; }
#define SD_CARD_PRESENT() storageIsPresent()
inline int disk_initialize(BYTE) { return fake.initialized++, 0; }

#define VERSION_MAJOR 2
#define VERSION_MINOR 12
#define DIM(a) (sizeof(a) / sizeof((a)[0]))
#define USB_GPIO_VBUS 0
enum { USB_GPIO_DM, USB_GPIO_DP, USB_GPIO_AF, GPIO_IN, GPIO_PIN_SPEED_LOW, GPIO_PIN_SPEED_VERY_HIGH, OTG_FS_IRQn, LL_APB2_GRP1_PERIPH_SYSCFG };
inline int gpio_read(int) { return 1; }
inline void gpio_init(int, int, int) {}
inline void gpio_init_af(int, int, int) {}
#define LL_APB2_GRP1_EnableClock(x)
#define __HAL_RCC_USB_OTG_FS_CLK_ENABLE()
#define __HAL_RCC_USB_OTG_FS_CLK_DISABLE()
#define __HAL_RCC_USB_OTG_FS_FORCE_RESET()
#define __HAL_RCC_USB_OTG_FS_RELEASE_RESET() fake.reset = true
#define NVIC_SetPriority(a, b)
#define NVIC_DisableIRQ(a)
#define NVIC_SetPendingIRQ(a) abort()
#define DEBUG_INTERRUPT(a)
#define __get_PRIMASK() 0u
#define __disable_irq()
#define __enable_irq()
inline void delay_ms(uint32_t) {}
inline void watchdogSuspend(uint32_t) {}

struct usbReport_t { uint8_t* ptr; uint8_t size; };
inline usbReport_t usbReportDesc() { return {fake.reportDesc, 101}; }
inline usbReport_t usbReport() { return {fake.report, 19}; }
inline uint8_t usbReportSize() { return 19; }
inline void setupUSBJoystick() { for (int i = 0; i < 101; i++) fake.reportDesc[i] = i; }

extern "C" void OTG_FS_IRQHandler();
