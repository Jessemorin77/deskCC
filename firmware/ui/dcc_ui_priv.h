/* Internal UI helpers shared by dcc_ui.c and dcc_ui_tabs.c */
#ifndef DCC_UI_PRIV_H
#define DCC_UI_PRIV_H

#include "lvgl.h"
#include "dcc_ui.h"
#include "dcc_model.h"

/* Palette: "tactical HUD" (matches the DeskCC UI redesign canvas) */
#define C_BG        0x06080B
#define C_BAR       0x080B10
#define C_SURFACE   0x0C1118
#define C_SURFACE2  0x111822
#define C_BORDER    0x18212D
#define C_LINE      0x141B25
#define C_TRACK     0x161E29   /* unlit segments, tracks */
#define C_TEXT      0xE8EEF5
#define C_MUTED     0x8E9BAD
#define C_DIM       0x7F8DA0
#define C_ACCENT    0x39E4FF
#define C_ACCENT_BG 0x0A1A21
#define C_ACCENT_LN 0x1F5566
#define C_RED       0xFF4B4B
#define C_ORANGE    0xFFB23E
#define C_ORANGE_BG 0x2A1E0C
#define C_ORANGE_DIM 0x4A3A1E

/* Chakra Petch (OFL, fonts_src/) generated with lv_font_conv; Montserrat fallback for symbols */
LV_FONT_DECLARE(dcc_hud_12);
LV_FONT_DECLARE(dcc_hud_16);
LV_FONT_DECLARE(dcc_hud_20);
LV_FONT_DECLARE(dcc_hud_28);
LV_FONT_DECLARE(dcc_hud_46);   /* space..Z only */
LV_FONT_DECLARE(dcc_hud_104);  /* digits, % and - only */

#define STATUS_H 40
#define NAV_H 52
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

/* the button screen (dcc_ui_deck.c) */
void tab_deck_build(lv_obj_t *parent);
void tab_deck_refresh(void);
void tab_deck_tick(const char *rec_time); /* NULL when not recording */
const char *ui_shortcut_symbol(uint8_t icon);
uint32_t ui_mix_hex(uint32_t a, uint32_t b, int32_t num, int32_t den); /* a + (b - a) * num / den */

uint32_t ui_now_ms(void);

/* lv_label_set_text always redraws, even for identical text; these don't. */
void ui_set_text(lv_obj_t *label, const char *text);
void ui_set_textf(lv_obj_t *label, const char *fmt, ...) LV_FORMAT_ATTRIBUTE(2, 3);

/* HUD-style helpers */
lv_obj_t *ui_hud_caption(lv_obj_t *parent, uint32_t color, const char *text); /* Chakra 12, letter-spaced */
lv_obj_t *ui_dot(lv_obj_t *parent, uint32_t color, bool glow);
/* A ring of n short radial segments (lv_line), sweeping `sweep` degrees from `start` (0 = up, clockwise). */
typedef struct { lv_obj_t *seg[40]; lv_point_precise_t pts[40][2]; uint32_t color[40]; int n; } ui_seg_ring_t;
void ui_seg_ring_create(ui_seg_ring_t *r, lv_obj_t *parent, int32_t cx, int32_t cy, int32_t r_in, int32_t r_out,
                        int n, int32_t start_deg, int32_t sweep_deg, int32_t width);
void ui_seg_ring_color(ui_seg_ring_t *r, int i, uint32_t color); /* redraws only if it changed */
void ui_seg_ring_set(ui_seg_ring_t *r, int lit, uint32_t on, uint32_t hot, int hot_from, uint32_t off);

/* Boot animation (dcc_ui_boot.c): plays once over everything, then calls done. Tap skips. */
void ui_boot_start(lv_obj_t *scr, void (*done)(void));
bool ui_boot_active(void);

#endif
