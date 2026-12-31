set(FW ${CMAKE_CURRENT_LIST_DIR}/../..)

idf_component_register(
    SRCS
        main.c board_i2c.c display.c inputs.c leds.c link_uart.c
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
    INCLUDE_DIRS . ${FW}/proto ${FW}/app ${FW}/ui
    REQUIRES lvgl esp_lcd esp_driver_i2c esp_driver_uart esp_driver_pcnt esp_driver_rmt
             esp_driver_gpio esp_timer esp_psram freertos log
)
