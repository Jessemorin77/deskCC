#include "board.h"
#include "esp_log.h"

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_stc8;

esp_err_t board_i2c_init(void)
{
    i2c_master_bus_config_t cfg = {
        .i2c_port = 0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&cfg, &s_bus);
    if (err != ESP_OK) return err;
    s_stc8 = board_i2c_add(STC8_ADDR);
    if (!s_stc8) ESP_LOGE(TAG, "STC8 not added");
    return ESP_OK;
}

i2c_master_bus_handle_t board_i2c_bus(void) { return s_bus; }

i2c_master_dev_handle_t board_i2c_add(uint8_t addr)
{
    i2c_device_config_t dc = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t h = NULL;
    if (i2c_master_bus_add_device(s_bus, &dc, &h) != ESP_OK) return NULL;
    return h;
}

bool board_i2c_probe(uint8_t addr)
{
    return i2c_master_probe(s_bus, addr, 50) == ESP_OK;
}

esp_err_t stc8_set_backlight(uint8_t percent)
{
    if (!s_stc8) return ESP_ERR_INVALID_STATE;
    if (percent > 100) percent = 100;
    uint8_t b[2] = {STC8_REG_SET_PWM + STC8_PWM_LCD_BL, percent};
    return i2c_master_transmit(s_stc8, b, sizeof b, 100);
}

bool stc8_socket_is_spi(void)
{
    if (!s_stc8) return true;
    uint8_t reg = STC8_REG_GET_GPIO + STC8_IN_SW_SPI_UART, v = 0;
    if (i2c_master_transmit_receive(s_stc8, &reg, 1, &v, 1, 100) != ESP_OK) return true;
    ESP_LOGW(TAG, "SW1 (SPI/UART select) reads %u", v);
    return v != 0; /* polarity unverified: logged on boot so we can confirm on the real board */
}
