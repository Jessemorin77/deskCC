/* Checks the device app + UI against a fake clock and a fake PC, without a window.
 * Labels and bars are found by walking the screen, so this sees what a person would see. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dcc_app.h"
#include "dcc_model.h"
#include "dcc_proto.h"
#include "dcc_ui.h"
#include "lvgl.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static uint32_t clock_ms = 1000;
static uint32_t now_ms(void) { return clock_ms; }
static long px_drawn;
static uint8_t last_sent[64];
static size_t last_sent_n;

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    (void)px;
    px_drawn += lv_area_get_size(a);
    lv_display_flush_ready(d);
}
static void on_send(const uint8_t *b, size_t n) { last_sent_n = n < sizeof last_sent ? n : sizeof last_sent; memcpy(last_sent, b, last_sent_n); }

/* ---- fake PC ---- */
static uint8_t body[1024];
static size_t bn;
static void b8(unsigned v) { body[bn++] = (uint8_t)v; }
static void b16(unsigned v) { b8(v); b8(v >> 8); }
static void b32(uint32_t v) { b16(v); b16(v >> 16); }
static void bstr(const char *s) { b8((unsigned)strlen(s)); memcpy(body + bn, s, strlen(s)); bn += strlen(s); }
static void pc(uint8_t type)
{
    static uint8_t wire[2048];
    size_t n = dcc_frame_encode(type, 0, body, bn, wire, sizeof wire);
    bn = 0;
    dcc_app_rx(wire, n);
}
static void pc_sessions(unsigned discord)
{
    b8(2);
    b16(1); b8(DCC_SF_MASTER); b8(40); b8(DCC_KNOB_LEFT); bstr("Master");
    b16(7); b8(0); b8(discord); b8(DCC_KNOB_RIGHT); bstr("discord.exe - Discord");
    pc(DCC_H_SESSIONS);
}
static void pc_song(unsigned pos, unsigned dur)
{
    b8(DCC_PLAY_PLAYING); b16(pos); b16(dur); b32(9); bstr("Song"); bstr("Artist"); bstr("Album"); bstr("Spotify");
    pc(DCC_H_NOW_PLAYING);
}
static void pc_hud(unsigned vol) { b16(7); b8(vol); b8(0); bstr("Discord"); pc(DCC_H_HUD); }

static void pc_deck(unsigned rec_flags)
{
    b8(2);
    b8(0); b8(rec_flags); b8(8); b8(2); bstr("Record");
    b8(5); b8(0); b8(4); b8(5); bstr("Mute Discord");
    pc(DCC_H_DECK);
}
static void pc_obs(unsigned flags, unsigned s) { b8(flags); b32(s); pc(DCC_H_OBS); }

static void run(uint32_t ms) /* the firmware's main loop, 5 ms per pass */
{
    for (uint32_t end = clock_ms + ms; clock_ms < end; clock_ms += 5) {
        dcc_app_tick();
        lv_timer_handler();
        if (clock_ms % 2000 < 5) { b32(1); pc(DCC_H_PING); }
    }
}

/* ---- what is on screen ---- */
static bool shown(lv_obj_t *o)
{
    for (; o; o = lv_obj_get_parent(o)) if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    return true;
}
static bool find_text(lv_obj_t *o, const char *t)
{
    if (lv_obj_check_type(o, &lv_label_class) && shown(o) && !strcmp(lv_label_get_text(o), t)) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) if (find_text(lv_obj_get_child(o, (int32_t)i), t)) return true;
    return false;
}
static bool on_screen(const char *t) { return find_text(lv_screen_active(), t); }
LV_FONT_DECLARE(dcc_hud_104);
static lv_obj_t *find_big(lv_obj_t *o) /* the HUD's number is the only label in the largest font */
{
    if (lv_obj_check_type(o, &lv_label_class) && lv_obj_get_style_text_font(o, 0) == &dcc_hud_104) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *f = find_big(lv_obj_get_child(o, (int32_t)i));
        if (f) return f;
    }
    return NULL;
}
static int hud_number(void) { lv_obj_t *l = find_big(lv_screen_active()); return shown(l) ? atoi(lv_label_get_text(l)) : -1; }
static lv_obj_t *label_with(lv_obj_t *o, const char *t)
{
    if (lv_obj_check_type(o, &lv_label_class) && shown(o) && !strcmp(lv_label_get_text(o), t)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *f = label_with(lv_obj_get_child(o, (int32_t)i), t);
        if (f) return f;
    }
    return NULL;
}
static int max_bar_pct(lv_obj_t *o) /* fullest visible song bar */
{
    int best = 0;
    if (lv_obj_check_type(o, &lv_bar_class) && shown(o)) best = (int)(lv_bar_get_value(o) * 100 / lv_bar_get_max_value(o));
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        int v = max_bar_pct(lv_obj_get_child(o, (int32_t)i));
        if (v > best) best = v;
    }
    return best;
}
static void set_clock(unsigned h, unsigned m) { b32(1800000000u / 86400 * 86400 + h * 3600 + m * 60); b16(0); pc(DCC_H_TIME); run(300); }

static void check_song_bar(const char *where)
{
    int worst = 0;
    for (int i = 0; i < 40; i++) { /* the PC re-sends at awkward moments between UI ticks */
        run(115);
        clock_ms += 3;
        pc_song(20 + (unsigned)i / 8, 200);
        int v = max_bar_pct(lv_screen_active());
        if (v > worst) worst = v;
    }
    printf("%s: song bar peaked at %d%% (song is at 10-13%%)\n", where, worst);
    CHECK(worst >= 9 && worst <= 14);
}

int main(void)
{
    lv_init();
    lv_tick_set_cb(now_ms);
    lv_display_t *d = lv_display_create(DCC_UI_W, DCC_UI_H);
    static uint8_t fb[DCC_UI_W * 60 * 2];
    lv_display_set_buffers(d, fb, NULL, sizeof fb, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    static const dcc_app_port_t port = { .send = on_send, .now_ms = now_ms, .fw_version = "t", .hw_name = "t" };
    dcc_app_init(&port);
    dcc_app_set_idle_ms(0);
    b8(1); bstr("PC"); pc(DCC_H_HELLO);
    pc_sessions(50);
    b8(2); b16(1); b16(7); pc(DCC_H_KNOBS);
    pc_song(20, 200);

    /* 12-hour clock, on the status bar and the screen saver */
    set_clock(20, 5); CHECK(on_screen("8:05 PM"));
    set_clock(0, 7); CHECK(on_screen("12:07 AM"));
    set_clock(12, 0); CHECK(on_screen("12:00 PM"));
    dcc_ui_set_ambient(true);
    set_clock(20, 5); CHECK(on_screen("8:05") && on_screen("PM"));
    check_song_bar("screen saver");
    dcc_ui_set_ambient(false);
    check_song_bar("home");

    /* a turn shows on the very next frame, before the PC has answered */
    run(500);
    dcc_app_rotate(DCC_SRC_KNOB_R, 1);
    CHECK(dcc_ui_hud_visible() && on_screen("DISCORD"));
    run(200);
    CHECK(hud_number() == 52);

    /* fast spin: late answers must not pull the number back; count what each frame redraws */
    long full = (long)DCC_UI_W * DCC_UI_H;
    px_drawn = 0;
    int prev = 52, back = 0;
    for (int i = 1; i <= 10; i++) {
        dcc_app_rotate(DCC_SRC_KNOB_R, 1);
        run(40);
        if (i > 3) { pc_hud(52 + 2 * (unsigned)(i - 3)); pc_sessions(52 + 2 * (unsigned)(i - 3)); }
        if (hud_number() < prev) back++;
        prev = hud_number();
    }
    double frames = 400.0 / LV_DEF_REFR_PERIOD;
    printf("fast spin: %.0f%% of the screen redrawn per frame\n", 100.0 * px_drawn / frames / full);
    CHECK(px_drawn / frames < full * 0.15);
    CHECK(!back);
    run(200);
    CHECK(hud_number() == 72);
    pc_hud(72); pc_sessions(72);

    /* the PC has the last word (something else changed the volume meanwhile) */
    dcc_app_rotate(DCC_SRC_KNOB_R, 1);
    pc_sessions(60);
    run(1100);
    CHECK(hud_number() == 60);

    /* the HUD closes and the tab behind it has caught up */
    run(1500);
    CHECK(!dcc_ui_hud_visible() && on_screen("60"));

    /* a PC app that never sends Knobs still works: no guess, the PC's answer opens the HUD */
    b8(1); bstr("PC"); pc(DCC_H_HELLO);
    dcc_app_rotate(DCC_SRC_KNOB_R, 1);
    CHECK(!dcc_ui_hud_visible());
    pc_hud(62);
    CHECK(hud_number() == 62);

    /* sleep timer from the app's settings */
    run(1600);
    b16(60); pc(DCC_H_SLEEP);
    run(59000); CHECK(!dcc_ui_is_ambient());
    run(1500); CHECK(dcc_ui_is_ambient());
    dcc_app_rotate(DCC_SRC_KNOB_R, 1); CHECK(!dcc_ui_is_ambient());
    run(59000); CHECK(!dcc_ui_is_ambient());
    run(1500); CHECK(dcc_ui_is_ambient());
    b16(0); pc(DCC_H_SLEEP); CHECK(!dcc_ui_is_ambient()); /* switched off while asleep */
    run(300000); CHECK(!dcc_ui_is_ambient());

    /* button screen and recording light */
    dcc_ui_set_tab(DCC_TAB_DECK);
    pc_deck(DCC_DF_DIM);
    run(50);
    CHECK(on_screen("Record") && on_screen("Mute Discord"));
    lv_obj_send_event(lv_obj_get_parent(label_with(lv_screen_active(), "Mute Discord")), LV_EVENT_CLICKED, NULL);
    CHECK(last_sent_n > 5 && last_sent[1] == DCC_D_ACTION);
    static uint8_t want[64];
    size_t wn = 0;
    for (int seq = 0; seq < 256 && !wn; seq++) { /* the press names button 5; the sequence number is unknown here */
        size_t n = dcc_enc_deck((uint8_t)seq, 5, want, sizeof want);
        if (n == last_sent_n && !memcmp(want, last_sent, n)) wn = n;
    }
    CHECK(wn);
    pc_deck(DCC_DF_ON); pc_obs(DCC_OF_CONNECTED | DCC_OF_RECORDING, 58);
    run(300);
    CHECK(on_screen("REC 0:58") && on_screen("0:58") && !on_screen("Record"));
    run(3000);
    CHECK(on_screen("REC 1:01"));
    pc_obs(DCC_OF_CONNECTED | DCC_OF_RECORDING | DCC_OF_PAUSED, 61);
    run(5000);
    CHECK(on_screen("PAUSED 1:01"));
    dcc_ui_set_ambient(true);
    pc_obs(DCC_OF_CONNECTED | DCC_OF_RECORDING, 3725);
    run(300);
    CHECK(on_screen("REC 1:02:05"));
    pc_deck(0); pc_obs(DCC_OF_CONNECTED, 0); /* stopped while asleep */
    dcc_ui_set_ambient(false);
    run(300);
    CHECK(on_screen("Record") && !on_screen("REC 1:02:05"));
    bstr("Recording saved"); pc(DCC_H_NOTICE);
    CHECK(on_screen("Recording saved"));
    run(4000);
    CHECK(!on_screen("Recording saved"));

    printf(failures ? "UI tests: %d FAILED\n" : "UI tests: all passed\n", failures);
    return failures != 0;
}
