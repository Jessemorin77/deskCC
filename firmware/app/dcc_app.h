/* Device application glue: protocol <-> model <-> UI, input handling, timeouts.
 * Platform code (simulator or ESP32-P4) provides a port and feeds bytes, inputs and ticks. */
#ifndef DCC_APP_H
#define DCC_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    void (*send)(const uint8_t *data, size_t len); /* write bytes to the PC link */
    uint32_t (*now_ms)(void);
    const char *fw_version;
    const char *hw_name;
    /* No-app mode: called for inputs while no PC app is connected (e.g. send HID media keys). Optional. */
    void (*fallback_input)(uint8_t source, uint8_t kind, int8_t delta);
} dcc_app_port_t;

void dcc_app_init(const dcc_app_port_t *port);

void dcc_app_rx(const uint8_t *data, size_t len); /* bytes received from the PC */
void dcc_app_link_down(void);                      /* transport closed (USB unplugged / TCP closed) */

void dcc_app_rotate(uint8_t source, int8_t detents);  /* knob turned */
void dcc_app_button(uint8_t source, bool down);       /* knob push or key, debounced */
void dcc_app_activity(void);                          /* any touch */

void dcc_app_tick(void); /* call every 5-20 ms from the LVGL thread */

void dcc_app_deck_press(uint8_t id); /* same as touching that button on the button screen */
void dcc_app_set_idle_ms(uint32_t ms); /* ambient-mode delay; default 120000 */
bool dcc_app_connected(void);

#endif
