/* Internal UI helpers shared by dcc_ui.c and dcc_ui_tabs.c */
#ifndef DCC_UI_PRIV_H
#define DCC_UI_PRIV_H

#include "lvgl.h"
#include "dcc_ui.h"
#include "dcc_model.h"

/* Palette (matches the design canvas) */
#define C_BG       0x0B0D10
#define C_BAR      0x0E1116
#define C_SURFACE  0x161A20
#define C_SURFACE2 0x1F252E
#define C_BORDER   0x232933
#define C_TRACK    0x2A313C
#define C_TEXT     0xE8ECF1
#define C_MUTED    0x9AA4B2
#define C_ACCENT   0x4CC2FF
#define C_ORANGE   0xFF9F5A
#define C_ORANGE_BG 0x3A2414

#define STATUS_H 36
#define NAV_H 56
#define CONTENT_H (DCC_UI_H - STATUS_H - NAV_H)

extern const dcc_ui_cbs_t *dcc_ui_cbs;

/* widget helpers */
lv_obj_t *ui_box(lv_obj_t *parent);                 /* transparent, no border/padding/scroll */
lv_obj_t *ui_panel(lv_obj_t *parent);               /* surface card */
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);
lv_obj_t *ui_caption(lv_obj_t *parent, const char *text); /* small uppercase muted heading */
lv_obj_t *ui_icon_button(lv_obj_t *parent, const char *symbol, int32_t size, bool primary);
lv_obj_t *ui_chart(lv_obj_t *parent, int32_t h);
void ui_style_slider(lv_obj_t *s, uint32_t color);
void ui_fmt_rate(char *out, size_t cap, uint32_t kbps);
void ui_fmt_time(char *out, size_t cap, uint32_t secs);
lv_obj_t *ui_rate_pair(lv_obj_t *parent, const lv_font_t *font, lv_obj_t **down, lv_obj_t **up);
void ui_art_placeholder(lv_obj_t *box, int32_t size);
const lv_image_dsc_t *ui_art_dsc(uint8_t slot); /* NULL until that slot's art is complete */

/* tab builders / refreshers (dcc_ui_tabs.c) */
void tab_home_build(lv_obj_t *parent);
void tab_home_refresh_stats(void);
void tab_home_refresh_sessions(void);
void tab_home_refresh_now_playing(uint32_t now_ms);
void tab_home_refresh_art(void);
void tab_home_refresh_shortcuts(void);

void tab_volumes_build(lv_obj_t *parent);
void tab_volumes_refresh(void);

void tab_system_build(lv_obj_t *parent);
void tab_system_refresh(void);

void tab_music_build(lv_obj_t *parent);
void tab_music_refresh(uint32_t now_ms);
void tab_music_refresh_art(void);

void tab_webview_build(lv_obj_t *parent);

uint32_t ui_now_ms(void);

#endif
