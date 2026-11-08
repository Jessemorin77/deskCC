/* Knobs: two PCNT units in full-quadrature mode. Buttons: PCF8574 on the shared I2C bus,
 * polled from the LVGL task with a 2-sample debounce. Everything feeds dcc_app_*. */
#include "board.h"
#include "dcc_app.h"
#include "dcc_proto.h"
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"

static const char *TAG = "in";

typedef struct {
    pcnt_unit_handle_t unit;
    int last;
    int acc;
    bool reverse;
    uint8_t src;
} knob_t;

static knob_t s_knobs[2];
static i2c_master_dev_handle_t s_pcf;
static uint8_t s_btn_stable = 0xFF, s_btn_prev = 0xFF;

static const struct { uint8_t bit, src; } k_btn_map[] = {
    {PCF_BIT_KNOB_L, DCC_SRC_KNOB_L}, {PCF_BIT_KNOB_R, DCC_SRC_KNOB_R},
    {PCF_BIT_KEY1, DCC_SRC_KEY1}, {PCF_BIT_KEY2, DCC_SRC_KEY2}, {PCF_BIT_KEY3, DCC_SRC_KEY3},
};

static esp_err_t knob_init(knob_t *k, int pin_a, int pin_b, bool reverse, uint8_t src)
{
    pcnt_unit_config_t uc = { .low_limit = -30000, .high_limit = 30000, .flags.accum_count = 1 };
    esp_err_t err = pcnt_new_unit(&uc, &k->unit);
    if (err != ESP_OK) return err;
    pcnt_glitch_filter_config_t fc = { .max_glitch_ns = 1000 };
    pcnt_unit_set_glitch_filter(k->unit, &fc);

    pcnt_chan_config_t ca = { .edge_gpio_num = pin_a, .level_gpio_num = pin_b };
    pcnt_chan_config_t cb = { .edge_gpio_num = pin_b, .level_gpio_num = pin_a };
    pcnt_channel_handle_t cha, chb;
    ESP_ERROR_CHECK(pcnt_new_channel(k->unit, &ca, &cha));
    ESP_ERROR_CHECK(pcnt_new_channel(k->unit, &cb, &chb));
    pcnt_channel_set_edge_action(cha, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    pcnt_channel_set_level_action(cha, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_channel_set_edge_action(chb, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE);
    pcnt_channel_set_level_action(chb, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    pcnt_unit_add_watch_point(k->unit, uc.low_limit);
    pcnt_unit_add_watch_point(k->unit, uc.high_limit);
    /* EC11 common pin goes to GND: enable pull-ups on A/B */
    gpio_pullup_en(pin_a);
    gpio_pullup_en(pin_b);
    ESP_ERROR_CHECK(pcnt_unit_enable(k->unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(k->unit));
    ESP_ERROR_CHECK(pcnt_unit_start(k->unit));
    k->last = 0; k->acc = 0; k->reverse = reverse; k->src = src;
    return ESP_OK;
}

static void knob_poll(knob_t *k)
{
    if (!k->unit) return;
    int now = 0;
    if (pcnt_unit_get_count(k->unit, &now) != ESP_OK) return;
    k->acc += now - k->last;
    k->last = now;
    int det = k->acc / ENC_EDGES_PER_DETENT;
    if (det) {
        k->acc -= det * ENC_EDGES_PER_DETENT;
        if (k->reverse) det = -det;
        while (det) { /* dcc_app_rotate takes int8 */
            int step = det > 100 ? 100 : (det < -100 ? -100 : det);
            dcc_app_rotate(k->src, (int8_t)step);
            det -= step;
        }
    }
}

static bool pcf_find(void)
{
    static const uint8_t ranges[2] = {0x20, 0x38}; /* PCF8574 / PCF8574A */
    for (int r = 0; r < 2; r++)
        for (uint8_t a = ranges[r]; a < ranges[r] + 8; a++)
            if (board_i2c_probe(a)) {
                s_pcf = board_i2c_add(a);
                uint8_t all_in = 0xFF; /* quasi-bidirectional: write 1s = inputs with weak pull-up */
                if (s_pcf) i2c_master_transmit(s_pcf, &all_in, 1, 50);
                ESP_LOGW(TAG, "PCF8574 @0x%02x", a);
                return s_pcf != NULL;
            }
    ESP_LOGW(TAG, "no PCF8574 found: buttons disabled");
    return false;
}

esp_err_t inputs_init(void)
{
    esp_err_t e1 = knob_init(&s_knobs[0], PIN_ENC_L_A, PIN_ENC_L_B, ENC_L_REVERSE, DCC_SRC_KNOB_L);
    esp_err_t e2 = knob_init(&s_knobs[1], PIN_ENC_R_A, PIN_ENC_R_B, ENC_R_REVERSE, DCC_SRC_KNOB_R);
    if (e1 != ESP_OK || e2 != ESP_OK) ESP_LOGE(TAG, "encoder init: %s / %s", esp_err_to_name(e1), esp_err_to_name(e2));
    pcf_find();
    return (e1 == ESP_OK && e2 == ESP_OK) ? ESP_OK : ESP_FAIL;
}

bool inputs_have_buttons(void) { return s_pcf != NULL; }

void inputs_poll(void)
{
    knob_poll(&s_knobs[0]);
    knob_poll(&s_knobs[1]);
    if (!s_pcf) return;
    uint8_t v;
    if (i2c_master_receive(s_pcf, &v, 1, 20) != ESP_OK) return;
    if (v == s_btn_prev && v != s_btn_stable) { /* same value twice in a row = debounced */
        uint8_t changed = v ^ s_btn_stable;
        for (size_t i = 0; i < sizeof k_btn_map / sizeof k_btn_map[0]; i++) {
            uint8_t m = 1u << k_btn_map[i].bit;
            if (changed & m) dcc_app_button(k_btn_map[i].src, !(v & m)); /* active low */
        }
        s_btn_stable = v;
    }
    s_btn_prev = v;
}
