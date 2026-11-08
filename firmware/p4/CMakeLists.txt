# DeskCC firmware for the Elecrow CrowPanel Advanced 5" ESP32-P4 (ESP-IDF >= 5.5).
cmake_minimum_required(VERSION 3.16)

set(FW_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
if(NOT EXISTS ${FW_ROOT}/third_party/lvgl/lvgl.h)
  message(FATAL_ERROR "LVGL missing. Run: git clone --depth 1 --branch v9.2.2 https://github.com/lvgl/lvgl.git firmware/third_party/lvgl")
endif()

# LVGL (v9.2.2, shared with the simulator) is used as an ESP-IDF component straight from third_party.
set(EXTRA_COMPONENT_DIRS ${FW_ROOT}/third_party/lvgl)
# Only build what we use (faster builds, no Wi-Fi/BT stacks).
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# lv_conf.h for every component that includes lvgl.h
idf_build_set_property(COMPILE_OPTIONS "-I${CMAKE_CURRENT_LIST_DIR}/lvconf" APPEND)
project(deskcc)
