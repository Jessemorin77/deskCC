/* Two chained 12-LED WS2812 rings on RMT. Each ring shows its knob's target volume:
 * teal = level, orange = muted, slow dim breathing = waiting for the PC. */
#include <string.h>
#include "board.h"
#include "dcc_app.h"
#include "dcc_model.h"
#include "dcc_proto.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"

#define N_LEDS (2 * LED_PER_RING)
#define RES_HZ (10 * 1000 * 1000)

static rmt_channel_handle_t s_chan;
static rmt_encoder_handle_t s_enc;
static uint8_t s_grb[N_LEDS * 3];
static uint8_t s_last[N_LEDS * 3];

esp_err_t leds_init(void)
{
    rmt_tx_channel_config_t cc = {
        .gpio_num = PIN_LED_DATA,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RES_HZ,
        .mem_block_symbols = 64,
        .trans_queue_depth = 2,
    };
    esp_err_t err = rmt_new_tx_channel(&cc, &s_chan);
    if (err != ESP_OK) return err;
    rmt_bytes_encoder_config_t bc = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },  /* 0.3 us / 0.9 us */
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },  /* 0.9 us / 0.3 us */
        .flags.msb_first = 1,
    };
    err = rmt_new_bytes_encoder(&bc, &s_enc);
    if (err != ESP_OK) return err;
    memset(s_last, 0xFF, sizeof s_last);
    return rmt_enable(s_chan);
}

static void set_px(int i, uint8_t r, uint8_t g, uint8_t b)
{
    s_grb[i * 3 + 0] = (uint8_t)(g * LED_MAX_BRIGHT / 255);
    s_grb[i * 3 + 1] = (uint8_t)(r * LED_MAX_BRIGHT / 255);
    s_grb[i * 3 + 2] = (uint8_t)(b * LED_MAX_BRIGHT / 255);
}

void leds_update(uint32_t now_ms)
{
    if (!s_chan) return;
    bool connected = dcc_app_connected();
    for (int ring = 0; ring < 2; ring++) {
        const dcc_session_t *s = connected ? dcc_model_session_by_knob((uint8_t)ring) : NULL;
        for (int j = 0; j < LED_PER_RING; j++) {
            int i = ring * LED_PER_RING + j;
            if (!connected) {
                uint32_t ph = (now_ms / 8) % 512;            /* ~4 s breathing */
                uint8_t lv = (uint8_t)(ph < 256 ? ph : 511 - ph) / 4;
                set_px(i, lv, lv, lv);
            } else if (!s) {
                set_px(i, 0, 0, 0);
            } else {
                int lit = (s->volume * LED_PER_RING + 50) / 100;
                bool on = j < lit;
                if (s->flags & DCC_SF_MUTED) set_px(i, on ? 255 : 40, on ? 90 : 14, 0);
                else set_px(i, 0, on ? 200 : 0, on ? 190 : 0);
            }
        }
    }
    if (memcmp(s_grb, s_last, sizeof s_grb) == 0) return;
    memcpy(s_last, s_grb, sizeof s_grb);
    rmt_transmit_config_t tc = { .loop_count = 0 };
    rmt_transmit(s_chan, s_enc, s_last, sizeof s_last, &tc); /* >50 us idle between frames = latch */
}
