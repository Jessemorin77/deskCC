/* DeskCC UI tabs: Home, Volumes, System, Music, WebView. */
#include "dcc_ui_priv.h"

#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(dcc_font_title);

/* =============================== shared bits =============================== */

static void fill_series_u8(lv_obj_t *chart, lv_chart_series_t *ser, const uint8_t *hist)
{
    uint16_t n = dcc_model()->hist_n;
    for (int i = 0; i < DCC_HIST; i++)
        lv_chart_set_value_by_id(chart, ser, i, i < DCC_HIST - n ? LV_CHART_POINT_NONE : hist[i]);
}

static void fill_series_u32(lv_obj_t *chart, lv_chart_series_t *ser, const uint32_t *hist)
{
    uint16_t n = dcc_model()->hist_n;
    for (int i = 0; i < DCC_HIST; i++)
        lv_chart_set_value_by_id(chart, ser, i, i < DCC_HIST - n ? LV_CHART_POINT_NONE : (int32_t)hist[i]);
}

static int32_t net_range(void)
{
    dcc_model_t *m = dcc_model();
    uint32_t mx = 100;
    for (int i = 0; i < DCC_HIST; i++) {
        if (m->down_hist[i] > mx) mx = m->down_hist[i];
        if (m->up_hist[i] > mx) mx = m->up_hist[i];
    }
    return (int32_t)(mx + mx / 5);
}

static void media_cb(lv_event_t *e)
{
    uint8_t cmd = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (dcc_ui_cbs && dcc_ui_cbs->media) dcc_ui_cbs->media(cmd);
}

static const char *shortcut_symbol(uint8_t icon)
{
    switch (icon) {
    case 1: return LV_SYMBOL_VIDEO;
    case 2: return LV_SYMBOL_REFRESH;
    case 3: return LV_SYMBOL_IMAGE;
    case 4: return LV_SYMBOL_CALL;
    case 5: return LV_SYMBOL_KEYBOARD;
    case 6: return LV_SYMBOL_EYE_OPEN;
    case 7: return LV_SYMBOL_AUDIO;
    default: return LV_SYMBOL_OK;
    }
}

static lv_obj_t *row_box(lv_obj_t *parent)
{
    lv_obj_t *r = ui_box(parent);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return r;
}

static lv_obj_t *col_box(lv_obj_t *parent, int32_t gap)
{
    lv_obj_t *c = ui_box(parent);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, gap, 0);
    return c;
}

/* ================================== HOME =================================== */

#define RAM_SEGS 20
#define KNOB_SEGS 16

static struct {
    lv_obj_t *gauge[2], *gauge_val[2], *gauge_temp[2];
    lv_obj_t *ram_val, *ram_seg[RAM_SEGS], *net_chart, *net_down, *net_up;
    lv_chart_series_t *down_ser, *up_ser;
    lv_obj_t *art_box, *art_img, *np_caption, *np_title, *np_artist, *np_bar, *np_pos, *np_dur, *np_play_lbl;
    lv_obj_t *knob_card[2], *knob_val[2], *knob_app[2];
    ui_seg_ring_t knob_ring[2];
    lv_obj_t *sc_grid;
} home;

static lv_obj_t *hud_card(lv_obj_t *parent)
{
    lv_obj_t *p = ui_panel(parent);
    lv_obj_set_style_pad_hor(p, 14, 0);
    return p;
}

/* CPU / GPU ring gauge: arc + big value + temperature */
static lv_obj_t *gauge(lv_obj_t *parent, int i, const char *caption, uint32_t color)
{
    lv_obj_t *col = col_box(parent, 6);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *a = lv_arc_create(col);
    lv_obj_remove_style_all(a);
    lv_obj_set_size(a, 92, 92);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(a, 270);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_range(a, 0, 100);
    lv_obj_set_style_arc_width(a, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(0x1A2230), LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 7, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_arc_set_value(a, 0);
    home.gauge[i] = a;
    lv_obj_t *inner = col_box(a, 0);
    lv_obj_set_size(inner, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(inner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(inner);
    home.gauge_val[i] = ui_label(inner, &dcc_hud_28, C_TEXT, "--");
    home.gauge_temp[i] = ui_label(inner, &lv_font_montserrat_12, C_MUTED, "");
    ui_hud_caption(col, C_MUTED, caption);
    return col;
}

static void qv_knob_cb(lv_event_t *e)
{
    (void)e;
    dcc_ui_set_tab(DCC_TAB_VOLUMES);
    if (dcc_ui_cbs && dcc_ui_cbs->tab_changed) dcc_ui_cbs->tab_changed(DCC_TAB_VOLUMES);
}

static void shortcut_cb(lv_event_t *e)
{
    uint8_t id = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (dcc_ui_cbs && dcc_ui_cbs->shortcut) dcc_ui_cbs->shortcut(id);
}

static lv_obj_t *round_btn(lv_obj_t *parent, const char *sym, int32_t w, bool primary)
{
    lv_obj_t *b = ui_icon_button(parent, sym, 48, primary);
    lv_obj_set_width(b, w);
    if (primary) {
        lv_obj_set_style_radius(b, 24, 0);
        lv_obj_set_style_shadow_color(b, lv_color_hex(C_ACCENT), 0);
        lv_obj_set_style_shadow_width(b, 18, 0);
        lv_obj_set_style_shadow_opa(b, LV_OPA_40, 0);
    } else {
        lv_obj_set_style_bg_color(b, lv_color_hex(C_SURFACE), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(0x22303F), 0);
        lv_obj_set_style_border_width(b, 1, 0);
    }
    return b;
}

void tab_home_build(lv_obj_t *parent)
{
    static int32_t cols[] = { 248, LV_GRID_FR(1), 196, LV_GRID_TEMPLATE_LAST };
    static int32_t rows[] = { LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(parent, cols, rows);
    lv_obj_set_style_pad_column(parent, 12, 0);
    lv_obj_set_style_pad_hor(parent, 14, 0);

    /* ---- column 1: CPU/GPU gauges, RAM segments, network graph ---- */
    lv_obj_t *c1 = col_box(parent, 12);
    lv_obj_set_grid_cell(c1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *g = hud_card(c1);
    lv_obj_set_size(g, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(g, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    gauge(g, 0, "CPU", C_ACCENT);
    gauge(g, 1, "GPU", C_ORANGE);

    lv_obj_t *ram = hud_card(c1);
    lv_obj_set_size(ram, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(ram, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(ram, 8, 0);
    lv_obj_t *rr = row_box(ram);
    ui_hud_caption(rr, C_MUTED, "RAM");
    home.ram_val = ui_label(rr, &dcc_hud_16, C_TEXT, "--");
    lv_obj_t *segs = ui_box(ram);
    lv_obj_set_size(segs, LV_PCT(100), 8);
    lv_obj_set_flex_flow(segs, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(segs, 2, 0);
    for (int i = 0; i < RAM_SEGS; i++) {
        lv_obj_t *s = ui_box(segs);
        lv_obj_set_height(s, 8);
        lv_obj_set_flex_grow(s, 1);
        lv_obj_set_style_bg_color(s, lv_color_hex(0x1A2230), 0);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
        home.ram_seg[i] = s;
    }

    lv_obj_t *net = hud_card(c1);
    lv_obj_set_width(net, LV_PCT(100));
    lv_obj_set_flex_grow(net, 1);
    lv_obj_set_flex_flow(net, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(net, 6, 0);
    lv_obj_t *nr = row_box(net);
    ui_hud_caption(nr, C_MUTED, "NETWORK");
    lv_obj_t *rates = ui_box(nr);
    lv_obj_set_size(rates, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(rates, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(rates, 8, 0);
    home.net_down = ui_label(rates, &dcc_hud_12, C_ACCENT, LV_SYMBOL_DOWN " --");
    home.net_up = ui_label(rates, &dcc_hud_12, C_ORANGE, LV_SYMBOL_UP " --");
    home.net_chart = ui_chart(net, 10);
    lv_obj_set_flex_grow(home.net_chart, 1);
    home.down_ser = lv_chart_add_series(home.net_chart, lv_color_hex(C_ACCENT), LV_CHART_AXIS_PRIMARY_Y);
    home.up_ser = lv_chart_add_series(home.net_chart, lv_color_hex(C_ORANGE), LV_CHART_AXIS_PRIMARY_Y);

    /* ---- column 2: now playing, transport, knob dials ---- */
    lv_obj_t *c2 = col_box(parent, 12);
    lv_obj_set_grid_cell(c2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *np = ui_panel(c2);
    lv_obj_set_size(np, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(np, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(np, 12, 0);
    home.art_box = ui_box(np);
    ui_art_placeholder(home.art_box, 96);
    home.art_img = lv_image_create(home.art_box);
    lv_image_set_scale(home.art_img, 256 * 96 / DCC_ART_SMALL_PX);
    lv_obj_center(home.art_img);
    lv_obj_add_flag(home.art_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *info = col_box(np, 3);
    lv_obj_set_height(info, 96);
    lv_obj_set_flex_grow(info, 1);
    home.np_caption = ui_hud_caption(info, C_ACCENT, "NOW PLAYING");
    home.np_title = ui_label(info, &dcc_hud_20, C_TEXT, "Nothing playing");
    lv_label_set_long_mode(home.np_title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(home.np_title, LV_PCT(100));
    home.np_artist = ui_label(info, &lv_font_montserrat_12, C_MUTED, "");
    lv_label_set_long_mode(home.np_artist, LV_LABEL_LONG_DOT);
    lv_obj_set_width(home.np_artist, LV_PCT(100));
    lv_obj_t *sp = ui_box(info);
    lv_obj_set_flex_grow(sp, 1);
    home.np_bar = lv_bar_create(info);
    lv_obj_set_size(home.np_bar, LV_PCT(100), 4);
    lv_obj_set_style_bg_color(home.np_bar, lv_color_hex(0x1A2230), LV_PART_MAIN);
    lv_obj_set_style_bg_color(home.np_bar, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_color(home.np_bar, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_shadow_width(home.np_bar, 8, LV_PART_INDICATOR);
    lv_obj_set_style_shadow_opa(home.np_bar, LV_OPA_60, LV_PART_INDICATOR);
    lv_obj_t *times = row_box(info);
    home.np_pos = ui_label(times, &lv_font_montserrat_12, C_MUTED, "0:00");
    home.np_dur = ui_label(times, &lv_font_montserrat_12, C_MUTED, "0:00");

    lv_obj_t *ctl = row_box(c2);
    lv_obj_set_flex_align(ctl, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ctl, 14, 0);
    lv_obj_add_event_cb(round_btn(ctl, LV_SYMBOL_PREV, 48, false), media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_PREV);
    lv_obj_t *play = round_btn(ctl, LV_SYMBOL_PLAY, 58, true);
    home.np_play_lbl = lv_obj_get_child(play, 0);
    lv_obj_set_style_text_font(home.np_play_lbl, &lv_font_montserrat_16, 0);
    lv_obj_add_event_cb(play, media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_TOGGLE);
    lv_obj_add_event_cb(round_btn(ctl, LV_SYMBOL_NEXT, 48, false), media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_NEXT);

    lv_obj_t *kr = ui_box(c2);
    lv_obj_set_width(kr, LV_PCT(100));
    lv_obj_set_flex_grow(kr, 1);
    lv_obj_set_flex_flow(kr, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(kr, 12, 0);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *k = ui_panel(kr);
        lv_obj_set_height(k, LV_PCT(100));
        lv_obj_set_flex_grow(k, 1);
        lv_obj_set_style_pad_all(k, 8, 0);
        lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(k, qv_knob_cb, LV_EVENT_CLICKED, NULL);
        home.knob_card[i] = k;
        lv_obj_t *dial = ui_box(k);
        lv_obj_set_size(dial, 62, 62);
        lv_obj_align(dial, LV_ALIGN_LEFT_MID, 0, 0);
        ui_seg_ring_create(&home.knob_ring[i], dial, 31, 31, 24, 30, KNOB_SEGS, -135, 270, 3);
        home.knob_val[i] = ui_label(dial, &dcc_hud_20, C_TEXT, "--");
        lv_obj_center(home.knob_val[i]);
        lv_obj_t *t = col_box(k, 2);
        lv_obj_set_size(t, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_align(t, LV_ALIGN_LEFT_MID, 70, 0);
        ui_hud_caption(t, C_ACCENT, i == 0 ? "L KNOB" : "R KNOB");
        home.knob_app[i] = ui_label(t, &lv_font_montserrat_12, C_TEXT, "--");
        lv_label_set_long_mode(home.knob_app[i], LV_LABEL_LONG_DOT);
        lv_obj_set_width(home.knob_app[i], 64);
    }

    /* ---- column 3: shortcut tiles ---- */
    home.sc_grid = ui_box(parent);
    lv_obj_set_grid_cell(home.sc_grid, LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    static int32_t sc_cols[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    static int32_t sc_rows[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(home.sc_grid, sc_cols, sc_rows);
    lv_obj_set_style_pad_column(home.sc_grid, 10, 0);
    lv_obj_set_style_pad_row(home.sc_grid, 10, 0);
}

void tab_home_refresh_stats(void)
{
    dcc_model_t *m = dcc_model();
    if (!m->have_stats) return;
    char a[24], b[24];
    uint8_t pct[2] = { m->stats.cpu_pct, m->stats.gpu_pct };
    int8_t temp[2] = { m->stats.cpu_temp_c, m->stats.gpu_temp_c };
    for (int i = 0; i < 2; i++) {
        if (pct[i] == DCC_NO_GPU) {
            lv_label_set_text(home.gauge_val[i], "--");
            lv_arc_set_value(home.gauge[i], 0);
        } else {
            lv_label_set_text_fmt(home.gauge_val[i], "%u%%", pct[i]);
            lv_arc_set_value(home.gauge[i], pct[i]);
        }
        if (temp[i] == DCC_NO_TEMP) lv_label_set_text(home.gauge_temp[i], "");
        else lv_label_set_text_fmt(home.gauge_temp[i], "%d\xC2\xB0" "C", temp[i]);
    }
    unsigned total = (unsigned)((m->stats.ram_total_mb + 512) / 1024);
    lv_label_set_text_fmt(home.ram_val, "%.1f / %u GB", m->stats.ram_used_mb / 1024.0, total);
    int lit = m->stats.ram_total_mb ? (int)((uint64_t)m->stats.ram_used_mb * RAM_SEGS / m->stats.ram_total_mb + 0) : 0;
    for (int i = 0; i < RAM_SEGS; i++)
        lv_obj_set_style_bg_color(home.ram_seg[i], lv_color_hex(i < lit ? C_ACCENT : 0x1A2230), 0);
    ui_fmt_rate(a, sizeof a, m->stats.net_down_kbps);
    ui_fmt_rate(b, sizeof b, m->stats.net_up_kbps);
    lv_label_set_text_fmt(home.net_down, LV_SYMBOL_DOWN " %s", a);
    lv_label_set_text_fmt(home.net_up, LV_SYMBOL_UP " %s", b);
    lv_chart_set_range(home.net_chart, LV_CHART_AXIS_PRIMARY_Y, 0, net_range());
    fill_series_u32(home.net_chart, home.down_ser, m->down_hist);
    fill_series_u32(home.net_chart, home.up_ser, m->up_hist);
    lv_chart_refresh(home.net_chart);
}

static const char *short_name(const char *name)
{
    /* "cs2.exe - Counter-Strike 2" style names: show the part after the dash if present */
    const char *d = strstr(name, " - ");
    return d ? d + 3 : name;
}

/* Knob cards are narrow: long pretty names fall back to the exe stem ("cs2.exe - Counter-Strike 2" -> "CS2") */
static const char *knob_name(const char *full)
{
    static char buf[2][24];
    static int k;
    const char *pretty = short_name(full);
    if (strlen(pretty) <= 9 || pretty == full) return pretty;
    char *o = buf[k ^= 1];
    size_t i = 0;
    for (; full[i] && full[i] != '.' && full[i] != ' ' && i < sizeof buf[0] - 1; i++)
        o[i] = (full[i] >= 'a' && full[i] <= 'z') ? full[i] - 32 : full[i];
    o[i] = 0;
    return o;
}

void tab_home_refresh_sessions(void)
{
    for (int i = 0; i < 2; i++) {
        const dcc_session_t *s = dcc_model_session_by_knob(i == 0 ? DCC_KNOB_LEFT : DCC_KNOB_RIGHT);
        if (!s) {
            lv_label_set_text(home.knob_val[i], "--");
            lv_label_set_text(home.knob_app[i], "Not set");
            ui_seg_ring_set(&home.knob_ring[i], 0, C_ACCENT, C_ACCENT, KNOB_SEGS, 0x1A2230);
            continue;
        }
        bool muted = s->flags & DCC_SF_MUTED;
        lv_label_set_text_fmt(home.knob_val[i], "%u", s->volume);
        lv_obj_set_style_text_color(home.knob_val[i], lv_color_hex(muted ? C_ORANGE : C_TEXT), 0);
        lv_label_set_text(home.knob_app[i], knob_name(s->name.s));
        int lit = (s->volume * KNOB_SEGS + 50) / 100;
        ui_seg_ring_set(&home.knob_ring[i], lit, muted ? C_ORANGE_DIM : C_ACCENT, muted ? C_ORANGE_DIM : C_ACCENT, KNOB_SEGS, 0x1A2230);
    }
}

void tab_home_refresh_now_playing(uint32_t now_ms)
{
    dcc_model_t *m = dcc_model();
    char a[16], b[16];
    if (m->np.state == DCC_PLAY_NONE) {
        lv_label_set_text(home.np_caption, "NOW PLAYING");
        lv_label_set_text(home.np_title, "Nothing playing");
        lv_label_set_text(home.np_artist, "");
        lv_bar_set_value(home.np_bar, 0, LV_ANIM_OFF);
        lv_label_set_text(home.np_pos, "0:00");
        lv_label_set_text(home.np_dur, "0:00");
        lv_label_set_text(home.np_play_lbl, LV_SYMBOL_PLAY);
        return;
    }
    if (m->np.source.s[0])
        lv_label_set_text_fmt(home.np_caption, "%s \xC2\xB7 %s", m->np.state == DCC_PLAY_PLAYING ? "NOW PLAYING" : "PAUSED", m->np.source.s);
    else
        lv_label_set_text(home.np_caption, m->np.state == DCC_PLAY_PLAYING ? "NOW PLAYING" : "PAUSED");
    lv_label_set_text(home.np_title, m->np.title.s);
    lv_label_set_text(home.np_artist, m->np.artist.s);
    uint32_t pos = dcc_model_np_pos(now_ms);
    lv_bar_set_range(home.np_bar, 0, m->np.dur_s ? m->np.dur_s : 1);
    lv_bar_set_value(home.np_bar, (int32_t)pos, LV_ANIM_OFF);
    ui_fmt_time(a, sizeof a, pos);
    ui_fmt_time(b, sizeof b, m->np.dur_s);
    lv_label_set_text(home.np_pos, a);
    lv_label_set_text(home.np_dur, b);
    lv_label_set_text(home.np_play_lbl, m->np.state == DCC_PLAY_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

void tab_home_refresh_art(void)
{
    const lv_image_dsc_t *d = ui_art_dsc(DCC_ART_SLOT_SMALL);
    if (d) {
        lv_image_set_src(home.art_img, d);
        lv_obj_remove_flag(home.art_img, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(home.art_img, LV_OBJ_FLAG_HIDDEN);
    }
}

void tab_home_refresh_shortcuts(void)
{
    dcc_model_t *m = dcc_model();
    lv_obj_clean(home.sc_grid);
    for (int i = 0; i < m->shortcut_count && i < 6; i++) {
        const dcc_shortcut_t *s = &m->shortcuts[i];
        lv_obj_t *b = lv_button_create(home.sc_grid);
        lv_obj_remove_style_all(b);
        lv_obj_set_grid_cell(b, LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_STRETCH, i / 2, 1);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_SURFACE), 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_ACCENT_BG), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(b, lv_color_hex(C_BORDER), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(C_ACCENT), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(b, 8, 0);
        lv_obj_t *ic = ui_box(b);
        lv_obj_set_size(ic, 40, 40);
        lv_obj_set_style_radius(ic, 10, 0);
        lv_obj_set_style_bg_color(ic, lv_color_hex(0x0F1D26), 0);
        lv_obj_set_style_bg_opa(ic, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(ic, lv_color_hex(0x1F4252), 0);
        lv_obj_set_style_border_width(ic, 1, 0);
        lv_obj_t *sym = ui_label(ic, &lv_font_montserrat_20, C_ACCENT, shortcut_symbol(s->icon));
        lv_obj_center(sym);
        lv_obj_t *t = ui_label(b, &lv_font_montserrat_12, C_TEXT, s->label.s);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        lv_obj_set_size(t, 84, 16);
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *dot = ui_dot(b, (s->flags & 1) ? C_ORANGE : 0x2A3646, (s->flags & 1) != 0);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_size(dot, 6, 6);
        lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -8, 8);
        lv_obj_add_event_cb(b, shortcut_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)s->id);
    }
}

/* ================================= VOLUMES ================================= */

#define MAX_STRIPS 12
static struct {
    lv_obj_t *row;
    int count;
    uint16_t ids[MAX_STRIPS];
    lv_obj_t *card[MAX_STRIPS], *name[MAX_STRIPS], *sub[MAX_STRIPS], *tag[MAX_STRIPS],
        *slider[MAX_STRIPS], *val[MAX_STRIPS], *btn[MAX_STRIPS], *btn_lbl[MAX_STRIPS];
    uint32_t last_sent[MAX_STRIPS];
} vol;

static void vol_slider_cb(lv_event_t *e)
{
    int i = (int)(uintptr_t)lv_event_get_user_data(e);
    int32_t v = lv_slider_get_value(vol.slider[i]);
    lv_label_set_text_fmt(vol.val[i], "%d", (int)v);
    bool final = lv_event_get_code(e) == LV_EVENT_RELEASED;
    if ((final || ui_now_ms() - vol.last_sent[i] > 60) && dcc_ui_cbs && dcc_ui_cbs->set_volume) {
        dcc_ui_cbs->set_volume(vol.ids[i], (uint8_t)v);
        vol.last_sent[i] = ui_now_ms();
    }
}

static void vol_mute_cb(lv_event_t *e)
{
    int i = (int)(uintptr_t)lv_event_get_user_data(e);
    const dcc_session_t *s = dcc_model_session_by_id(vol.ids[i]);
    if (!s || !dcc_ui_cbs) return;
    if ((s->flags & DCC_SF_MIC) && dcc_ui_cbs->mic_toggle) dcc_ui_cbs->mic_toggle();
    else if (dcc_ui_cbs->toggle_mute) dcc_ui_cbs->toggle_mute(s->id);
}

void tab_volumes_build(lv_obj_t *parent)
{
    vol.row = ui_box(parent);
    lv_obj_set_size(vol.row, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(vol.row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(vol.row, 10, 0);
    lv_obj_add_flag(vol.row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(vol.row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(vol.row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *empty = ui_label(vol.row, &lv_font_montserrat_16, C_MUTED, "No audio sessions yet");
    (void)empty;
}

static void build_strip(int i, const dcc_session_t *s)
{
    lv_obj_t *c = ui_panel(vol.row);
    vol.card[i] = c;
    lv_obj_set_size(c, 119, LV_PCT(100));
    lv_obj_set_style_pad_all(c, 10, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(c, 6, 0);
    vol.name[i] = ui_label(c, &lv_font_montserrat_14, C_TEXT, "");
    lv_label_set_long_mode(vol.name[i], LV_LABEL_LONG_DOT);
    lv_obj_set_size(vol.name[i], LV_PCT(100), 18);
    lv_obj_set_style_text_align(vol.name[i], LV_TEXT_ALIGN_CENTER, 0);
    vol.sub[i] = ui_label(c, &lv_font_montserrat_12, C_MUTED, "");
    lv_label_set_long_mode(vol.sub[i], LV_LABEL_LONG_DOT);
    lv_obj_set_size(vol.sub[i], LV_PCT(100), 16);
    lv_obj_set_style_text_align(vol.sub[i], LV_TEXT_ALIGN_CENTER, 0);
    vol.tag[i] = ui_label(c, &lv_font_montserrat_12, C_BG, "");
    lv_obj_set_style_bg_opa(vol.tag[i], LV_OPA_COVER, 0);
    lv_obj_set_style_radius(vol.tag[i], 4, 0);
    lv_obj_set_style_pad_hor(vol.tag[i], 6, 0);
    lv_obj_set_style_pad_ver(vol.tag[i], 1, 0);
    vol.slider[i] = lv_slider_create(c);
    lv_obj_set_width(vol.slider[i], 10);
    lv_obj_set_flex_grow(vol.slider[i], 1);
    lv_slider_set_range(vol.slider[i], 0, 100);
    ui_style_slider(vol.slider[i], C_ACCENT);
    lv_obj_set_ext_click_area(vol.slider[i], 24);
    lv_obj_add_event_cb(vol.slider[i], vol_slider_cb, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)i);
    lv_obj_add_event_cb(vol.slider[i], vol_slider_cb, LV_EVENT_RELEASED, (void *)(uintptr_t)i);
    vol.val[i] = ui_label(c, &lv_font_montserrat_16, C_TEXT, "");
    vol.btn[i] = lv_button_create(c);
    lv_obj_remove_style_all(vol.btn[i]);
    lv_obj_set_size(vol.btn[i], LV_PCT(100), 44);
    lv_obj_set_style_radius(vol.btn[i], 8, 0);
    lv_obj_set_style_bg_opa(vol.btn[i], LV_OPA_COVER, 0);
    vol.btn_lbl[i] = ui_label(vol.btn[i], &lv_font_montserrat_12, C_TEXT, "Mute");
    lv_obj_center(vol.btn_lbl[i]);
    lv_obj_add_event_cb(vol.btn[i], vol_mute_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    vol.ids[i] = s->id;
}

static void split_name(const char *full, char *name, size_t ncap, char *sub, size_t scap)
{
    /* host sends "exe - Pretty Name" for apps; show pretty name on top, exe below */
    const char *d = strstr(full, " - ");
    if (d) {
        snprintf(name, ncap, "%s", d + 3);
        size_t n = (size_t)(d - full);
        if (n >= scap) n = scap - 1;
        memcpy(sub, full, n);
        sub[n] = 0;
    } else {
        snprintf(name, ncap, "%s", full);
        sub[0] = 0;
    }
}

void tab_volumes_refresh(void)
{
    dcc_model_t *m = dcc_model();
    int n = m->session_count < MAX_STRIPS ? m->session_count : MAX_STRIPS;
    bool same = n == vol.count;
    for (int i = 0; same && i < n; i++) same = vol.ids[i] == m->sessions[i].id;
    if (!same) {
        lv_obj_clean(vol.row);
        for (int i = 0; i < n; i++) build_strip(i, &m->sessions[i]);
        vol.count = n;
        if (!n) ui_label(vol.row, &lv_font_montserrat_16, C_MUTED, "No audio sessions yet");
    }
    for (int i = 0; i < n; i++) {
        const dcc_session_t *s = &m->sessions[i];
        bool muted = s->flags & DCC_SF_MUTED;
        bool mic = s->flags & DCC_SF_MIC;
        char name[64], sub[64];
        split_name(s->name.s, name, sizeof name, sub, sizeof sub);
        if (!sub[0]) snprintf(sub, sizeof sub, "%s", (s->flags & DCC_SF_MASTER) ? "Output" : mic ? "Default input" : "");
        lv_label_set_text(vol.name[i], name);
        lv_label_set_text(vol.sub[i], sub);

        const char *tag = NULL;
        uint32_t tag_c = C_ACCENT;
        if (s->knob == DCC_KNOB_LEFT) tag = "L KNOB";
        else if (s->knob == DCC_KNOB_RIGHT) tag = "R KNOB";
        else if (mic) { tag = "KEY 2"; tag_c = C_ORANGE; }
        if (tag) {
            lv_label_set_text(vol.tag[i], tag);
            lv_obj_set_style_bg_color(vol.tag[i], lv_color_hex(tag_c), 0);
            lv_obj_set_style_bg_opa(vol.tag[i], LV_OPA_COVER, 0);
        } else {
            lv_label_set_text(vol.tag[i], " ");
            lv_obj_set_style_bg_opa(vol.tag[i], LV_OPA_TRANSP, 0);
        }
        uint32_t edge = muted ? C_ORANGE : (s->knob ? C_ACCENT : C_BORDER);
        lv_obj_set_style_border_color(vol.card[i], lv_color_hex(edge), 0);
        lv_obj_set_style_bg_color(vol.card[i], lv_color_hex(muted ? 0x1E1712 : C_SURFACE), 0);

        if (!lv_obj_has_state(vol.slider[i], LV_STATE_PRESSED)) lv_slider_set_value(vol.slider[i], s->volume, LV_ANIM_OFF);
        ui_style_slider(vol.slider[i], muted ? C_ORANGE : C_ACCENT);
        lv_obj_set_style_opa(vol.slider[i], muted ? LV_OPA_50 : LV_OPA_COVER, 0);
        if (muted) {
            lv_label_set_text(vol.val[i], "MUTED");
            lv_obj_set_style_text_color(vol.val[i], lv_color_hex(C_ORANGE), 0);
        } else {
            lv_label_set_text_fmt(vol.val[i], "%u", s->volume);
            lv_obj_set_style_text_color(vol.val[i], lv_color_hex(C_TEXT), 0);
        }
        lv_label_set_text(vol.btn_lbl[i], muted ? "Unmute" : "Mute");
        lv_obj_set_style_bg_color(vol.btn[i], lv_color_hex(muted ? C_ORANGE : C_SURFACE2), 0);
        lv_obj_set_style_text_color(vol.btn_lbl[i], lv_color_hex(muted ? C_BG : C_TEXT), 0);
    }
}

/* ================================== SYSTEM ================================= */

static struct {
    lv_obj_t *cpu_cap, *cpu_val, *cpu_chart, *ram_val, *ram_chart, *net_val, *net_chart, *net_down, *net_up, *gpu_cap, *gpu_val, *gpu_chart;
    lv_chart_series_t *cpu_ser, *ram_ser, *down_ser, *up_ser, *gpu_ser;
} sys;

static lv_obj_t *sys_card(lv_obj_t *parent, int col, int row, const char *caption, lv_obj_t **cap, lv_obj_t **val, lv_obj_t **chart)
{
    lv_obj_t *p = ui_panel(parent);
    lv_obj_set_grid_cell(p, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_STRETCH, row, 1);
    lv_obj_set_style_pad_hor(p, 14, 0);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(p, 6, 0);
    lv_obj_t *r = row_box(p);
    lv_obj_t *c = ui_caption(r, caption);
    if (cap) *cap = c;
    *val = ui_label(r, &lv_font_montserrat_28, C_TEXT, "--");
    *chart = ui_chart(p, 10);
    lv_obj_set_flex_grow(*chart, 1);
    lv_obj_set_style_border_width(*chart, 0, 0);
    lv_chart_set_div_line_count(*chart, 3, 0);
    lv_obj_set_style_line_color(*chart, lv_color_hex(C_BORDER), LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(*chart, 3, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(*chart, 4, LV_PART_MAIN);
    lv_obj_t *f = row_box(p);
    ui_label(f, &lv_font_montserrat_12, C_MUTED, "-30 s");
    ui_label(f, &lv_font_montserrat_12, C_MUTED, "now");
    return p;
}

void tab_system_build(lv_obj_t *parent)
{
    static int32_t cols[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    static int32_t rows[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(parent, cols, rows);
    lv_obj_set_style_pad_column(parent, 12, 0);
    lv_obj_set_style_pad_row(parent, 12, 0);
    sys_card(parent, 0, 0, "CPU", &sys.cpu_cap, &sys.cpu_val, &sys.cpu_chart);
    sys_card(parent, 1, 0, "RAM", NULL, &sys.ram_val, &sys.ram_chart);
    sys_card(parent, 0, 1, "NETWORK", NULL, &sys.net_val, &sys.net_chart);
    sys_card(parent, 1, 1, "GPU", &sys.gpu_cap, &sys.gpu_val, &sys.gpu_chart);
    lv_obj_add_flag(sys.net_val, LV_OBJ_FLAG_HIDDEN);
    ui_rate_pair(lv_obj_get_parent(sys.net_val), &lv_font_montserrat_16, &sys.net_down, &sys.net_up);
    sys.cpu_ser = lv_chart_add_series(sys.cpu_chart, lv_color_hex(C_ACCENT), LV_CHART_AXIS_PRIMARY_Y);
    sys.ram_ser = lv_chart_add_series(sys.ram_chart, lv_color_hex(C_ACCENT), LV_CHART_AXIS_PRIMARY_Y);
    sys.down_ser = lv_chart_add_series(sys.net_chart, lv_color_hex(C_ACCENT), LV_CHART_AXIS_PRIMARY_Y);
    sys.up_ser = lv_chart_add_series(sys.net_chart, lv_color_hex(C_ORANGE), LV_CHART_AXIS_PRIMARY_Y);
    sys.gpu_ser = lv_chart_add_series(sys.gpu_chart, lv_color_hex(C_ACCENT), LV_CHART_AXIS_PRIMARY_Y);
}

void tab_system_refresh(void)
{
    dcc_model_t *m = dcc_model();
    if (!m->have_stats) return;
    const dcc_stats_t *s = &m->stats;
    char a[24], b[24];
    if (s->cpu_temp_c != DCC_NO_TEMP) lv_label_set_text_fmt(sys.cpu_cap, "CPU  %d°C", s->cpu_temp_c);
    lv_label_set_text_fmt(sys.cpu_val, "%u%%", s->cpu_pct);
    lv_label_set_text_fmt(sys.ram_val, "%.1f / %u GB", s->ram_used_mb / 1024.0, (unsigned)((s->ram_total_mb + 512) / 1024));
    ui_fmt_rate(a, sizeof a, s->net_down_kbps);
    ui_fmt_rate(b, sizeof b, s->net_up_kbps);
    lv_label_set_text_fmt(sys.net_down, LV_SYMBOL_DOWN " %s", a);
    lv_label_set_text_fmt(sys.net_up, LV_SYMBOL_UP " %s", b);
    if (s->gpu_pct == DCC_NO_GPU) {
        lv_label_set_text(sys.gpu_cap, "GPU  NO DATA");
        lv_label_set_text(sys.gpu_val, "--");
    } else {
        if (s->gpu_temp_c != DCC_NO_TEMP) lv_label_set_text_fmt(sys.gpu_cap, "GPU  %d°C", s->gpu_temp_c);
        else lv_label_set_text(sys.gpu_cap, "GPU");
        lv_label_set_text_fmt(sys.gpu_val, "%u%%", s->gpu_pct);
    }
    fill_series_u8(sys.cpu_chart, sys.cpu_ser, m->cpu_hist);
    fill_series_u8(sys.ram_chart, sys.ram_ser, m->ram_hist);
    fill_series_u8(sys.gpu_chart, sys.gpu_ser, m->gpu_hist);
    lv_chart_set_range(sys.net_chart, LV_CHART_AXIS_PRIMARY_Y, 0, net_range());
    fill_series_u32(sys.net_chart, sys.down_ser, m->down_hist);
    fill_series_u32(sys.net_chart, sys.up_ser, m->up_hist);
    lv_chart_refresh(sys.cpu_chart);
    lv_chart_refresh(sys.ram_chart);
    lv_chart_refresh(sys.net_chart);
    lv_chart_refresh(sys.gpu_chart);
}

/* ================================== MUSIC ================================== */

static struct {
    lv_obj_t *art_box, *art_img, *caption, *title, *artist, *album, *bar, *pos, *dur, *play_lbl;
} mus;

void tab_music_build(lv_obj_t *parent)
{
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(parent, 28, 0);
    mus.art_box = ui_box(parent);
    ui_art_placeholder(mus.art_box, DCC_ART_LARGE_PX);
    mus.art_img = lv_image_create(mus.art_box);
    lv_obj_center(mus.art_img);
    lv_obj_add_flag(mus.art_img, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *col = col_box(parent, 18);
    lv_obj_set_size(col, 388, LV_SIZE_CONTENT);
    lv_obj_t *head = col_box(col, 6);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    mus.caption = ui_caption(head, "NOW PLAYING");
    mus.title = ui_label(head, &dcc_font_title, C_TEXT, "Nothing playing");
    lv_label_set_long_mode(mus.title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(mus.title, LV_PCT(100));
    mus.artist = ui_label(head, &lv_font_montserrat_20, 0xC6CDD7, "");
    mus.album = ui_label(head, &lv_font_montserrat_14, C_MUTED, "");

    lv_obj_t *prog = col_box(col, 6);
    lv_obj_set_size(prog, LV_PCT(100), LV_SIZE_CONTENT);
    mus.bar = lv_bar_create(prog);
    lv_obj_set_size(mus.bar, LV_PCT(100), 6);
    lv_obj_set_style_bg_color(mus.bar, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(mus.bar, lv_color_hex(C_ACCENT), LV_PART_INDICATOR);
    lv_obj_t *times = row_box(prog);
    mus.pos = ui_label(times, &lv_font_montserrat_12, C_MUTED, "0:00");
    mus.dur = ui_label(times, &lv_font_montserrat_12, C_MUTED, "0:00");

    lv_obj_t *ctl = row_box(col);
    lv_obj_set_flex_align(ctl, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ctl, 22, 0);
    lv_obj_add_event_cb(ui_icon_button(ctl, LV_SYMBOL_PREV, 56, false), media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_PREV);
    lv_obj_t *play = ui_icon_button(ctl, LV_SYMBOL_PLAY, 76, true);
    mus.play_lbl = lv_obj_get_child(play, 0);
    lv_obj_add_event_cb(play, media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_TOGGLE);
    lv_obj_add_event_cb(ui_icon_button(ctl, LV_SYMBOL_NEXT, 56, false), media_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)DCC_MEDIA_NEXT);
    ui_label(col, &lv_font_montserrat_12, C_MUTED, "Key 3: play / pause  -  hold for next track");
}

void tab_music_refresh(uint32_t now_ms)
{
    dcc_model_t *m = dcc_model();
    char a[16], b[16];
    if (m->np.state == DCC_PLAY_NONE) {
        lv_label_set_text(mus.caption, "NOW PLAYING");
        lv_label_set_text(mus.title, "Nothing playing");
        lv_label_set_text(mus.artist, "");
        lv_label_set_text(mus.album, "");
        lv_bar_set_value(mus.bar, 0, LV_ANIM_OFF);
        lv_label_set_text(mus.play_lbl, LV_SYMBOL_PLAY);
        return;
    }
    lv_label_set_text_fmt(mus.caption, "NOW PLAYING - %s", m->np.source.s);
    lv_label_set_text(mus.title, m->np.title.s);
    lv_label_set_text(mus.artist, m->np.artist.s);
    lv_label_set_text(mus.album, m->np.album.s);
    uint32_t pos = dcc_model_np_pos(now_ms);
    lv_bar_set_range(mus.bar, 0, m->np.dur_s ? m->np.dur_s : 1);
    lv_bar_set_value(mus.bar, (int32_t)pos, LV_ANIM_OFF);
    ui_fmt_time(a, sizeof a, pos);
    ui_fmt_time(b, sizeof b, m->np.dur_s);
    lv_label_set_text(mus.pos, a);
    lv_label_set_text(mus.dur, b);
    lv_label_set_text(mus.play_lbl, m->np.state == DCC_PLAY_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

void tab_music_refresh_art(void)
{
    const lv_image_dsc_t *d = ui_art_dsc(DCC_ART_SLOT_LARGE);
    if (d) {
        lv_image_set_src(mus.art_img, d);
        lv_obj_remove_flag(mus.art_img, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(mus.art_img, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ================================= WEBVIEW ================================= */

void tab_webview_build(lv_obj_t *parent)
{
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(parent, 10, 0);
    ui_label(parent, &lv_font_montserrat_48, C_ACCENT, LV_SYMBOL_EYE_OPEN);
    ui_label(parent, &lv_font_montserrat_20, C_TEXT, "WebView arrives in v1.1");
    lv_obj_t *t = ui_label(parent, &lv_font_montserrat_14, C_MUTED,
                           "Live pages like R6 Tracker and CS2 Leetify, streamed\nfrom your PC. Ships as a free update.");
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
}
