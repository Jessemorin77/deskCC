/* DeskCC firmware entry for the CrowPanel Advanced 5" ESP32-P4.
 * One task owns LVGL, the app layer, inputs and the PC link (the portable code is single-threaded,
 * exactly like the simulator's main loop). */
#include "board.h"
#include "dcc_app.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "main";

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void ui_task(void *arg)
{
    (void)arg;
    lv_init();
    lv_tick_set_cb(now_ms);

    if (board_i2c_init() != ESP_OK) ESP_LOGE(TAG, "I2C init failed");
    stc8_set_backlight(0);                        /* dark until the first frame is drawn */
    if (display_init() != ESP_OK) { ESP_LOGE(TAG, "display init failed"); vTaskDelete(NULL); }
    if (!stc8_socket_is_spi()) ESP_LOGW(TAG, "SW1 may be on UART: IO47/48 won't reach the J9 socket");
    if (inputs_init() != ESP_OK) ESP_LOGE(TAG, "inputs init failed");
    if (leds_init() != ESP_OK) ESP_LOGE(TAG, "LED init failed");
    if (link_init() != ESP_OK) ESP_LOGE(TAG, "link init failed");

    static const dcc_app_port_t port = {
        .send = link_send,
        .now_ms = now_ms,
        .fw_version = "0.1.0",
        .hw_name = "crowpanel-p4-5",
        .fallback_input = NULL, /* HID media keys arrive with the native-USB link */
    };
    dcc_app_init(&port);

    lv_timer_handler();                           /* render the first frame, then light up */
    stc8_set_backlight(80);

    uint32_t last_led = 0;
    for (;;) {
        link_poll();
        inputs_poll();
        dcc_app_tick();
        uint32_t wait = lv_timer_handler();
        uint32_t t = now_ms();
        if (t - last_led >= 33) { leds_update(t); last_led = t; }
        vTaskDelay(pdMS_TO_TICKS(wait < 5 ? wait + 1 : 5));
    }
}

void app_main(void)
{
    xTaskCreatePinnedToCore(ui_task, "ui", 16 * 1024, NULL, 5, NULL, 1);
}
