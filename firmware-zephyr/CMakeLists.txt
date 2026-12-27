# Copyright (c) 2026 COBALT Technologies
# SPDX-License-Identifier: Apache-2.0
#
# The Voice Band on Zephyr: a wristband without a screen, one button, one RGB
# LED, on a Seeed XIAO nRF52840 Sense, speaking Cobalt Link as the CB-91AI does.

cmake_minimum_required(VERSION 3.20.0)

list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/lib)

# The Firmware Revision of the Device Information Service takes the version of
# the VERSION file: one place to change it
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/VERSION app_version_file)
string(REGEX MATCH "VERSION_MAJOR = ([0-9]+)" _ "${app_version_file}")
set(app_version_major ${CMAKE_MATCH_1})
string(REGEX MATCH "VERSION_MINOR = ([0-9]+)" _ "${app_version_file}")
set(app_version_minor ${CMAKE_MATCH_1})
string(REGEX MATCH "PATCHLEVEL = ([0-9]+)" _ "${app_version_file}")
set(app_version_patch ${CMAKE_MATCH_1})
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/version.conf
     "CONFIG_BT_DIS_FW_REV_STR=\"${app_version_major}.${app_version_minor}.${app_version_patch}\"\n")
list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_BINARY_DIR}/version.conf)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(voice_band LANGUAGES C)

target_sources(app PRIVATE
  src/main.c src/band.c src/battery.c src/button.c src/events.c src/led.c src/light.c
  src/link.c src/lipo.c src/pairing.c src/radio.c src/session.c
  src/recorder.c src/take.c src/clicks.c src/notes.c src/store.c src/tlog.c
  src/recall.c src/daily.c src/stuck.c src/counts.c src/counters.c)
