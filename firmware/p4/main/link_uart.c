/* PC link v0: UART0 through the on-board CH340 ("USB1"/J1 port) at 921600 baud.
 * (2 Mbaud worked board->PC but PC->board bytes never arrived intact on the real board; 921600
 * is within what the flashing path is known to handle.)
 * Same framed protocol as USB CDC; the host app opens it as serial:COMx (or auto).
 * Native USB (J16, TinyUSB CDC "DeskCC") replaces this in the next step. */
#include "board.h"
#include "dcc_app.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "soc/uart_pins.h"

#define LINK_UART UART_NUM_0
#define LINK_BAUD 921600

esp_err_t link_init(void)
{
    uart_config_t c = {
        .baud_rate = LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(LINK_UART, 32 * 1024, 16 * 1024, 0, NULL, 0);
    if (err != ESP_OK) return err;
    err = uart_param_config(LINK_UART, &c);
    if (err != ESP_OK) return err;
    return uart_set_pin(LINK_UART, U0TXD_GPIO_NUM, U0RXD_GPIO_NUM, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

void link_poll(void)
{
    static uint8_t buf[4096];
    for (int i = 0; i < 8; i++) { /* bounded so the UI keeps rendering during art transfers */
        int n = uart_read_bytes(LINK_UART, buf, sizeof buf, 0);
        if (n <= 0) break;
        dcc_app_rx(buf, (size_t)n);
    }
}

void link_send(const uint8_t *data, size_t len)
{
    uart_write_bytes(LINK_UART, data, len);
}
