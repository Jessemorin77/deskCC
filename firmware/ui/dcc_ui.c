/* DeskCC UI core: theme helpers, status bar, nav bar, tab switching and overlays. */
#include "dcc_ui_priv.h"

#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(dcc_font_clock);
LV_FONT_DECLARE(dcc_font_title);

const dcc_ui_cbs_t *dcc_ui_cbs;

static lv_obj_t *scr, *content, *tabs[DCC_TAB_COUNT], *nav_btns[DCC_TAB_COUNT];
static lv_obj_t *st_time, *st_profile, *st_mic, *st_link;
static lv_obj_t *hud_layer, *hud_name, *hud_hint, *hud_value, *hud_bar;
static lv_obj_t *amb_layer, *amb_clock, *amb_date, *amb_stats, *amb_title, *amb_artist, *amb_bar, *amb_art_box, *amb_art;
static lv_obj_t *wait_layer;
static uint8_t cur_tab;
static uint32_t hud_until;
static bool ambient;
static uint32_t last_ms;

uint32_t ui_now_ms(void) { return last_ms; }

/* ---------------- helpers ---------------- */

lv_obj_t *ui_box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *ui_panel(lv_obj_t *parent)
{
    lv_obj_t *o = ui_box(parent);
    lv_obj_set_style_bg_color(o, lv_color_hex(C_SURFACE), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_radius(o, 12, 0);
    lv_obj_set_style_pad_all(o, 12, 0);
    return o;
}

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text ? text : "");
    return l;
}

lv_obj_t *ui_caption(lv_obj_t *parent, const char *text)
{
    lv_obj_t *l = ui_label(parent, &lv_font_montserrat_12, C_MUTED, text);
    lv_obj_set_style_text_letter_space(l, 1, 0);
    return l;
}

lv_obj_t *ui_icon_button(lv_obj_t *parent, const char *symbol, int32_t size, bool primary)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, size, size);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(primary ? C_ACCENT : C_SURFACE2), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(primary ? 0x7FD3FF : C_TRACK), LV_STATE_PRESSED);
    lv_obj_t *l = ui_label(b, size >= 56 ? &lv_font_montserrat_24 : &lv_font_montserrat_16,
                           primary ? C_BG : C_TEXT, symbol);
    lv_obj_center(l);
    return b;
}

lv_obj_t *ui_chart(lv_obj_t *parent, int32_t h)
{
    lv_obj_t *c = lv_chart_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, LV_PCT(100), h);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c, DCC_HIST);
    lv_chart_set_div_line_count(c, 0, 0);
    lv_chart_set_range(c, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_obj_set_style_line_width(c, 2, LV_PART_ITEMS);
    lv_obj_set_style_width(c, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(c, 0, LV_PART_INDICATOR);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

void ui_style_slider(lv_obj_t *s, uint32_t color)
{
    lv_obj_set_style_bg_color(s, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, lv_color_hex(C_TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s, 2, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB);
    lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_ext_click_area(s, 12);
}

lv_obj_t *ui_rate_pair(lv_obj_t *parent, const lv_font_t *font, lv_obj_t **down, lv_obj_t **up)
{
    lv_obj_t *b = ui_box(parent);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(b, 10, 0);
    *down = ui_label(b, font, C_ACCENT, LV_SYMBOL_DOWN " --");
    *up = ui_label(b, font, C_ORANGE, LV_SYMBOL_UP " --");
    return b;
}

void ui_fmt_rate(char *out, size_t cap, uint32_t kbps)
{
    double bps = (double)kbps * 1000.0 / 8.0;
    if (bps >= 1e6) snprintf(out, cap, "%.1f MB/s", bps / 1e6);
    else if (bps >= 1e3) snprintf(out, cap, "%.0f KB/s", bps / 1e3);
    else snprintf(out, cap, "%.0f B/s", bps);
}

void ui_fmt_time(char *out, size_t cap, uint32_t s)
{
    snprintf(out, cap, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

void ui_art_placeholder(lv_obj_t *box, int32_t size)
{
    lv_obj_set_size(box, size, size);
    lv_obj_set_style_radius(box, size > 120 ? 14 : 8, 0);
    lv_obj_set_style_clip_corner(box, true, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x22324A), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_t *l = ui_label(box, size > 120 ? &lv_font_montserrat_48 : &lv_font_montserrat_24, 0x4A6A90, LV_SYMBOL_AUDIO);
    lv_obj_center(l);
}

static lv_image_dsc_t art_dsc[2];

const lv_image_dsc_t *ui_art_dsc(uint8_t slot)
{
    dcc_art_t *a = &dcc_model()->art[slot];
    if (!a->complete) return NULL;
    lv_image_dsc_t *d = &art_dsc[slot];
    memset(d, 0, sizeof *d);
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = a->w;
    d->header.h = a->h;
    d->header.stride = a->w * 2;
    d->data_size = (uint32_t)a->w * a->h * 2;
    d->data = a->buf;
    lv_image_cache_drop(d);
    return d;
}

/* ---------------- status bar ---------------- */

static void build_status(void)
{
    lv_obj_t *bar = ui_box(scr);
    lv_obj_set_size(bar, DCC_UI_W, STATUS_H);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(0x1F242C), 0);
    lv_obj_set_style_pad_hor(bar, 14, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bar, 10, 0);

    st_time = ui_label(bar, &lv_font_montserrat_14, C_MUTED, "--:--");
    st_profile = ui_label(bar, &lv_font_montserrat_12, C_ACCENT, "");
    lv_obj_set_style_bg_color(st_profile, lv_color_hex(0x13202B), 0);
    lv_obj_set_style_bg_opa(st_profile, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(st_profile, 6, 0);
    lv_obj_set_style_pad_hor(st_profile, 8, 0);
    lv_obj_set_style_pad_ver(st_profile, 2, 0);

    lv_obj_t *spacer = ui_box(bar);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_height(spacer, 1);

    st_mic = ui_label(bar, &lv_font_montserrat_12, C_MUTED, "MIC LIVE");
    lv_obj_set_style_radius(st_mic, 6, 0);
    lv_obj_set_style_pad_hor(st_mic, 8, 0);
    lv_obj_set_style_pad_ver(st_mic, 3, 0);
    lv_obj_add_flag(st_mic, LV_OBJ_FLAG_CLICKABLE);
    st_link = ui_label(bar, &lv_font_montserrat_12, C_MUTED, LV_SYMBOL_USB " --");
}

static void mic_click_cb(lv_event_t *e)
{
    (void)e;
    if (dcc_ui_cbs && dcc_ui_cbs->mic_toggle) dcc_ui_cbs->mic_toggle();
}

/* ---------------- nav ---------------- */

static void nav_cb(lv_event_t *e)
{
    uint8_t tab = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    dcc_ui_set_tab(tab);
    if (dcc_ui_cbs && dcc_ui_cbs->tab_changed) dcc_ui_cbs->tab_changed(tab);
}

static void build_nav(void)
{
    static const char *names[DCC_TAB_COUNT] = { "Home", "Volumes", "System", "Music", "WebView" };
    static const char *icons[DCC_TAB_COUNT] = { LV_SYMBOL_HOME, LV_SYMBOL_VOLUME_MAX, LV_SYMBOL_SETTINGS, LV_SYMBOL_AUDIO, LV_SYMBOL_EYE_OPEN };
    lv_obj_t *nav = ui_box(scr);
    lv_obj_set_size(nav, DCC_UI_W, NAV_H);
    lv_obj_set_pos(nav, 0, DCC_UI_H - NAV_H);
    lv_obj_set_style_bg_color(nav, lv_color_hex(C_BAR), 0);
    lv_obj_set_style_bg_opa(nav, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(nav, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(nav, 1, 0);
    lv_obj_set_style_border_color(nav, lv_color_hex(0x1F242C), 0);
    lv_obj_set_flex_flow(nav, LV_FLEX_FLOW_ROW);
    for (int i = 0; i < DCC_TAB_COUNT; i++) {
        lv_obj_t *b = lv_button_create(nav);
        lv_obj_remove_style_all(b);
        lv_obj_set_height(b, LV_PCT(100));
        lv_obj_set_flex_grow(b, 1);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(b, 3, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_SURFACE), LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_TOP, LV_STATE_CHECKED);
        lv_obj_set_style_border_width(b, 2, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(b, lv_color_hex(C_ACCENT), LV_STATE_CHECKED);
        lv_obj_set_style_text_color(b, lv_color_hex(C_MUTED), 0);
        lv_obj_set_style_text_color(b, lv_color_hex(C_ACCENT), LV_STATE_CHECKED);
        lv_obj_t *ic = lv_label_create(b);
        lv_obj_set_style_text_font(ic, &lv_font_montserrat_20, 0);
        lv_label_set_text(ic, icons[i]);
        lv_obj_t *tx = lv_label_create(b);
        lv_obj_set_style_text_font(tx, &lv_font_montserrat_12, 0);
        lv_label_set_text(tx, names[i]);
        lv_obj_add_event_cb(b, nav_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        nav_btns[i] = b;
    }
}

/* ---------------- overlays ---------------- */

static lv_obj_t *dim_layer(void)
{
    lv_obj_t *o = ui_box(scr);
    lv_obj_set_size(o, DCC_UI_W, DCC_UI_H);
    lv_obj_set_style_bg_color(o, lv_color_hex(0x050608), 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); /* swallow touches */
    return o;
}

static void hud_click_cb(lv_event_t *e) { (void)e; hud_until = 0; lv_obj_add_flag(hud_layer, LV_OBJ_FLAG_HIDDEN); }

static void build_hud(void)
{
    hud_layer = dim_layer();
    lv_obj_set_style_bg_opa(hud_layer, LV_OPA_60, 0);
    lv_obj_add_event_cb(hud_layer, hud_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *card = ui_panel(hud_layer);
    lv_obj_set_size(card, 400, LV_SIZE_CONTENT);
    lv_obj_center(card);
    lv_obj_set_style_radius(card, 18, 0);
    lv_obj_set_style_pad_all(card, 24, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 14, 0);
    lv_obj_t *row = ui_box(card);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *names = ui_box(row);
    lv_obj_set_height(names, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(names, 1);
    lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(names, 4, 0);
    hud_name = ui_label(names, &lv_font_montserrat_24, C_TEXT, "");
    lv_label_set_long_mode(hud_name, LV_LABEL_LONG_DOT);
    lv_obj_set_size(hud_name, LV_PCT(100), 30);
    hud_hint = ui_label(names, &lv_font_montserrat_12, C_MUTED, "");
    hud_value = ui_label(row, &lv_font_montserrat_48, C_TEXT, "");
    lv_obj_set_style_pad_left(hud_value, 12, 0);
    hud_bar = lv_bar_create(card);
    lv_obj_set_size(hud_bar, LV_PCT(100), 10);
    lv_bar_set_range(hud_bar, 0, 100);
    lv_obj_set_style_bg_color(hud_bar, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(hud_bar, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
}

static void amb_click_cb(lv_event_t *e)
{
    (void)e;
    dcc_ui_set_ambient(false);
    if (dcc_ui_cbs && dcc_ui_cbs->user_activity) dcc_ui_cbs->user_activity();
}

static void build_ambient(void)
{
    amb_layer = dim_layer();
    lv_obj_set_style_bg_opa(amb_layer, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(amb_layer, amb_click_cb, LV_EVENT_CLICKED, NULL);
    amb_clock = ui_label(amb_layer, &dcc_font_clock, C_TEXT, "--:--");
    lv_obj_set_pos(amb_clock, 44, 24);
    amb_date = ui_label(amb_layer, &lv_font_montserrat_20, C_MUTED, "");
    lv_obj_set_pos(amb_date, 50, 170);
    amb_stats = ui_label(amb_layer, &lv_font_montserrat_14, C_MUTED, "");
    lv_obj_set_style_text_align(amb_stats, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(amb_stats, LV_ALIGN_TOP_RIGHT, -48, 52);

    lv_obj_t *np = ui_panel(amb_layer);
    lv_obj_set_style_bg_color(np, lv_color_hex(C_BAR), 0);
    lv_obj_set_style_border_color(np, lv_color_hex(0x1F242C), 0);
    lv_obj_set_size(np, 704, 96);
    lv_obj_align(np, LV_ALIGN_BOTTOM_MID, 0, -64);
    lv_obj_set_flex_flow(np, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(np, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(np, 16, 0);
    amb_art_box = ui_box(np);
    ui_art_placeholder(amb_art_box, 64);
    amb_art = lv_image_create(amb_art_box);
    lv_image_set_scale(amb_art, 256 * 64 / DCC_ART_SMALL_PX);
    lv_obj_center(amb_art);
    lv_obj_add_flag(amb_art, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *col = ui_box(np);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, 4, 0);
    amb_title = ui_label(col, &lv_font_montserrat_16, C_TEXT, "");
    amb_artist = ui_label(col, &lv_font_montserrat_14, C_MUTED, "");
    amb_bar = lv_bar_create(col);
    lv_obj_set_size(amb_bar, LV_PCT(100), 3);
    lv_obj_set_style_bg_color(amb_bar, lv_color_hex(0x1F242C), LV_PART_MAIN);
    lv_obj_set_style_bg_color(amb_bar, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
    lv_obj_t *hint = ui_label(amb_layer, &lv_font_montserrat_12, 0x8A939F, "Touch or turn a knob to wake");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -24);
}

static void build_waiting(void)
{
    wait_layer = ui_box(scr);
    lv_obj_set_size(wait_layer, DCC_UI_W, CONTENT_H);
    lv_obj_set_pos(wait_layer, 0, STATUS_H);
    lv_obj_set_style_bg_color(wait_layer, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(wait_layer, LV_OPA_90, 0);
    lv_obj_add_flag(wait_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *card = ui_panel(wait_layer);
    lv_obj_set_size(card, 460, LV_SIZE_CONTENT);
    lv_obj_center(card);
    lv_obj_set_style_pad_all(card, 28, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 10, 0);
    ui_label(card, &lv_font_montserrat_48, C_ACCENT, LV_SYMBOL_USB);
    ui_label(card, &lv_font_montserrat_20, C_TEXT, "Waiting for your PC");
    lv_obj_t *t = ui_label(card, &lv_font_montserrat_14, C_MUTED,
                           "Open the DeskCC app on your computer.\nKnobs and keys still work as media keys.");
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
}

/* ---------------- public ---------------- */

void dcc_ui_init(const dcc_ui_cbs_t *cbs)
{
    dcc_ui_cbs = cbs;
    scr = lv_screen_active();
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(scr, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_text_font(scr, &lv_font_montserrat_14, 0);

    build_status();
    content = ui_box(scr);
    lv_obj_set_size(content, DCC_UI_W, CONTENT_H);
    lv_obj_set_pos(content, 0, STATUS_H);
    for (int i = 0; i < DCC_TAB_COUNT; i++) {
        tabs[i] = ui_box(content);
        lv_obj_set_size(tabs[i], LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_pad_all(tabs[i], 12, 0);
        lv_obj_add_flag(tabs[i], LV_OBJ_FLAG_HIDDEN);
    }
    tab_home_build(tabs[DCC_TAB_HOME]);
    tab_volumes_build(tabs[DCC_TAB_VOLUMES]);
    tab_system_build(tabs[DCC_TAB_SYSTEM]);
    tab_music_build(tabs[DCC_TAB_MUSIC]);
    tab_webview_build(tabs[DCC_TAB_WEBVIEW]);
    build_nav();
    build_waiting();
    build_hud();
    build_ambient();
    lv_obj_add_event_cb(st_mic, mic_click_cb, LV_EVENT_CLICKED, NULL);

    cur_tab = 0xFF;
    dcc_ui_set_tab(DCC_TAB_HOME);
    dcc_ui_refresh_status();
}

void dcc_ui_set_tab(uint8_t tab)
{
    if (tab >= DCC_TAB_COUNT || tab == cur_tab) return;
    for (int i = 0; i < DCC_TAB_COUNT; i++) {
        if (i == tab) {
            lv_obj_remove_flag(tabs[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_state(nav_btns[i], LV_STATE_CHECKED);
        } else {
            lv_obj_add_flag(tabs[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_state(nav_btns[i], LV_STATE_CHECKED);
        }
    }
    cur_tab = tab;
    dcc_model()->tab = tab;
}

uint8_t dcc_ui_get_tab(void) { return cur_tab; }

void dcc_ui_refresh_stats(void)
{
    tab_home_refresh_stats();
    tab_system_refresh();
}

void dcc_ui_refresh_sessions(void)
{
    tab_home_refresh_sessions();
    tab_volumes_refresh();
}

static void ambient_refresh_np(void)
{
    dcc_model_t *m = dcc_model();
    lv_label_set_text(amb_title, m->np.state ? m->np.title.s : "Nothing playing");
    lv_label_set_text(amb_artist, m->np.state ? m->np.artist.s : "");
    lv_bar_set_range(amb_bar, 0, m->np.dur_s ? m->np.dur_s : 1);
    lv_bar_set_value(amb_bar, (int32_t)dcc_model_np_pos(last_ms), LV_ANIM_OFF);
}

void dcc_ui_refresh_now_playing(void)
{
    tab_home_refresh_now_playing(last_ms);
    tab_music_refresh(last_ms);
    ambient_refresh_np();
}

void dcc_ui_refresh_art(uint8_t slot)
{
    if (slot == DCC_ART_SLOT_SMALL) {
        tab_home_refresh_art();
        const lv_image_dsc_t *d = ui_art_dsc(DCC_ART_SLOT_SMALL);
        if (d) {
            lv_image_set_src(amb_art, d);
            lv_obj_remove_flag(amb_art, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(amb_art, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        tab_music_refresh_art();
    }
}

void dcc_ui_refresh_shortcuts(void) { tab_home_refresh_shortcuts(); }

void dcc_ui_refresh_status(void)
{
    dcc_model_t *m = dcc_model();
    lv_label_set_text_fmt(st_profile, "PROFILE: %s", m->profile[0] ? m->profile : "DEFAULT");
    if (m->profile[0]) lv_obj_remove_flag(st_profile, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(st_profile, LV_OBJ_FLAG_HIDDEN);

    if (m->mic_muted) {
        lv_label_set_text(st_mic, "MIC MUTED");
        lv_obj_set_style_text_color(st_mic, lv_color_hex(C_ORANGE), 0);
        lv_obj_set_style_bg_color(st_mic, lv_color_hex(C_ORANGE_BG), 0);
        lv_obj_set_style_bg_opa(st_mic, LV_OPA_COVER, 0);
    } else {
        lv_label_set_text(st_mic, "MIC LIVE");
        lv_obj_set_style_text_color(st_mic, lv_color_hex(C_MUTED), 0);
        lv_obj_set_style_bg_opa(st_mic, LV_OPA_TRANSP, 0);
    }
    lv_label_set_text(st_link, m->connected ? LV_SYMBOL_USB " PC" : LV_SYMBOL_USB " --");
    lv_obj_set_style_text_color(st_link, lv_color_hex(m->connected ? C_ACCENT : C_MUTED), 0);
    if (m->connected) lv_obj_add_flag(wait_layer, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(wait_layer, LV_OBJ_FLAG_HIDDEN);
}

static void days_to_date(uint32_t days, int *y, unsigned *mo, unsigned *d, unsigned *wd)
{
    /* civil_from_days (Howard Hinnant), days since 1970-01-01 */
    int32_t z = (int32_t)days + 719468;
    int32_t era = z / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int32_t yy = (int32_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *mo = mp < 10 ? mp + 3 : mp - 9;
    *y = yy + (*mo <= 2);
    *wd = (days + 4) % 7; /* 1970-01-01 was a Thursday */
}

void dcc_ui_tick(uint32_t now_ms)
{
    last_ms = now_ms;
    dcc_model_t *m = dcc_model();
    uint32_t t = dcc_model_now(now_ms);
    char buf[64];
    if (t) {
        snprintf(buf, sizeof buf, "%02u:%02u", (unsigned)((t / 3600) % 24), (unsigned)((t / 60) % 60));
        lv_label_set_text(st_time, buf);
        lv_label_set_text(amb_clock, buf);
        static const char *wdn[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        static const char *mon[] = { "January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December" };
        int y; unsigned mo, d, wd;
        days_to_date(t / 86400, &y, &mo, &d, &wd);
        lv_label_set_text_fmt(amb_date, "%s, %s %u", wdn[wd], mon[mo - 1], d);
    }
    if (m->have_stats) {
        if (m->stats.gpu_pct != DCC_NO_GPU) lv_label_set_text_fmt(amb_stats, "CPU %u%%\nGPU %u%%", m->stats.cpu_pct, m->stats.gpu_pct);
        else lv_label_set_text_fmt(amb_stats, "CPU %u%%", m->stats.cpu_pct);
    }
    if (m->np.state == DCC_PLAY_PLAYING) {
        tab_home_refresh_now_playing(now_ms);
        tab_music_refresh(now_ms);
        ambient_refresh_np();
    }
    if (hud_until && now_ms >= hud_until) {
        hud_until = 0;
        lv_obj_add_flag(hud_layer, LV_OBJ_FLAG_HIDDEN);
    }
}

void dcc_ui_show_hud(const char *name, uint8_t volume, bool muted, uint32_t now_ms)
{
    if (ambient) dcc_ui_set_ambient(false);
    lv_label_set_text(hud_name, name);
    lv_label_set_text(hud_hint, muted ? "Muted - press the knob to unmute" : "Press the knob to mute");
    if (muted) lv_label_set_text(hud_value, "MUTED");
    else lv_label_set_text_fmt(hud_value, "%u%%", volume);
    lv_obj_set_style_text_font(hud_value, muted ? &lv_font_montserrat_28 : &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(hud_value, lv_color_hex(muted ? C_ORANGE : C_TEXT), 0);
    lv_bar_set_value(hud_bar, volume, LV_ANIM_OFF);
    uint32_t c = muted ? C_ORANGE : C_ACCENT;
    lv_obj_set_style_bg_color(hud_bar, lv_color_hex(c), LV_PART_INDICATOR);
    lv_obj_set_style_border_color(lv_obj_get_parent(hud_bar), lv_color_hex(c), 0);
    lv_obj_remove_flag(hud_layer, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(hud_layer);
    hud_until = now_ms + 1500;
}

void dcc_ui_set_ambient(bool on)
{
    ambient = on;
    if (on) {
        ambient_refresh_np();
        lv_obj_remove_flag(amb_layer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(amb_layer);
    } else {
        lv_obj_add_flag(amb_layer, LV_OBJ_FLAG_HIDDEN);
    }
}

bool dcc_ui_is_ambient(void) { return ambient; }
