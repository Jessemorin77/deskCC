/* 5" 800x480 RGB565 panel (timings/pins from Elecrow's Lesson07) + LVGL direct-mode double
 * framebuffer (pattern from ESP-IDF's rgb_panel example) + a minimal GT911 touch driver. */
#include "board.h"
#include "dcc_app.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "disp";
#define H_RES 800
#define V_RES 480

static esp_lcd_panel_handle_t s_panel;
static TaskHandle_t s_lvgl_task;
static i2c_master_dev_handle_t s_tp;

/* ---------------- panel ---------------- */
static bool IRAM_ATTR on_fb_complete(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *ed, void *ctx)
{
    (void)panel; (void)ed; (void)ctx;
    BaseType_t yield = pdFALSE;
    if (s_lvgl_task) vTaskNotifyGiveFromISR(s_lvgl_task, &yield);
    return yield == pdTRUE;
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    (void)area;
    if (!lv_display_flush_is_last(disp)) { lv_display_flush_ready(disp); return; }
#if LCD_SWAP_BYTES
    lv_draw_sw_rgb565_swap(px, H_RES * V_RES);
#endif
    ulTaskNotifyTake(pdTRUE, 0); /* drop a stale completion */
    esp_lcd_panel_draw_bitmap(s_panel, 0, 0, H_RES, V_RES, px); /* switches to this frame buffer */
}

static void flush_wait_cb(lv_display_t *disp)
{
    if (lv_display_flush_is_last(disp)) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    lv_display_flush_ready(disp);
}

static esp_err_t panel_init(void)
{
    esp_lcd_rgb_panel_config_t pc = {
        .data_width = 16,
        .bits_per_pixel = 16,
        .dma_burst_size = 64,
        .num_fbs = 2,
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .disp_gpio_num = -1,
        .pclk_gpio_num = 3,
        .vsync_gpio_num = 41,
        .hsync_gpio_num = 40,
        .de_gpio_num = 2,
        .data_gpio_nums = {8, 7, 6, 5, 4, 14, 13, 12, 11, 10, 9, 19, 18, 17, 16, 15},
        .timings = {
            .pclk_hz = 18 * 1000 * 1000,
            .h_res = H_RES, .v_res = V_RES,
            .hsync_pulse_width = 4, .hsync_back_porch = 8, .hsync_front_porch = 8,
            .vsync_pulse_width = 4, .vsync_back_porch = 16, .vsync_front_porch = 16,
            .flags = { .pclk_active_neg = true, .pclk_idle_high = true },
        },
        .flags.fb_in_psram = true,
    };
    esp_err_t err = esp_lcd_new_rgb_panel(&pc, &s_panel);
    if (err != ESP_OK) return err;
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    return ESP_OK;
}

/* ---------------- GT911 ---------------- */
static esp_err_t tp_read(uint16_t reg, uint8_t *buf, size_t n)
{
    uint8_t r[2] = {reg >> 8, reg & 0xFF};
    return i2c_master_transmit_receive(s_tp, r, 2, buf, n, 50);
}

static esp_err_t tp_write8(uint16_t reg, uint8_t v)
{
    uint8_t b[3] = {reg >> 8, reg & 0xFF, v};
    return i2c_master_transmit(s_tp, b, 3, 50);
}

static void tp_init(void)
{
    /* Reset with INT low -> address 0x5D */
    gpio_config_t io = { .pin_bit_mask = (1ULL << PIN_TP_RST) | (1ULL << PIN_TP_INT), .mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(PIN_TP_INT, 0);
    gpio_set_level(PIN_TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(5));
    gpio_set_direction(PIN_TP_INT, GPIO_MODE_INPUT);
    vTaskDelay(pdMS_TO_TICKS(60));

    uint8_t addr = board_i2c_probe(0x5D) ? 0x5D : (board_i2c_probe(0x14) ? 0x14 : 0);
    if (!addr) { ESP_LOGE(TAG, "GT911 not found"); return; }
    s_tp = board_i2c_add(addr);
    uint8_t id[4] = {0};
    if (s_tp && tp_read(0x8140, id, 3) == ESP_OK) ESP_LOGW(TAG, "GT911 @0x%02x id %.3s", addr, (char *)id);
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    static int16_t last_x, last_y;
    data->state = LV_INDEV_STATE_RELEASED;
    data->point.x = last_x; data->point.y = last_y;
    if (!s_tp) return;
    uint8_t st = 0;
    if (tp_read(0x814E, &st, 1) != ESP_OK || !(st & 0x80)) return;
    uint8_t n = st & 0x0F, p[4];
    if (n > 0 && tp_read(0x8150, p, 4) == ESP_OK) {
        int x = p[0] | (p[1] << 8), y = p[2] | (p[3] << 8);
#if TOUCH_SWAP_XY
        int t = x; x = y; y = t;
#endif
#if TOUCH_MIRROR_X
        x = H_RES - 1 - x;
#endif
#if TOUCH_MIRROR_Y
        y = V_RES - 1 - y;
#endif
        last_x = (int16_t)x; last_y = (int16_t)y;
        data->point.x = last_x; data->point.y = last_y;
        data->state = LV_INDEV_STATE_PRESSED;
    }
    tp_write8(0x814E, 0);
    if (n > 0) dcc_app_activity();
}

esp_err_t display_init(void)
{
    s_lvgl_task = xTaskGetCurrentTaskHandle(); /* called from the LVGL task */
    esp_err_t err = panel_init();
    if (err != ESP_OK) { ESP_LOGE(TAG, "panel: %s", esp_err_to_name(err)); return err; }

    lv_display_t *d = lv_display_create(H_RES, V_RES);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    void *fb0 = NULL, *fb1 = NULL;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(s_panel, 2, &fb0, &fb1));
    lv_display_set_buffers(d, fb0, fb1, H_RES * V_RES * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, flush_cb);
    lv_display_set_flush_wait_cb(d, flush_wait_cb);
    esp_lcd_rgb_panel_event_callbacks_t cbs = { .on_frame_buf_complete = on_fb_complete };
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(s_panel, &cbs, d));

    tp_init();
    lv_indev_t *t = lv_indev_create();
    lv_indev_set_type(t, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(t, touch_read_cb);
    return ESP_OK;
}
