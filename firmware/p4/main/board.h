/* CrowPanel Advanced 5" ESP32-P4 (DHE04005D) pin map + DeskCC prototype wiring.
 * Board pins from Elecrow's schematic/driver guide; prototype wiring in docs/wiring.md. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

/* ---- on-board ---- */
#define PIN_I2C_SDA        45      /* I2C0: GT911, STC8 (0x2F), J13 expansion */
#define PIN_I2C_SCL        46
#define PIN_TP_RST         36
#define PIN_TP_INT         42
#define STC8_ADDR          0x2F
#define STC8_REG_GET_GPIO  0x10
#define STC8_REG_SET_PWM   0x20
#define STC8_PWM_LCD_BL    0
#define STC8_IN_SW_SPI_UART 0      /* SW1 position: socket pins IO47/48 on the SPI side vs UART */

/* ---- prototype wiring (docs/wiring.md) ---- */
#define PIN_ENC_L_A        26      /* J9-2 */
#define PIN_ENC_L_B        29      /* J11-5 */
#define PIN_ENC_R_A        30      /* J11-6 */
#define PIN_ENC_R_B        47      /* J9-3 */
#define PIN_LED_DATA       48      /* J9-4, both 12-LED rings chained (left first) */
#define ENC_EDGES_PER_DETENT 4     /* EC11 20/20: one full quadrature cycle per click */
#define ENC_L_REVERSE      0       /* flip if a knob counts the wrong way */
#define ENC_R_REVERSE      0

/* PCF8574 bits (button to GND, active low) */
#define PCF_BIT_KNOB_L     0
#define PCF_BIT_KNOB_R     1
#define PCF_BIT_KEY1       2
#define PCF_BIT_KEY2       3
#define PCF_BIT_KEY3       4

#define LED_PER_RING       12
#define LED_MAX_BRIGHT     48      /* of 255: keeps the rings at ~0.3 A worst case */

/* Display/touch orientation tweaks (set after first power-on if needed) */
#define LCD_SWAP_BYTES     0
#define TOUCH_SWAP_XY      0
#define TOUCH_MIRROR_X     0
#define TOUCH_MIRROR_Y     0

/* ---- shared I2C bus (board_i2c.c) ---- */
esp_err_t board_i2c_init(void);
i2c_master_bus_handle_t board_i2c_bus(void);
i2c_master_dev_handle_t board_i2c_add(uint8_t addr);
bool board_i2c_probe(uint8_t addr);
esp_err_t stc8_set_backlight(uint8_t percent);
bool stc8_socket_is_spi(void);

/* ---- modules ---- */
esp_err_t display_init(void);          /* RGB panel + LVGL display + GT911 touch; call after lv_init() */
esp_err_t inputs_init(void);           /* encoders (PCNT) + PCF8574 buttons */
void inputs_poll(void);                /* every ~5-10 ms from the LVGL task: feeds dcc_app_* */
bool inputs_have_buttons(void);
esp_err_t leds_init(void);
void leds_update(uint32_t now_ms);     /* from the LVGL task, reads the model */
esp_err_t link_init(void);
void link_poll(void);                  /* drains received bytes into dcc_app_rx */
void link_send(const uint8_t *data, size_t len);
