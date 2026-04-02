# Copyright (c) 2019 STMicroelectronics
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

# Default shields configuration if not provided by build system
if(NOT DEFINED SHIELD)
    set(SHIELD adafruit_2_8_tft_touch_v2 x_nucleo_iks01a3)
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(connected_watch)

target_include_directories(app PRIVATE src)

target_sources(app PRIVATE
    src/app/main.c
    src/ble/ble_codec.c
    src/ble/ble_policy.c
    src/ble/ble_service.c
    src/control/checkpoint_policy.c
    src/control/controller.c
    src/control/controller_policy.c
    src/control/controller_runtime_policy.c
    src/control/display_thread.c
    src/input/buttons.c
    src/input/input_touch_router.c
    src/input/input_tsc2007.c
    src/input/touch_nav_grid.c
    src/input/touch_route_policy.c
    src/peripherals/backlight.c
    src/sensors/pedometer.c
    src/sensors/sensors.c
    src/storage/storage.c
    src/storage/storage_migration.c
    src/storage/storage_policy.c
    src/time/rtc_time.c
    src/time/step_persist.c
    src/time/time_restore_policy.c
    src/time/time_utils.c
    src/ui/ui.c
    src/ui/ui_presenters.c
    src/ui/ui_status.c
)
