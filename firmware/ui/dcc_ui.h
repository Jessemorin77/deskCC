/* Portable LVGL UI for the DeskCC device. Hardware-agnostic: the same code runs in the
 * desktop simulator and on the ESP32-P4. All functions must be called from the LVGL thread. */
#ifndef DCC_UI_H_INCLUDED
#define DCC_UI_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#define DCC_UI_W 800
#define DCC_UI_H 480

/* What the UI asks the app layer to do when the user touches something. */
typedef struct {
    void (*set_volume)(uint16_t session, uint8_t volume);
    void (*toggle_mute)(uint16_t session);
    void (*media)(uint8_t cmd);
    void (*shortcut)(uint8_t id);
    void (*deck)(uint8_t id);
    void (*mic_toggle)(void);
    void (*tab_changed)(uint8_t tab);
    void (*user_activity)(void); /* any touch: resets the idle timer */
} dcc_ui_cbs_t;

void dcc_ui_init(const dcc_ui_cbs_t *cbs);

/* Model -> UI refreshes (read from dcc_model()). */
void dcc_ui_refresh_stats(void);
void dcc_ui_refresh_sessions(void);
void dcc_ui_refresh_now_playing(uint32_t now_ms);
void dcc_ui_refresh_art(uint8_t slot);
void dcc_ui_refresh_shortcuts(void);
void dcc_ui_refresh_deck(void);
void dcc_ui_refresh_obs(uint32_t now_ms);
void dcc_ui_notice(const char *text, uint32_t now_ms); /* a line at the bottom for a few seconds */
void dcc_ui_refresh_status(void); /* connection, profile, mic, clock */
void dcc_ui_tick(uint32_t now_ms);  /* call ~every 250 ms: clock, progress bar, timeouts */

void dcc_ui_set_tab(uint8_t tab);
uint8_t dcc_ui_get_tab(void);
/* `from` = volume before this change; the HUD sweeps from there when it opens. */
void dcc_ui_show_hud(const char *name, uint8_t volume, uint8_t from, bool muted, uint32_t now_ms);
bool dcc_ui_hud_visible(void);
void dcc_ui_set_ambient(bool on);
bool dcc_ui_is_ambient(void);
bool dcc_ui_boot_active(void); /* boot animation still playing */

#endif
