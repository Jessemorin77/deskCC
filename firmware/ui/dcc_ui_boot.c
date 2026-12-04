/* DeskCC boot animation (~5 s, plays once at power-on; tap to skip).
 * One timer drives a timeline: scan line, corner brackets, the logo ring drawing itself, a ring of
 * 24 "LED" ticks lighting in turn, the wordmark snapping together, a boot log and a progress bar.
 * Everything is plain LVGL objects (arcs, lines, labels), no images. */
#include "dcc_ui_priv.h"

#include <math.h>
#include <stdio.h>

#define CX 400
#define CY 156
#define N_TICKS 24
#define N_SEGS 24
#define N_DASH 6
#define T_END 4800

static struct {
    lv_obj_t *layer, *scan, *flash, *corner[4], *top_l, *top_r;
    lv_obj_t *ring, *ring_glow, *dash[N_DASH], *hub, *needle, *pin;
    lv_obj_t *word, *tag, *seg[N_SEGS], *log[3], *ready, *link_val;
    ui_seg_ring_t ticks;
    lv_timer_t *timer;
    uint32_t t0;
    int ticks_lit, segs_lit;
    void (*done)(void);
} b;

static bool active;
bool ui_boot_active(void) { return active; }
bool dcc_ui_boot_active(void) { return active; }

/* ---------- small helpers ---------- */

static int32_t clamp01k(int32_t t, int32_t a, int32_t d) /* 0..1000 progress of t over [a, a+d] */
{
    if (t <= a) return 0;
    if (t >= a + d) return 1000;
    return (t - a) * 1000 / d;
}

static int32_t ease_out(int32_t p) /* cubic ease-out, 0..1000 */
{
    int32_t q = 1000 - p;
    return 1000 - (int32_t)((int64_t)q * q * q / 1000000);
}

static void set_opa(lv_obj_t *o, int32_t p) /* p 0..1000 */
{
    lv_opa_t v = (lv_opa_t)(p * 255 / 1000);
    if (lv_obj_get_style_opa(o, 0) != v) lv_obj_set_style_opa(o, v, 0);
}

static void fade_in(lv_obj_t *o, int32_t t, int32_t at) { set_opa(o, clamp01k(t, at, 220)); }

static lv_obj_t *hud_label(lv_obj_t *parent, const lv_font_t *f, uint32_t c, const char *txt, int32_t ls)
{
    lv_obj_t *l = ui_label(parent, f, c, txt);
    lv_obj_set_style_text_letter_space(l, ls, 0);
    lv_obj_set_style_opa(l, 0, 0);
    return l;
}

static lv_obj_t *arc_obj(lv_obj_t *parent, int32_t d, int32_t w, uint32_t c, lv_opa_t opa)
{
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_remove_style_all(a);
    lv_obj_set_size(a, d, d);
    lv_obj_set_pos(a, CX - d / 2, CY - d / 2);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_bg_angles(a, 0, 0);
    lv_obj_set_style_arc_width(a, w, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(c), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, opa, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_arc_set_rotation(a, 270);
    lv_arc_set_angles(a, 0, 0);
    return a;
}

static lv_obj_t *corner(int32_t x, int32_t y, lv_border_side_t sides)
{
    lv_obj_t *o = ui_box(b.layer);
    lv_obj_set_size(o, 26, 26);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_border_color(o, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_set_style_border_side(o, sides, 0);
    lv_obj_set_style_opa(o, 0, 0);
    return o;
}

static lv_obj_t *log_line(int32_t y, const char *left, const char *right, uint32_t rc)
{
    lv_obj_t *row = ui_box(b.layer);
    lv_obj_set_size(row, 260, 16);
    lv_obj_set_pos(row, 62, y);
    lv_obj_set_style_opa(row, 0, 0);
    lv_obj_t *l = ui_label(row, &dcc_hud_12, C_MUTED, left);
    lv_obj_set_style_text_letter_space(l, 2, 0);
    lv_obj_t *r = ui_label(row, &dcc_hud_12, rc, right);
    lv_obj_set_style_text_letter_space(r, 2, 0);
    lv_obj_align(r, LV_ALIGN_LEFT_MID, 150, 0);
    b.link_val = r; /* last one created = PC LINK status */
    return row;
}

/* ---------- timeline ---------- */

/* After the cut to the UI, one scan line sweeps down over it: only a thin strip redraws per frame. */
static void reveal_y(void *o, int32_t v) { lv_obj_set_y((lv_obj_t *)o, v); }
static void reveal_done(lv_anim_t *a) { lv_obj_delete((lv_obj_t *)a->var); }

static void finish(void)
{
    if (!active) return;
    active = false;
    lv_timer_delete(b.timer);
    lv_obj_delete(b.layer);
    lv_obj_t *line = ui_box(lv_layer_top());
    lv_obj_set_size(line, DCC_UI_W, 2);
    lv_obj_set_style_bg_color(line, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(line, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_shadow_width(line, 14, 0);
    lv_obj_set_style_shadow_opa(line, LV_OPA_60, 0);
    lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, line);
    lv_anim_set_exec_cb(&a, reveal_y);
    lv_anim_set_values(&a, 0, DCC_UI_H);
    lv_anim_set_duration(&a, 450);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&a, reveal_done);
    lv_anim_start(&a);
    if (b.done) b.done();
}

static void frame(lv_timer_t *tm)
{
    (void)tm;
    int32_t t = (int32_t)(lv_tick_get() - b.t0);

    /* scan line sweeps down once */
    int32_t sp = ease_out(clamp01k(t, 0, 1100));
    lv_obj_set_y(b.scan, -8 + sp * 492 / 1000);
    set_opa(b.scan, t < 1100 ? 1000 : 1000 - clamp01k(t, 1100, 200));

    for (int i = 0; i < 4; i++) fade_in(b.corner[i], t, 120 + i * 60);
    fade_in(b.top_l, t, 350);
    fade_in(b.top_r, t, 420);

    /* logo ring draws itself, with a soft wide "glow" arc under it */
    int32_t rp = ease_out(clamp01k(t, 300, 1400));
    lv_arc_set_angles(b.ring, 0, (lv_value_precise_t)(rp * 360 / 1000));
    lv_arc_set_angles(b.ring_glow, 0, (lv_value_precise_t)(rp * 360 / 1000));

    /* dashed inner ring fades in and spins */
    int32_t rot = (t * 360 / 3200) % 360;
    for (int i = 0; i < N_DASH; i++) {
        lv_arc_set_rotation(b.dash[i], (int32_t)(270 + rot + i * (360 / N_DASH)) % 360);
        fade_in(b.dash[i], t, 600);
    }

    /* LED ticks light one after another */
    int lit = t < 900 ? 0 : (t - 900) / 55 + 1;
    if (lit > N_TICKS) lit = N_TICKS;
    if (lit != b.ticks_lit) {
        ui_seg_ring_set(&b.ticks, lit, C_ACCENT, C_ACCENT, N_TICKS, 0x1A2230);
        b.ticks_lit = lit;
    }
    fade_in(b.hub, t, 500);
    fade_in(b.needle, t, 2300);
    fade_in(b.pin, t, 2300);

    /* wordmark: letters slide together */
    int32_t wp = ease_out(clamp01k(t, 2000, 800));
    lv_obj_set_style_text_letter_space(b.word, 32 - wp * 21 / 1000, 0);
    set_opa(b.word, wp);
    fade_in(b.tag, t, 2700);

    /* progress segments */
    int segs = t < 1100 ? 0 : (t - 1100) / 95 + 1;
    if (segs > N_SEGS) segs = N_SEGS;
    for (int i = b.segs_lit; i < segs; i++) lv_obj_set_style_bg_color(b.seg[i], lv_color_hex(C_ACCENT), 0);
    b.segs_lit = segs;

    fade_in(b.log[0], t, 1300);
    fade_in(b.log[1], t, 1900);
    if (t >= 2500 && dcc_model()->connected) {  /* truthful: only says OK once the PC app answered */
        lv_label_set_text(b.link_val, "OK");
        lv_obj_set_style_text_color(b.link_val, lv_color_hex(C_ACCENT), 0);
    }
    fade_in(b.log[2], t, 2500);
    fade_in(b.ready, t, 3500);

    /* flash, then the boot graphics fade to black. The layer itself never goes translucent: a
     * translucent full-screen layer makes LVGL blend all 800x480 px of both screens every frame,
     * which is what made the hand-off stutter. Small objects fading over solid black is cheap. */
    int32_t fl = t < 4300 ? 0 : (t < 4400 ? clamp01k(t, 4300, 100) : 1000 - clamp01k(t, 4400, 300));
    set_opa(b.flash, fl * 28 / 100);
    if (t >= 4450) {
        int32_t k = 1000 - clamp01k(t, 4450, 300);
        uint32_t n = lv_obj_get_child_count(b.layer);
        for (uint32_t i = 0; i < n; i++) {
            lv_obj_t *c = lv_obj_get_child(b.layer, (int32_t)i);
            if (c == b.flash || c == b.scan) continue;
            if (lv_obj_get_style_opa(c, 0) > (lv_opa_t)(k * 255 / 1000)) set_opa(c, k);
        }
    }
    if (t >= T_END) finish();
}

static void skip_cb(lv_event_t *e) { (void)e; finish(); }

void ui_boot_start(lv_obj_t *scr, void (*done)(void))
{
    b.done = done;
    b.ticks_lit = b.segs_lit = -1;
    b.layer = ui_box(scr);
    lv_obj_set_size(b.layer, DCC_UI_W, DCC_UI_H);
    lv_obj_set_style_bg_color(b.layer, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(b.layer, LV_OPA_COVER, 0);
    lv_obj_add_flag(b.layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b.layer, skip_cb, LV_EVENT_CLICKED, NULL);

    b.corner[0] = corner(24, 24, LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_TOP);
    b.corner[1] = corner(DCC_UI_W - 50, 24, LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_TOP);
    b.corner[2] = corner(24, DCC_UI_H - 50, LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_BOTTOM);
    b.corner[3] = corner(DCC_UI_W - 50, DCC_UI_H - 50, LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_BOTTOM);

    b.top_l = hud_label(b.layer, &dcc_hud_12, C_DIM, "FW 1.0 \xC2\xB7 ESP32-P4", 2);
    lv_obj_set_pos(b.top_l, 62, 30);
    b.top_r = hud_label(b.layer, &dcc_hud_12, C_DIM, "800 \xC3\x97 480 \xC2\xB7 60 FPS", 2);
    lv_obj_align(b.top_r, LV_ALIGN_TOP_RIGHT, -62, 30);

    b.ring_glow = arc_obj(b.layer, 214, 8, C_ACCENT, LV_OPA_20);
    b.ring = arc_obj(b.layer, 214, 2, C_ACCENT, LV_OPA_COVER);
    for (int i = 0; i < N_DASH; i++) {
        b.dash[i] = arc_obj(b.layer, 184, 3, 0x24405A, LV_OPA_COVER);
        lv_arc_set_angles(b.dash[i], 0, 360 / N_DASH - 22);
        lv_obj_set_style_arc_rounded(b.dash[i], false, LV_PART_INDICATOR);
        lv_obj_set_style_opa(b.dash[i], 0, 0);
    }
    ui_seg_ring_create(&b.ticks, b.layer, CX, CY, 64, 76, N_TICKS, 0, 360 - 360 / N_TICKS, 5);

    b.hub = ui_box(b.layer);
    lv_obj_set_size(b.hub, 96, 96);
    lv_obj_set_pos(b.hub, CX - 48, CY - 48);
    lv_obj_set_style_radius(b.hub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b.hub, lv_color_hex(0x0B1016), 0);
    lv_obj_set_style_bg_opa(b.hub, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b.hub, lv_color_hex(0x2C3A4C), 0);
    lv_obj_set_style_border_width(b.hub, 2, 0);
    lv_obj_set_style_opa(b.hub, 0, 0);
    static lv_point_precise_t np[2] = { { CX, CY }, { CX, CY - 40 } };
    b.needle = lv_line_create(b.layer);
    lv_line_set_points(b.needle, np, 2);
    lv_obj_set_style_line_width(b.needle, 5, 0);
    lv_obj_set_style_line_rounded(b.needle, true, 0);
    lv_obj_set_style_line_color(b.needle, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_opa(b.needle, 0, 0);
    b.pin = ui_dot(b.layer, C_ACCENT, false);
    lv_obj_set_size(b.pin, 13, 13);
    lv_obj_set_pos(b.pin, CX - 6, CY - 6);
    lv_obj_set_style_opa(b.pin, 0, 0);

    b.word = hud_label(b.layer, &dcc_hud_46, 0xF2F7FC, "DESKCC", 32);
    lv_obj_set_width(b.word, DCC_UI_W);
    lv_obj_set_style_text_align(b.word, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(b.word, 0, 282);
    b.tag = hud_label(b.layer, &dcc_hud_12, C_ACCENT, "COMMAND CENTER", 7);
    lv_obj_set_width(b.tag, DCC_UI_W);
    lv_obj_set_style_text_align(b.tag, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(b.tag, 0, 344);

    for (int i = 0; i < N_SEGS; i++) {
        lv_obj_t *s = ui_box(b.layer);
        lv_obj_set_size(s, 6, 6);
        lv_obj_set_pos(s, 305 + i * 8, 378);
        lv_obj_set_style_bg_color(s, lv_color_hex(0x1A2230), 0);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
        b.seg[i] = s;
    }

    b.log[0] = log_line(398, "DISPLAY", "OK", C_ACCENT);
    b.log[1] = log_line(416, "CONTROLS", "OK", C_ACCENT);
    b.log[2] = log_line(434, "PC LINK", "SEARCHING", C_ORANGE);
    b.ready = hud_label(b.layer, &dcc_hud_12, C_ACCENT, LV_SYMBOL_OK " READY", 3);
    lv_obj_align(b.ready, LV_ALIGN_TOP_RIGHT, -62, 434);

    b.scan = ui_box(b.layer);
    lv_obj_set_size(b.scan, DCC_UI_W, 2);
    lv_obj_set_style_bg_color(b.scan, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_bg_opa(b.scan, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(b.scan, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_shadow_width(b.scan, 18, 0);
    lv_obj_set_style_shadow_spread(b.scan, 2, 0);
    lv_obj_set_style_shadow_opa(b.scan, LV_OPA_70, 0);

    b.flash = ui_box(b.layer);
    lv_obj_set_size(b.flash, DCC_UI_W, DCC_UI_H);
    lv_obj_set_style_bg_color(b.flash, lv_color_hex(C_ACCENT), 0);
    lv_obj_set_style_bg_opa(b.flash, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(b.flash, 0, 0);
    lv_obj_remove_flag(b.flash, LV_OBJ_FLAG_CLICKABLE);

    active = true;
    b.t0 = lv_tick_get();
    b.timer = lv_timer_create(frame, 16, NULL);
    frame(b.timer);
}
