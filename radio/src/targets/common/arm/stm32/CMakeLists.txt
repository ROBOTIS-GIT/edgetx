set(LUA "NO" CACHE STRING "Lua scripts (YES/NO/NO_MODEL_SCRIPTS)")
set_property(CACHE LUA PROPERTY STRINGS YES NO NO_MODEL_SCRIPTS)
set(LUA_SCRIPT_LOAD_MODE "" CACHE STRING "Script loading mode and compilation flags [btTxcd] (see loadScript() API docs). Blank for default ('bt' on radio, 'T' on SIMU/DEBUG builds)")
option(LUA_COMPILER "Pre-compile and save Lua scripts" ON)
option(LUA_ALLOCATOR_TRACER "Trace Lua memory (de)allocations to debug port (also needs DEBUG=YES NANO=NO)" OFF)

option(USB_SERIAL "Enable USB serial (CDC)" OFF)

set(ARCH ARM)
add_definitions(-DSTM32 -DLUA_INPUTS -DVARIO)

set(LINKER_DIR ${RADIO_SRC_DIR}/boards/generic_stm32/linker)
add_link_options(-L${LINKER_DIR} -L${LINKER_DIR}/${TARGET_LINKER_DIR})

set(STM32_DRIVER_DIR targets/common/arm/stm32)
include_directories(${STM32_DRIVER_DIR})

if(NOT NATIVE_BUILD)
  
  # USB device stack: only the Pocket driver has been ported to TinyUSB
  if(NOT PCBREV STREQUAL POCKET)
    message(FATAL_ERROR "This branch supports USB on the RadioMaster Pocket only")
  endif()

  set(TINYUSB_DIR ${THIRDPARTY_DIR}/tinyusb/src)
  set(TINYUSB_SRC
    ${TINYUSB_DIR}/tusb.c
    ${TINYUSB_DIR}/common/tusb_fifo.c
    ${TINYUSB_DIR}/device/usbd.c
    ${TINYUSB_DIR}/class/cdc/cdc_device.c
    ${TINYUSB_DIR}/class/hid/hid_device.c
    ${TINYUSB_DIR}/class/msc/msc_device.c
    ${TINYUSB_DIR}/portable/synopsys/dwc2/dcd_dwc2.c
    ${TINYUSB_DIR}/portable/synopsys/dwc2/dwc2_common.c
    ${STM32_DRIVER_DIR}/usb_driver.cpp
  )

  # Bootloader: mass storage only, see tusb_config.h
  add_library(tinyusb_bl OBJECT EXCLUDE_FROM_ALL ${TINYUSB_SRC})
  target_compile_options(tinyusb_bl PRIVATE -DBOOT)
  target_include_directories(tinyusb_bl PRIVATE ${TINYUSB_DIR})
  set(BOOTLOADER_SRC ${BOOTLOADER_SRC} $<TARGET_OBJECTS:tinyusb_bl>)

  add_library(tinyusb_fw OBJECT EXCLUDE_FROM_ALL ${TINYUSB_SRC})
  if(DEBUG OR CLI OR USB_SERIAL)
    target_compile_options(tinyusb_fw PRIVATE -DUSB_SERIAL)
  endif()
  target_include_directories(tinyusb_fw PRIVATE ${TINYUSB_DIR})
  set(FIRMWARE_SRC ${FIRMWARE_SRC} $<TARGET_OBJECTS:tinyusb_fw>)

  # HAL/LL based driver library
  add_library(stm32_drivers OBJECT EXCLUDE_FROM_ALL
    ${STM32_DRIVER_DIR}/stm32_hal.cpp
    ${STM32_DRIVER_DIR}/timers_driver.cpp
    ${STM32_DRIVER_DIR}/diskio_spi.cpp
    ${STM32_DRIVER_DIR}/stm32_exti_driver.cpp
    ${STM32_DRIVER_DIR}/stm32_serial_driver.cpp
    ${STM32_DRIVER_DIR}/stm32_usart_driver.cpp
    ${STM32_DRIVER_DIR}/stm32_gpio_driver.cpp
    ${STM32_DRIVER_DIR}/stm32_timer.cpp
    ${STM32_DRIVER_DIR}/stm32_dma.cpp
    ${STM32_DRIVER_DIR}/stm32_gpio.cpp
    ${STM32_DRIVER_DIR}/stm32_adc.cpp
    ${STM32_DRIVER_DIR}/cpu_id.cpp
  )

  if(CPU_TYPE STREQUAL STM32F2)
    target_sources(stm32_drivers PUBLIC
      ${STM32_DRIVER_DIR}/stm32_spi.cpp
    )
  elseif(CPU_TYPE STREQUAL STM32F4)
    target_sources(stm32_drivers PUBLIC
      ${STM32_DRIVER_DIR}/stm32_spi.cpp
    )
  elseif(CPU_TYPE STREQUAL STM32H7 OR CPU_TYPE STREQUAL STM32H7RS)
    target_sources(stm32_drivers PUBLIC
      ${STM32_DRIVER_DIR}/stm32_spi_h7.cpp
    )
  endif()

  # HAL/LL drivers using TRACE
  add_library(stm32_drivers_w_dbg_fw OBJECT EXCLUDE_FROM_ALL
      ${STM32_DRIVER_DIR}/sdcard_spi.cpp
      ${STM32_DRIVER_DIR}/diskio_sdio.cpp
      ${STM32_DRIVER_DIR}/stm32_i2c_driver.cpp
  )
  add_library(stm32_drivers_w_dbg_bl OBJECT EXCLUDE_FROM_ALL
      ${STM32_DRIVER_DIR}/sdcard_spi.cpp
      ${STM32_DRIVER_DIR}/diskio_sdio.cpp
      ${STM32_DRIVER_DIR}/stm32_i2c_driver.cpp
  )

  set(FIRMWARE_SRC ${FIRMWARE_SRC} $<TARGET_OBJECTS:stm32_drivers>)
  set(FIRMWARE_SRC ${FIRMWARE_SRC} $<TARGET_OBJECTS:stm32_drivers_w_dbg_fw>)

  set(BOOTLOADER_SRC ${BOOTLOADER_SRC} $<TARGET_OBJECTS:stm32_drivers>)
  set(BOOTLOADER_SRC ${BOOTLOADER_SRC} $<TARGET_OBJECTS:stm32_drivers_w_dbg_bl>)
endif()

if(IMU)
  add_definitions(-DIMU)
  set(SRC ${SRC} gyro.cpp hal/imu.cpp)
endif()

if(AUX_SERIAL OR AUX2_SERIAL)
  # set(FIRMWARE_TARGET_SRC ${FIRMWARE_TARGET_SRC}
  #   ../common/arm/stm32/aux_serial_driver.cpp
  #   )
  if(AUX_SERIAL)
    add_definitions(-DAUX_SERIAL)
  endif()
  if(AUX2_SERIAL)
    add_definitions(-DAUX2_SERIAL)
  endif()
endif()

if(FLYSKY_GIMBAL)
  set(FIRMWARE_SRC ${FIRMWARE_SRC}
    targets/common/arm/stm32/flysky_gimbal_driver.cpp
  )
  add_definitions(-DFLYSKY_GIMBAL)
endif()

if(CSD203_SENSOR)
  set(FIRMWARE_SRC ${FIRMWARE_SRC}
  targets/common/arm/stm32/csd203_sensor.cpp
  )
  add_definitions(-DCSD203_SENSOR)
  message("-- Adding support for Current sensor")
endif()


if(DEBUG OR CLI OR USB_SERIAL)
  add_definitions(-DUSB_SERIAL)
  message("-- Adding support for USB serial")
endif()

set(FIRMWARE_SRC ${FIRMWARE_SRC} syscalls.c)

set(SRC ${SRC} io/bootloader_flash.cpp)

if(FIRMWARE_FORMAT_UF2)
  add_definitions(-DFIRMWARE_FORMAT_UF2)
  set(SRC ${SRC}
    io/uf2.cpp
    io/uf2_flash.cpp
  )
endif()
