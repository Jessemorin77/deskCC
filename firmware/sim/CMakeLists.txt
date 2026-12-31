cmake_minimum_required(VERSION 3.16)
project(deskcc_sim C)

set(CMAKE_C_STANDARD 11)
set(FW ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(LVGL_DIR ${FW}/third_party/lvgl CACHE PATH "LVGL v9.2 source")
if(NOT EXISTS ${LVGL_DIR}/lvgl.h)
  message(FATAL_ERROR "LVGL not found. Run: git clone --depth 1 --branch v9.2.2 https://github.com/lvgl/lvgl.git firmware/third_party/lvgl")
endif()

if(WIN32)
  # Windows (MinGW): point SDL2_DIR at SDL2-x.y.z/x86_64-w64-mingw32 from the SDL2 "devel mingw" release
  set(SDL2_INCLUDE_DIRS ${SDL2_DIR}/include)
  set(SDL2_LIBRARIES ${SDL2_DIR}/lib/libSDL2.dll.a)
  set(EXTRA_LIBS ws2_32)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED sdl2)
  set(EXTRA_LIBS m)
endif()

# LVGL as a static library using our lv_conf.h
set(LV_CONF_INCLUDE_SIMPLE ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)
add_subdirectory(${LVGL_DIR} lvgl EXCLUDE_FROM_ALL)
target_include_directories(lvgl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${SDL2_INCLUDE_DIRS})
target_link_libraries(lvgl PUBLIC ${SDL2_LIBRARIES})

add_executable(deskcc-sim
  main.c
  ${FW}/proto/dcc_proto.c
  ${FW}/app/dcc_model.c
  ${FW}/app/dcc_app.c
  ${FW}/ui/dcc_ui.c
  ${FW}/ui/dcc_ui_tabs.c ${FW}/ui/dcc_ui_deck.c
  ${FW}/ui/dcc_ui_boot.c
  ${FW}/ui/dcc_hud_12.c
  ${FW}/ui/dcc_hud_16.c
  ${FW}/ui/dcc_hud_20.c
  ${FW}/ui/dcc_hud_28.c
  ${FW}/ui/dcc_hud_46.c
  ${FW}/ui/dcc_hud_104.c
  ${FW}/ui/dcc_font_clock.c
  ${FW}/ui/dcc_font_title.c
)
target_include_directories(deskcc-sim PRIVATE ${FW}/proto ${FW}/app ${FW}/ui ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(deskcc-sim PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(deskcc-sim PRIVATE lvgl ${SDL2_LIBRARIES} ${EXTRA_LIBS})
if(WIN32)
  target_link_options(deskcc-sim PRIVATE -static-libgcc -static)
endif()

# UI/app checks with a fake clock and a fake PC: cmake --build . --target ui-test && ./ui-test
add_executable(ui-test EXCLUDE_FROM_ALL
  test_ui.c ${FW}/proto/dcc_proto.c ${FW}/app/dcc_model.c ${FW}/app/dcc_app.c ${FW}/ui/dcc_ui.c ${FW}/ui/dcc_ui_tabs.c ${FW}/ui/dcc_ui_deck.c
  ${FW}/ui/dcc_hud_12.c ${FW}/ui/dcc_hud_16.c ${FW}/ui/dcc_hud_20.c ${FW}/ui/dcc_hud_28.c ${FW}/ui/dcc_hud_46.c
  ${FW}/ui/dcc_hud_104.c ${FW}/ui/dcc_font_clock.c ${FW}/ui/dcc_font_title.c
)
target_compile_definitions(ui-test PRIVATE DCC_NO_BOOT_ANIM)
target_include_directories(ui-test PRIVATE ${FW}/proto ${FW}/app ${FW}/ui ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(ui-test PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(ui-test PRIVATE lvgl ${SDL2_LIBRARIES} ${EXTRA_LIBS})
