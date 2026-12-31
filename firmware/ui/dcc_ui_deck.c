/* DeskCC UI: the button screen ("Deck" tab), like a small Stream Deck. The PC decides what each
 * button does and when it lights up; this draws them and reports presses. */
#include "dcc_ui_priv.h"

#include <stdio.h>
#include <string.h>

#define COLS 4
#define ROWS 3
#define ICON_REC 8

typedef struct { lv_obj_t *btn, *icon, *label; } deck_btn_t;
static lv_obj_t *grid, *empty;
static deck_btn_t btns[DCC_MAX_DECK];
static dcc_deck_btn_t built[DCC_MAX_DECK]; /* what is on screen now */
static int built_n = -1;

static uint32_t color_hex(uint8_t c)
{
    /* cyan orange red green purple blue pink white: same order as color_code() in the PC app */
    static const uint32_t k[] = { C_ACCENT, C_ORANGE, 0xFF4B4B, 0x4BE08A, 0xB07CFF, 0x5B9BFF, 0xFF7AC8, C_TEXT };
    return k[c < sizeof k / sizeof k[0] ? c : 0];
}

static const char *icon_symbol(uint8_t icon)
{
    switch (icon) { /* same numbers as icon_code() in the PC app; 1-7 shared with the Home shortcuts */
    case 9: return LV_SYMBOL_PAUSE;
    case 10: return LV_SYMBOL_WIFI;
    case 11: return LV_SYMBOL_LIST;
    case 12: return LV_SYMBOL_VOLUME_MAX;
    case 13: return LV_SYMBOL_MUTE;
    case 14: return LV_SYMBOL_PLAY;
    case 15: return LV_SYMBOL_NEXT;
    case 16: return LV_SYMBOL_PREV;
    case 17: return LV_SYMBOL_DIRECTORY;
    case 18: return LV_SYMBOL_HOME;
    case 19: return LV_SYMBOL_SETTINGS;
    case 20: return LV_SYMBOL_BELL;
    case 21: return LV_SYMBOL_CHARGE;
    case 22: return LV_SYMBOL_SAVE;
    case 23: return LV_SYMBOL_POWER;
    default: return ui_shortcut_symbol(icon);
    }
}

static void click_cb(lv_event_t *e)
{
    int i = (int)(uintptr_t)lv_event_get_user_data(e);
    if (i < built_n && dcc_ui_cbs && dcc_ui_cbs->deck) dcc_ui_cbs->deck(built[i].id);
}

static void style_btn(int i)
{
    const dcc_deck_btn_t *d = &built[i];
    deck_btn_t *b = &btns[i];
    bool on = d->flags & DCC_DF_ON, dim = d->flags & DCC_DF_DIM;
    uint32_t c = color_hex(d->color);
    lv_obj_set_style_bg_color(b->btn, lv_color_hex(on ? ui_mix_hex(C_SURFACE, c, 1, 4) : C_SURFACE), 0);
    lv_obj_set_style_bg_color(b->btn, lv_color_hex(ui_mix_hex(C_SURFACE, c, 2, 5)), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(b->btn, lv_color_hex(on ? c : C_BORDER), 0);
    lv_obj_set_style_border_color(b->btn, lv_color_hex(c), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b->btn, on ? 2 : 1, 0);
    uint32_t ic = dim ? ui_mix_hex(C_SURFACE, c, 3, 10) : c;
    if (d->icon == ICON_REC) { /* a red dot; a square ("stop") while it is recording */
        lv_obj_set_style_bg_color(b->icon, lv_color_hex(ic), 0);
        lv_obj_set_style_radius(b->icon, on ? 5 : LV_RADIUS_CIRCLE, 0);
    } else {
        lv_obj_set_style_text_color(b->icon, lv_color_hex(ic), 0);
    }
    lv_obj_set_style_text_color(b->label, lv_color_hex(dim ? C_DIM : C_TEXT), 0);
}

static void build(void)
{
    lv_obj_clean(grid);
    for (int i = 0; i < built_n; i++) {
        deck_btn_t *b = &btns[i];
        b->btn = lv_button_create(grid);
        lv_obj_remove_style_all(b->btn);
        lv_obj_set_grid_cell(b->btn, LV_GRID_ALIGN_STRETCH, i % COLS, 1, LV_GRID_ALIGN_STRETCH, i / COLS, 1);
        lv_obj_set_style_radius(b->btn, 12, 0);
        lv_obj_set_style_bg_opa(b->btn, LV_OPA_COVER, 0);
        lv_obj_set_flex_flow(b->btn, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b->btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(b->btn, 12, 0);
        lv_obj_add_event_cb(b->btn, click_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        if (built[i].icon == ICON_REC) {
            b->icon = ui_box(b->btn);
            lv_obj_set_size(b->icon, 30, 30);
            lv_obj_set_style_bg_opa(b->icon, LV_OPA_COVER, 0);
        } else {
            b->icon = ui_label(b->btn, &lv_font_montserrat_24, C_TEXT, icon_symbol(built[i].icon));
        }
        b->label = ui_label(b->btn, &lv_font_montserrat_16, C_TEXT, built[i].label.s);
        lv_label_set_long_mode(b->label, LV_LABEL_LONG_DOT);
        lv_obj_set_size(b->label, 164, 20);
        lv_obj_set_style_text_align(b->label, LV_TEXT_ALIGN_CENTER, 0);
        style_btn(i);
    }
    if (built_n) lv_obj_add_flag(empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(empty, LV_OBJ_FLAG_HIDDEN);
}

void tab_deck_build(lv_obj_t *parent)
{
    static int32_t cols[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    static int32_t rows[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    grid = ui_box(parent);
    lv_obj_set_size(grid, LV_PCT(100), LV_PCT(100));
    lv_obj_set_grid_dsc_array(grid, cols, rows);
    lv_obj_set_style_pad_column(grid, 10, 0);
    lv_obj_set_style_pad_row(grid, 10, 0);
    empty = ui_label(parent, &lv_font_montserrat_16, C_MUTED, "Add buttons in the DeskCC app's settings");
    lv_obj_center(empty);
}

void tab_deck_refresh(void)
{
    dcc_model_t *m = dcc_model();
    bool same = built_n == m->deck_count;
    for (int i = 0; same && i < built_n; i++)
        same = built[i].icon == m->deck[i].icon && built[i].color == m->deck[i].color && built[i].id == m->deck[i].id &&
               !strcmp(built[i].label.s, m->deck[i].label.s);
    if (!same) {
        built_n = m->deck_count;
        memcpy(built, m->deck, sizeof built[0] * m->deck_count);
        build();
    } else {
        for (int i = 0; i < built_n; i++) {
            if (built[i].flags == m->deck[i].flags) continue;
            built[i].flags = m->deck[i].flags;
            style_btn(i);
        }
    }
}

void tab_deck_tick(const char *rec_time)
{
    for (int i = 0; i < built_n; i++)
        if (built[i].icon == ICON_REC) ui_set_text(btns[i].label, rec_time && (built[i].flags & DCC_DF_ON) ? rec_time : built[i].label.s);
}
