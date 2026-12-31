/* DeskCC UI core: theme helpers, status bar, nav bar, tab switching and overlays. */
#include "dcc_ui_priv.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(dcc_font_clock);
LV_FONT_DECLARE(dcc_font_title);

const dcc_ui_cbs_t *dcc_ui_cbs;

static lv_obj_t *scr, *content, *tabs[DCC_TAB_COUNT], *nav_btns[DCC_TAB_COUNT];
static lv_obj_t *st_time, *st_profile, *st_mic, *st_mic_lbl, *st_mic_dot, *st_link, *st_link_lbl, *st_link_dot;
static lv_obj_t *hud_layer, *hud_name, *hud_hint, *hud_value, *hud_unit, *hud_profile;
static ui_seg_ring_t hud_ring;
static lv_obj_t *amb_layer, *amb_clock, *amb_ampm, *amb_date, *amb_stats, *amb_title, *amb_artist, *amb_bar, *amb_art_box, *amb_art;
static lv_obj_t *wait_layer;
static lv_obj_t *st_rec, *st_rec_lbl, *st_rec_dot, *amb_rec, *toast;
static uint32_t toast_until;
static uint8_t cur_tab;
static uint32_t hud_until;
static bool ambient;
static uint32_t last_ms;
/* Refreshes held back while the volume HUD or the screen saver hides the tabs. */
enum { DIRTY_STATS = 1, DIRTY_SESSIONS = 2, DIRTY_NP = 4, DIRTY_DECK = 8 };
static uint8_t dirty;

uint32_t ui_now_ms(void) { return last_ms; }

void ui_set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

void ui_set_textf(lv_obj_t *label, const char *fmt, ...)
{
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    ui_set_text(label, buf);
}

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
    lv_obj_set_style_radius(o, 10, 0);
    lv_obj_set_style_pad_all(o, 12, 0);
    return o;
}

lv_obj_t *ui_hud_caption(lv_obj_t *parent, uint32_t color, const char *text)
{
    lv_obj_t *l = ui_label(parent, &dcc_hud_12, color, text);
    lv_obj_set_style_text_letter_space(l, 2, 0);
    return l;
}

lv_obj_t *ui_dot(lv_obj_t *parent, uint32_t color, bool glow)
{
    lv_obj_t *d = ui_box(parent);
    lv_obj_set_size(d, 7, 7);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    if (glow) {
        lv_obj_set_style_shadow_color(d, lv_color_hex(color), 0);
        lv_obj_set_style_shadow_width(d, 10, 0);
        lv_obj_set_style_shadow_opa(d, LV_OPA_80, 0);
    }
    return d;
}

void ui_seg_ring_create(ui_seg_ring_t *r, lv_obj_t *parent, int32_t cx, int32_t cy, int32_t r_in, int32_t r_out,
                        int n, int32_t start_deg, int32_t sweep_deg, int32_t width)
{
    if (n > 40) n = 40;
    r->n = n;
    for (int i = 0; i < n; i++) {
        int32_t deg = start_deg + (n > 1 ? sweep_deg * i / (n - 1) : 0);
        int32_t s = lv_trigo_sin((int16_t)deg), c = lv_trigo_cos((int16_t)deg); /* * 32767 */
        r->pts[i][0].x = cx + (lv_value_precise_t)(r_in * s / 32767);
        r->pts[i][0].y = cy - (lv_value_precise_t)(r_in * c / 32767);
        r->pts[i][1].x = cx + (lv_value_precise_t)(r_out * s / 32767);
        r->pts[i][1].y = cy - (lv_value_precise_t)(r_out * c / 32767);
        /* A line object spans from its origin to its furthest point. Put the origin at the segment's own
         * corner, or lighting one segment would redraw everything between it and the parent's corner. */
        lv_value_precise_t ox = LV_MIN(r->pts[i][0].x, r->pts[i][1].x), oy = LV_MIN(r->pts[i][0].y, r->pts[i][1].y);
        for (int k = 0; k < 2; k++) { r->pts[i][k].x -= ox; r->pts[i][k].y -= oy; }
        lv_obj_t *l = lv_line_create(parent);
        lv_obj_set_pos(l, (int32_t)ox, (int32_t)oy);
        lv_line_set_points(l, r->pts[i], 2);
        lv_obj_set_style_line_width(l, width, 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        lv_obj_set_style_line_color(l, lv_color_hex(C_TRACK), 0);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        r->seg[i] = l;
        r->color[i] = C_TRACK;
    }
}

void ui_seg_ring_color(ui_seg_ring_t *r, int i, uint32_t color)
{
    if (r->color[i] == color) return;
    r->color[i] = color;
    lv_obj_set_style_line_color(r->seg[i], lv_color_hex(color), 0);
}

void ui_seg_ring_set(ui_seg_ring_t *r, int lit, uint32_t on, uint32_t hot, int hot_from, uint32_t off)
{
    for (int i = 0; i < r->n; i++) {
        ui_seg_ring_color(r, i, i < lit ? (i >= hot_from ? hot : on) : off);
    }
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

static lv_obj_t *status_pill(lv_obj_t *parent, uint32_t color, const char *text, lv_obj_t **dot, lv_obj_t **lbl)
{
    lv_obj_t *p = ui_box(parent);
    lv_obj_set_size(p, LV_SIZE_CONTENT, 28);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(p, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(p, 6, 0);
    lv_obj_set_style_pad_hor(p, 6, 0);
    lv_obj_set_style_radius(p, 4, 0);
    *dot = ui_dot(p, color, true);
    *lbl = ui_hud_caption(p, color, text);
    return p;
}

static void build_status(void)
{
    lv_obj_t *bar = ui_box(scr);
    lv_obj_set_size(bar, DCC_UI_W, STATUS_H);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_pad_hor(bar, 16, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bar, 10, 0);

    /* logo mark: a tiny knob */
    lv_obj_t *mark = ui_box(bar);
    lv_obj_set_size(mark, 16, 16);
    lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(mark, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_border_width(mark, 2, 0);
    lv_obj_t *tick = ui_box(mark);
    lv_obj_set_size(tick, 2, 6);
    lv_obj_align(tick, LV_ALIGN_TOP_MID, 0, 1);
    lv_obj_set_style_bg_color(tick, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_bg_opa(tick, LV_OPA_COVER, 0);
    lv_obj_t *name = ui_label(bar, &dcc_hud_16, C_TEXT, "DESKCC");
    lv_obj_set_style_text_letter_space(name, 3, 0);

    st_profile = ui_hud_caption(bar, C_ACCENT, "");
    lv_obj_set_style_bg_color(st_profile, lv_color_hex(C_ACCENT_BG), 0);
    lv_obj_set_style_bg_opa(st_profile, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(st_profile, lv_color_hex(C_ACCENT_LN), 0);
    lv_obj_set_style_border_width(st_profile, 1, 0);
    lv_obj_set_style_pad_hor(st_profile, 8, 0);
    lv_obj_set_style_pad_ver(st_profile, 3, 0);

    lv_obj_t *spacer = ui_box(bar);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_height(spacer, 1);

    st_rec = status_pill(bar, C_RED, "REC", &st_rec_dot, &st_rec_lbl);
    lv_obj_add_flag(st_rec, LV_OBJ_FLAG_HIDDEN);
    st_mic = status_pill(bar, C_ORANGE, "MIC LIVE", &st_mic_dot, &st_mic_lbl);
    lv_obj_add_flag(st_mic, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(st_mic, 8);
    st_link = status_pill(bar, C_DIM, "NO PC", &st_link_dot, &st_link_lbl);

    /* clock centred on the bar, independent of the flex row */
    st_time = ui_label(bar, &dcc_hud_20, C_TEXT, "--:--");
    lv_obj_add_flag(st_time, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_text_letter_space(st_time, 2, 0);
    lv_obj_align(st_time, LV_ALIGN_CENTER, 0, 0);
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
    static const char *names[DCC_TAB_COUNT] = { "HOME", "VOLUMES", "SYSTEM", "MUSIC", "DECK" };
    lv_obj_t *nav = ui_box(scr);
    lv_obj_set_size(nav, DCC_UI_W, NAV_H);
    lv_obj_set_pos(nav, 0, DCC_UI_H - NAV_H);
    lv_obj_set_style_bg_color(nav, lv_color_hex(C_BAR), 0);
    lv_obj_set_style_bg_opa(nav, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(nav, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(nav, 1, 0);
    lv_obj_set_style_border_color(nav, lv_color_hex(C_LINE), 0);
    lv_obj_set_flex_flow(nav, LV_FLEX_FLOW_ROW);
    for (int i = 0; i < DCC_TAB_COUNT; i++) {
        lv_obj_t *b = lv_button_create(nav);
        lv_obj_remove_style_all(b);
        lv_obj_set_height(b, LV_PCT(100));
        lv_obj_set_flex_grow(b, 1);
        /* active tab: accent text, 2 px top bar and a glow fading down from it */
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x0C2A34), LV_STATE_CHECKED);
        lv_obj_set_style_bg_grad_color(b, lv_color_hex(C_BAR), LV_STATE_CHECKED);
        lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_VER, LV_STATE_CHECKED);
        lv_obj_set_style_bg_main_stop(b, 0, LV_STATE_CHECKED);
        lv_obj_set_style_bg_grad_stop(b, 160, LV_STATE_CHECKED);
        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_TOP, LV_STATE_CHECKED);
        lv_obj_set_style_border_width(b, 2, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(b, lv_color_hex(C_ACCENT), LV_STATE_CHECKED);
        lv_obj_set_style_text_color(b, lv_color_hex(C_DIM), 0);
        lv_obj_set_style_text_color(b, lv_color_hex(C_ACCENT), LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_ACCENT), LV_STATE_PRESSED);
        lv_obj_t *tx = lv_label_create(b);
        lv_obj_set_style_text_font(tx, &dcc_hud_12, 0);
        lv_obj_set_style_text_letter_space(tx, 3, 0);
        ui_set_text(tx, names[i]);
        lv_obj_center(tx);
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

static void hud_hide(void);
static void hud_click_cb(lv_event_t *e) { (void)e; hud_hide(); }

#define HUD_CX 400
#define HUD_CY 200
#define HUD_SEGS 36

static void build_hud(void)
{
    hud_layer = dim_layer();
    lv_obj_set_style_bg_color(hud_layer, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(hud_layer, LV_OPA_COVER, 0); /* opaque: nothing underneath has to be drawn */
    lv_obj_add_event_cb(hud_layer, hud_click_cb, LV_EVENT_CLICKED, NULL);

    hud_profile = ui_hud_caption(hud_layer, C_DIM, "");
    lv_obj_set_pos(hud_profile, 22, 18);

    lv_obj_t *disc = ui_box(hud_layer);
    lv_obj_set_size(disc, 244, 244);
    lv_obj_set_pos(disc, HUD_CX - 122, HUD_CY - 122);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(disc, lv_color_hex(0x0A0F15), 0);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(disc, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(disc, 2, 0);
    ui_seg_ring_create(&hud_ring, hud_layer, HUD_CX, HUD_CY, 132, 152, HUD_SEGS, -135, 270, 7);

    hud_name = ui_label(hud_layer, &dcc_hud_12, C_ACCENT, "");
    lv_obj_set_style_text_letter_space(hud_name, 4, 0);
    lv_label_set_long_mode(hud_name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(hud_name, 200);
    lv_obj_set_style_text_align(hud_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hud_name, LV_ALIGN_TOP_MID, 0, HUD_CY - 72);
    hud_value = ui_label(hud_layer, &dcc_hud_104, C_TEXT, "");
    lv_obj_set_width(hud_value, 240);
    lv_obj_set_style_text_align(hud_value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hud_value, LV_ALIGN_TOP_MID, 0, HUD_CY - 56);
    hud_unit = ui_label(hud_layer, &dcc_hud_12, C_MUTED, "VOLUME");
    lv_obj_set_style_text_letter_space(hud_unit, 4, 0);
    lv_obj_align(hud_unit, LV_ALIGN_TOP_MID, 0, HUD_CY + 50);

    hud_hint = ui_label(hud_layer, &dcc_hud_12, C_DIM, "");
    lv_obj_set_style_text_letter_space(hud_hint, 3, 0);
    lv_obj_align(hud_hint, LV_ALIGN_BOTTOM_MID, 0, -40);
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
    amb_ampm = ui_label(amb_layer, &dcc_hud_28, C_MUTED, "");
    amb_date = ui_label(amb_layer, &lv_font_montserrat_20, C_MUTED, "");
    lv_obj_set_pos(amb_date, 50, 170);
    amb_stats = ui_label(amb_layer, &lv_font_montserrat_14, C_MUTED, "");
    lv_obj_set_style_text_align(amb_stats, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(amb_stats, LV_ALIGN_TOP_RIGHT, -48, 52);

    amb_rec = ui_label(amb_layer, &dcc_hud_20, C_RED, "");
    lv_obj_align(amb_rec, LV_ALIGN_TOP_RIGHT, -48, 100);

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

static void build_toast(void)
{
    toast = ui_label(scr, &lv_font_montserrat_16, C_TEXT, "");
    lv_obj_set_style_bg_color(toast, lv_color_hex(C_SURFACE2), 0);
    lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(toast, lv_color_hex(C_ACCENT_LN), 0);
    lv_obj_set_style_border_width(toast, 1, 0);
    lv_obj_set_style_radius(toast, 10, 0);
    lv_obj_set_style_pad_hor(toast, 20, 0);
    lv_obj_set_style_pad_ver(toast, 12, 0);
    lv_obj_set_style_max_width(toast, DCC_UI_W - 60, 0);
    lv_obj_set_style_text_align(toast, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -(NAV_H + 16));
    lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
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
    tab_deck_build(tabs[DCC_TAB_DECK]);
    build_nav();
    build_waiting();
    build_hud();
    build_ambient();
    build_toast();
    lv_obj_add_event_cb(st_mic, mic_click_cb, LV_EVENT_CLICKED, NULL);

    cur_tab = 0xFF;
    dcc_ui_set_tab(DCC_TAB_HOME);
    dcc_ui_refresh_status();
#ifndef DCC_NO_BOOT_ANIM
    ui_boot_start(scr, NULL);
#endif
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

bool dcc_ui_hud_visible(void) { return !lv_obj_has_flag(hud_layer, LV_OBJ_FLAG_HIDDEN); }

static bool tabs_covered(void) { return ambient || dcc_ui_hud_visible(); }

/* The tabs are visible again: catch up on what was held back. */
static void tabs_uncovered(void)
{
    if (tabs_covered()) return;
    uint8_t d = dirty;
    dirty = 0;
    if (d & DIRTY_STATS) dcc_ui_refresh_stats();
    if (d & DIRTY_SESSIONS) dcc_ui_refresh_sessions();
    if (d & DIRTY_NP) dcc_ui_refresh_now_playing(last_ms);
    if (d & DIRTY_DECK) dcc_ui_refresh_deck();
}

static void hud_hide(void)
{
    hud_until = 0;
    lv_obj_add_flag(hud_layer, LV_OBJ_FLAG_HIDDEN);
    tabs_uncovered();
}

void dcc_ui_refresh_stats(void)
{
    if (tabs_covered()) { dirty |= DIRTY_STATS; return; }
    tab_home_refresh_stats();
    tab_system_refresh();
}

void dcc_ui_refresh_sessions(void)
{
    if (tabs_covered()) { dirty |= DIRTY_SESSIONS; return; }
    tab_home_refresh_sessions();
    tab_volumes_refresh();
}

static void ambient_refresh_np(uint32_t now_ms)
{
    dcc_model_t *m = dcc_model();
    ui_set_text(amb_title, m->np.state ? m->np.title.s : "Nothing playing");
    ui_set_text(amb_artist, m->np.state ? m->np.artist.s : "");
    lv_bar_set_range(amb_bar, 0, m->np.dur_s ? m->np.dur_s : 1);
    lv_bar_set_value(amb_bar, m->np.dur_s ? (int32_t)dcc_model_np_pos(now_ms) : 0, LV_ANIM_OFF);
}

void dcc_ui_refresh_now_playing(uint32_t now_ms)
{
    if (ambient) ambient_refresh_np(now_ms);
    if (tabs_covered()) { dirty |= DIRTY_NP; return; }
    tab_home_refresh_now_playing(now_ms);
    tab_music_refresh(now_ms);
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

void dcc_ui_refresh_deck(void)
{
    if (tabs_covered()) { dirty |= DIRTY_DECK; return; }
    tab_deck_refresh();
    dcc_ui_refresh_obs(last_ms); /* a new label must not wipe the recording time */
}

/* The recording light: status bar, screen saver and the record button. */
void dcc_ui_refresh_obs(uint32_t now_ms)
{
    dcc_model_t *m = dcc_model();
    if (!(m->obs_flags & DCC_OF_RECORDING)) {
        lv_obj_add_flag(st_rec, LV_OBJ_FLAG_HIDDEN);
        ui_set_text(amb_rec, "");
        tab_deck_tick(NULL);
        return;
    }
    bool paused = m->obs_flags & DCC_OF_PAUSED;
    uint32_t s = dcc_model_rec_s(now_ms), c = paused ? C_ORANGE : C_RED;
    char t[24], line[32];
    if (s >= 3600) snprintf(t, sizeof t, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    else snprintf(t, sizeof t, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    snprintf(line, sizeof line, "%s %s", paused ? "PAUSED" : "REC", t);
    static uint32_t shown_c;
    if (c != shown_c) {
        shown_c = c;
        lv_obj_set_style_text_color(st_rec_lbl, lv_color_hex(c), 0);
        lv_obj_set_style_bg_color(st_rec_dot, lv_color_hex(c), 0);
        lv_obj_set_style_shadow_color(st_rec_dot, lv_color_hex(c), 0);
        lv_obj_set_style_text_color(amb_rec, lv_color_hex(c), 0);
    }
    if (lv_obj_has_flag(st_rec, LV_OBJ_FLAG_HIDDEN)) lv_obj_remove_flag(st_rec, LV_OBJ_FLAG_HIDDEN);
    ui_set_text(st_rec_lbl, line);
    ui_set_text(amb_rec, line);
    if (!tabs_covered()) tab_deck_tick(t);
}

void dcc_ui_notice(const char *text, uint32_t now_ms)
{
    lv_label_set_text(toast, text);
    lv_obj_remove_flag(toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(toast);
    toast_until = now_ms + 3500;
}

void dcc_ui_refresh_shortcuts(void) { tab_home_refresh_shortcuts(); }

void dcc_ui_refresh_status(void)
{
    dcc_model_t *m = dcc_model();
    ui_set_textf(st_profile, "PROFILE \xC2\xB7 %s", m->profile[0] ? m->profile : "DEFAULT");
    if (m->profile[0]) lv_obj_remove_flag(st_profile, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(st_profile, LV_OBJ_FLAG_HIDDEN);

    uint32_t mc = m->mic_muted ? C_ORANGE : C_ACCENT;
    ui_set_text(st_mic_lbl, m->mic_muted ? "MIC MUTED" : "MIC LIVE");
    lv_obj_set_style_text_color(st_mic_lbl, lv_color_hex(mc), 0);
    lv_obj_set_style_bg_color(st_mic_dot, lv_color_hex(mc), 0);
    lv_obj_set_style_shadow_color(st_mic_dot, lv_color_hex(mc), 0);
    lv_obj_set_style_bg_color(st_mic, lv_color_hex(C_ORANGE_BG), 0);
    lv_obj_set_style_bg_opa(st_mic, m->mic_muted ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    uint32_t lc = m->connected ? C_ACCENT : C_DIM;
    ui_set_text(st_link_lbl, m->connected ? "PC LINK" : "NO PC");
    lv_obj_set_style_text_color(st_link_lbl, lv_color_hex(lc), 0);
    lv_obj_set_style_bg_color(st_link_dot, lv_color_hex(lc), 0);
    lv_obj_set_style_shadow_opa(st_link_dot, m->connected ? LV_OPA_80 : LV_OPA_TRANSP, 0);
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
    char buf[16];
    if (t) {
        unsigned h24 = (unsigned)((t / 3600) % 24), h12 = h24 % 12 ? h24 % 12 : 12;
        const char *ampm = h24 < 12 ? "AM" : "PM";
        snprintf(buf, sizeof buf, "%u:%02u", h12, (unsigned)((t / 60) % 60));
        ui_set_textf(st_time, "%s %s", buf, ampm);
        ui_set_text(amb_clock, buf);
        ui_set_text(amb_ampm, ampm);
        lv_obj_align_to(amb_ampm, amb_clock, LV_ALIGN_OUT_RIGHT_BOTTOM, 10, 3);
        static const char *wdn[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        static const char *mon[] = { "January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December" };
        int y; unsigned mo, d, wd;
        days_to_date(t / 86400, &y, &mo, &d, &wd);
        ui_set_textf(amb_date, "%s, %s %u", wdn[wd], mon[mo - 1], d);
    }
    if (m->have_stats) {
        if (m->stats.gpu_pct != DCC_NO_GPU) ui_set_textf(amb_stats, "CPU %u%%\nGPU %u%%", m->stats.cpu_pct, m->stats.gpu_pct);
        else ui_set_textf(amb_stats, "CPU %u%%", m->stats.cpu_pct);
    }
    if (m->np.state == DCC_PLAY_PLAYING) dcc_ui_refresh_now_playing(now_ms);
    dcc_ui_refresh_obs(now_ms);
    if (!lv_obj_has_flag(toast, LV_OBJ_FLAG_HIDDEN) && (int32_t)(now_ms - toast_until) >= 0) lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
    if (hud_until && (int32_t)(now_ms - hud_until) >= 0) hud_hide();
}

/* The ring and number glide to the target. hud_pos is the volume on screen, in 1/16 %. */
#define HUD_ONE 16
#define HUD_GLIDE_MS 130
static int32_t hud_pos, hud_target;
static bool hud_muted;
static char hud_shown_name[48]; /* the label itself may hold a "..." shortened copy */

uint32_t ui_mix_hex(uint32_t a, uint32_t b, int32_t num, int32_t den)
{
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int32_t ca = (a >> sh) & 0xFF, cb = (b >> sh) & 0xFF;
        out |= (uint32_t)(ca + (cb - ca) * num / den) << sh;
    }
    return out;
}

static void hud_draw(void *var, int32_t pos)
{
    (void)var;
    hud_pos = pos;
    ui_set_textf(hud_value, "%d", (int)((pos + HUD_ONE / 2) / HUD_ONE));
    const int32_t per_seg = 100 * HUD_ONE; /* pos * HUD_SEGS units per segment */
    for (int i = 0; i < HUD_SEGS; i++) {
        uint32_t on = hud_muted ? C_ORANGE_DIM : i >= HUD_SEGS - 5 ? C_ORANGE : C_ACCENT;
        int32_t fill = pos * HUD_SEGS - i * per_seg; /* the leading segment fades in, so the sweep looks continuous */
        ui_seg_ring_color(&hud_ring, i, fill <= 0 ? C_TRACK : fill >= per_seg ? on : ui_mix_hex(C_TRACK, on, fill, per_seg));
    }
}

void dcc_ui_show_hud(const char *name, uint8_t volume, uint8_t from, bool muted, uint32_t now_ms)
{
    char up[sizeof hud_shown_name];
    size_t i = 0;
    for (; name && name[i] && i < sizeof up - 1; i++) up[i] = (name[i] >= 'a' && name[i] <= 'z') ? name[i] - 32 : name[i];
    up[i] = 0;
    dcc_model_t *m = dcc_model();
    bool opening = !dcc_ui_hud_visible();
    /* a different app than the one on screen starts from its own volume */
    bool jump = opening || strcmp(hud_shown_name, up) != 0;
    if (strcmp(hud_shown_name, up)) {
        strcpy(hud_shown_name, up);
        lv_label_set_text(hud_name, up);
    }
    ui_set_textf(hud_profile, "PROFILE \xC2\xB7 %s", m->profile[0] ? m->profile : "DEFAULT");
    if (muted != hud_muted || opening) {
        hud_muted = muted;
        lv_obj_set_style_text_color(hud_value, lv_color_hex(muted ? C_ORANGE : C_TEXT), 0);
        lv_obj_set_style_text_color(hud_unit, lv_color_hex(muted ? C_ORANGE : C_MUTED), 0);
        ui_set_text(hud_unit, muted ? "MUTED" : "VOLUME");
        ui_set_text(hud_hint, muted ? "PUSH \xC2\xB7 UNMUTE" : "TURN \xC2\xB7 ADJUST     PUSH \xC2\xB7 MUTE");
        hud_draw(NULL, hud_pos);
    }
    int32_t target = volume * HUD_ONE;
    if (jump) {
        lv_anim_delete(hud_layer, hud_draw);
        hud_draw(NULL, from * HUD_ONE);
        hud_target = hud_pos;
    }
    if (target != hud_target) {
        hud_target = target;
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, hud_layer);
        lv_anim_set_exec_cb(&a, hud_draw);
        lv_anim_set_values(&a, hud_pos, target);
        lv_anim_set_duration(&a, HUD_GLIDE_MS);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_start(&a); /* replaces a glide that is still running */
    }
    if (opening) {
        lv_obj_remove_flag(hud_layer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(hud_layer);
    }
    hud_until = now_ms + 1500;
    if (!hud_until) hud_until = 1;
    if (ambient) dcc_ui_set_ambient(false);
}

void dcc_ui_set_ambient(bool on)
{
    ambient = on;
    if (on) {
        ambient_refresh_np(last_ms);
        lv_obj_remove_flag(amb_layer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(amb_layer);
    } else {
        lv_obj_add_flag(amb_layer, LV_OBJ_FLAG_HIDDEN);
        tabs_uncovered();
    }
}

bool dcc_ui_is_ambient(void) { return ambient; }
