# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(xband_simulator)

target_sources(app PRIVATE
    src/main.c
    src/ble_band.c
    src/motor.c
    src/protocol.c
    src/status_led.c
)

