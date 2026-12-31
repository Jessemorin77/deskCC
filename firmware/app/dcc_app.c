#include "dcc_app.h"

#include <stdio.h>
#include <string.h>

#include "dcc_model.h"
#include "dcc_proto.h"
#include "dcc_ui.h"

/* Bounded string copy that truncates on purpose (snprintf("%s") trips -Werror=format-truncation). */
static void copy_str(char *dst, size_t cap, const char *src)
{
    size_t n = strnlen(src, cap - 1);
    memcpy(dst, src, n);
    dst[n] = 0;
}

#define LINK_TIMEOUT_MS 5000
#define LONG_PRESS_MS 500
#define UI_TICK_MS 250
#define PREDICT_MS 800 /* how long a local knob turn outranks volumes still in flight from the PC */

static const dcc_app_port_t *port;
static dcc_decoder_t dec;
static dcc_host_msg_t msg; /* large; keep off the stack */
static uint8_t tx[512];
static uint8_t tx_seq;
static uint32_t last_rx_ms, last_activity_ms, last_ui_tick_ms, idle_ms = 120000;

static struct { bool down, long_sent; uint32_t since; } btn[5];
/* The volume shown for a knob that is being turned, before the PC has confirmed it. */
static struct { bool on; uint16_t id; uint8_t vol; uint32_t at; } pred;

static uint32_t now(void) { return port->now_ms(); }
static void send(size_t n) { if (n) port->send(tx, n); }
#define SEQ (tx_seq++)

bool dcc_app_connected(void) { return dcc_model()->connected; }
void dcc_app_set_idle_ms(uint32_t ms) { idle_ms = ms; }

/* ---------------- UI callbacks -> protocol ---------------- */

static void cb_set_volume(uint16_t s, uint8_t v) { if (dcc_app_connected()) send(dcc_enc_set_volume(SEQ, s, v, tx, sizeof tx)); }
static void cb_toggle_mute(uint16_t s) { if (dcc_app_connected()) send(dcc_enc_toggle_mute(SEQ, s, tx, sizeof tx)); }
static void cb_media(uint8_t c) { if (dcc_app_connected()) send(dcc_enc_media(SEQ, c, tx, sizeof tx)); }
static void cb_shortcut(uint8_t id) { if (dcc_app_connected()) send(dcc_enc_shortcut(SEQ, id, tx, sizeof tx)); }
void dcc_app_deck_press(uint8_t id) { if (dcc_app_connected()) send(dcc_enc_deck(SEQ, id, tx, sizeof tx)); }
static void cb_mic(void) { if (dcc_app_connected()) send(dcc_enc_mic_toggle(SEQ, tx, sizeof tx)); }
static void cb_tab(uint8_t t) { if (dcc_app_connected()) send(dcc_enc_tab(SEQ, t, tx, sizeof tx)); }
static void cb_activity(void) { last_activity_ms = now(); }

static const dcc_ui_cbs_t ui_cbs = {
    .set_volume = cb_set_volume, .toggle_mute = cb_toggle_mute, .media = cb_media, .shortcut = cb_shortcut,
    .deck = dcc_app_deck_press,
    .mic_toggle = cb_mic, .tab_changed = cb_tab, .user_activity = cb_activity,
};

/* ---------------- protocol -> model/UI ---------------- */

static void set_connected(bool c)
{
    dcc_model_t *m = dcc_model();
    if (m->connected == c) return;
    m->connected = c;
    if (!c) {
        m->profile[0] = 0;
        m->obs_flags = 0; /* don't claim to be recording when we can't know */
        dcc_ui_set_ambient(false);
    }
    dcc_ui_refresh_status();
}

static void apply(const dcc_host_msg_t *h)
{
    dcc_model_t *m = dcc_model();
    uint32_t t = now();
    switch (h->type) {
    case DCC_H_HELLO:
        copy_str(m->host, sizeof m->host, h->u.hello.host.s);
        m->have_knobs = false; /* an older PC app never sends these */
        m->knob_step = 0;
        pred.on = false;
        m->obs_flags = 0;
        set_connected(true);
        send(dcc_enc_hello(SEQ, port->fw_version, port->hw_name, tx, sizeof tx));
        break;
    case DCC_H_STATS:
        dcc_model_push_stats(&h->u.stats);
        dcc_ui_refresh_stats();
        break;
    case DCC_H_SESSIONS:
        m->session_count = h->u.sessions.count;
        memcpy(m->sessions, h->u.sessions.items, sizeof(dcc_session_t) * h->u.sessions.count);
        dcc_ui_refresh_sessions();
        break;
    case DCC_H_KNOBS:
        m->have_knobs = true;
        m->knob_step = h->u.knobs.step;
        m->knob_id[0] = h->u.knobs.left;
        m->knob_id[1] = h->u.knobs.right;
        dcc_ui_refresh_sessions();
        break;
    case DCC_H_DECK:
        m->deck_count = h->u.deck.count;
        memcpy(m->deck, h->u.deck.items, sizeof m->deck[0] * h->u.deck.count);
        dcc_ui_refresh_deck();
        break;
    case DCC_H_OBS:
        m->obs_flags = h->u.obs.flags;
        m->obs_rec_s = h->u.obs.record_s;
        m->obs_rx_ms = t;
        dcc_ui_refresh_obs(t);
        break;
    case DCC_H_NOTICE:
        dcc_ui_notice(h->u.notice.text.s, t);
        break;
    case DCC_H_SLEEP:
        dcc_app_set_idle_ms(h->u.sleep.after_s * 1000u);
        last_activity_ms = t; /* count from the moment it was set */
        if (!idle_ms && dcc_ui_is_ambient()) dcc_ui_set_ambient(false);
        break;
    case DCC_H_NOW_PLAYING: {
        const dcc_now_playing_t *n = &h->u.now_playing;
        /* Routine re-sync of the song that is already running: positions are whole seconds, so keep
         * our own clock unless it is really off. Otherwise the time would hop back and forth. */
        int32_t off = (int32_t)dcc_model_np_pos(t) - (int32_t)n->pos_s;
        bool keep = n->state == DCC_PLAY_PLAYING && m->np.state == DCC_PLAY_PLAYING && n->art_id == m->np.art_id &&
                    n->dur_s == m->np.dur_s && !strcmp(n->title.s, m->np.title.s) && off >= -1 && off <= 1;
        uint16_t pos = m->np.pos_s;
        m->np = *n;
        if (keep) m->np.pos_s = pos;
        else m->np_rx_ms = t;
        if (m->np.art_id == 0 || m->np.state == DCC_PLAY_NONE) {
            for (int s = 0; s < 2; s++) {
                if (m->art[s].complete) {
                    m->art[s].complete = false;
                    dcc_ui_refresh_art((uint8_t)s);
                }
            }
        }
        dcc_ui_refresh_now_playing(t);
        break;
    }
    case DCC_H_ART_BEGIN: {
        uint8_t s = h->u.art_begin.slot;
        if (s > 1 || h->u.art_begin.format != DCC_ART_FMT_RGB565) break; /* JPEG path: P4 hardware decoder, later */
        dcc_art_t *a = &m->art[s];
        uint32_t need = (uint32_t)h->u.art_begin.width * h->u.art_begin.height * 2;
        if (need > a->cap || need != h->u.art_begin.total_len) break;
        a->art_id = h->u.art_begin.art_id;
        a->w = h->u.art_begin.width;
        a->h = h->u.art_begin.height;
        a->total = need;
        a->received = 0;
        a->complete = false;
        break;
    }
    case DCC_H_ART_CHUNK: {
        uint8_t s = h->u.art_chunk.slot;
        if (s > 1) break;
        dcc_art_t *a = &m->art[s];
        if (h->u.art_chunk.art_id != a->art_id || a->complete) break;
        if ((uint64_t)h->u.art_chunk.offset + h->u.art_chunk.len > a->total) break;
        memcpy(a->buf + h->u.art_chunk.offset, h->u.art_chunk.data, h->u.art_chunk.len);
        a->received += h->u.art_chunk.len;
        if (a->received >= a->total) {
            a->complete = true;
            dcc_ui_refresh_art(s);
        }
        break;
    }
    case DCC_H_PROFILE:
        copy_str(m->profile, sizeof m->profile, h->u.profile.name.s);
        dcc_ui_refresh_status();
        break;
    case DCC_H_SHORTCUTS:
        m->shortcut_count = h->u.shortcuts.count;
        memcpy(m->shortcuts, h->u.shortcuts.items, sizeof(dcc_shortcut_t) * h->u.shortcuts.count);
        dcc_ui_refresh_shortcuts();
        break;
    case DCC_H_HUD: {
        /* While the knob is turning, answers to earlier clicks are still arriving: keep showing
         * where the knob is now. dcc_app_tick() settles on the PC's value afterwards. */
        uint8_t v = pred.on && pred.id == h->u.hud.session_id ? pred.vol : h->u.hud.volume;
        dcc_ui_show_hud(h->u.hud.name.s, v, v, h->u.hud.flags & DCC_SF_MUTED, t);
        break;
    }
    case DCC_H_MIC:
        m->mic_muted = h->u.mic.muted;
        dcc_ui_refresh_status();
        break;
    case DCC_H_SET_TAB:
        if (dcc_ui_is_ambient()) dcc_ui_set_ambient(false);
        dcc_ui_set_tab(h->u.set_tab.tab);
        last_activity_ms = t;
        break;
    case DCC_H_TIME:
        m->time_unix = h->u.time.unix_time;
        m->time_rx_ms = t;
        break;
    case DCC_H_PING:
        send(dcc_enc_pong(SEQ, h->u.ping.nonce, tx, sizeof tx));
        break;
    }
}

static void on_frame(uint8_t type, uint8_t seq, const uint8_t *body, uint16_t len, void *user)
{
    (void)user;
    if (!dcc_host_decode(type, seq, body, len, &msg)) return;
    last_rx_ms = now();
    if (!dcc_model()->connected && type != DCC_H_HELLO) return; /* wait for a handshake */
    apply(&msg);
}

/* ---------------- public ---------------- */

void dcc_app_init(const dcc_app_port_t *p)
{
    port = p;
    dcc_model_init();
    dcc_decoder_init(&dec, on_frame, NULL);
    dcc_ui_init(&ui_cbs);
    last_activity_ms = now();
}

void dcc_app_rx(const uint8_t *data, size_t len) { dcc_decoder_push(&dec, data, len); }

void dcc_app_link_down(void) { set_connected(false); }

void dcc_app_activity(void)
{
    last_activity_ms = now();
}

static bool wake(void)
{
    last_activity_ms = now();
    if (dcc_ui_is_ambient()) {
        dcc_ui_set_ambient(false);
        return true;
    }
    return false;
}

static void show_session_hud(const dcc_session_t *s, uint8_t from, uint8_t volume, uint32_t t)
{
    const char *dash = strstr(s->name.s, " - ");
    const char *name = (s->flags & DCC_SF_MASTER) ? "Master volume" : (s->flags & DCC_SF_MIC) ? "Microphone"
                       : dash ? dash + 3 : s->name.s;
    dcc_ui_show_hud(name, volume, from, s->flags & DCC_SF_MUTED, t);
}

/* Show the new volume right away; the PC's answer takes tens of milliseconds. */
static void predict_rotate(uint8_t source, int8_t detents)
{
    dcc_model_t *m = dcc_model();
    if (source > DCC_SRC_KNOB_R || !m->have_knobs || !m->knob_step) return;
    const dcc_session_t *s = dcc_model_session_by_knob(source == DCC_SRC_KNOB_L ? DCC_KNOB_LEFT : DCC_KNOB_RIGHT);
    if (!s) return;
    uint32_t t = now();
    uint8_t from = pred.on && pred.id == s->id ? pred.vol : s->volume;
    int v = from + detents * m->knob_step;
    pred.on = true;
    pred.id = s->id;
    pred.vol = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    pred.at = t;
    show_session_hud(s, from, pred.vol, t);
}

static void settle_prediction(uint32_t t)
{
    if (!pred.on || t - pred.at < PREDICT_MS) return;
    pred.on = false;
    const dcc_session_t *s = dcc_model_session_by_id(pred.id);
    if (s && s->volume != pred.vol && dcc_ui_hud_visible()) show_session_hud(s, pred.vol, s->volume, t);
}

void dcc_app_rotate(uint8_t source, int8_t detents)
{
    last_activity_ms = now();
    if (dcc_app_connected()) send(dcc_enc_input(SEQ, source, DCC_KIND_ROTATE, detents, tx, sizeof tx));
    else if (port->fallback_input) port->fallback_input(source, DCC_KIND_ROTATE, detents);
    if (dcc_app_connected()) predict_rotate(source, detents);
    wake(); /* after the HUD is up, so the screen saver gives way straight to it */
}

void dcc_app_button(uint8_t source, bool down)
{
    if (source > 4) return;
    if (down && wake()) { btn[source].down = false; return; } /* first press only wakes the screen */
    if (down == btn[source].down) return;
    btn[source].down = down;
    uint8_t kind = down ? DCC_KIND_PRESS : DCC_KIND_RELEASE;
    if (down) { btn[source].since = now(); btn[source].long_sent = false; }
    if (dcc_app_connected()) send(dcc_enc_input(SEQ, source, kind, 0, tx, sizeof tx));
    else if (port->fallback_input && !down && !btn[source].long_sent) port->fallback_input(source, DCC_KIND_PRESS, 0);
}

void dcc_app_tick(void)
{
    uint32_t t = now();
    dcc_model_t *m = dcc_model();
    for (uint8_t s = 0; s < 5; s++) {
        if (btn[s].down && !btn[s].long_sent && t - btn[s].since >= LONG_PRESS_MS) {
            btn[s].long_sent = true;
            if (dcc_app_connected()) send(dcc_enc_input(SEQ, s, DCC_KIND_LONG, 0, tx, sizeof tx));
            else if (port->fallback_input) port->fallback_input(s, DCC_KIND_LONG, 0);
        }
    }
    if (m->connected && t - last_rx_ms > LINK_TIMEOUT_MS) set_connected(false);
    /* Not connected: announce ourselves every second. If the PC's hello was lost (e.g. the board
     * reset as the port opened), the PC answers this with a fresh hello and full state. */
    static uint32_t last_announce_ms;
    if (!m->connected && t - last_announce_ms >= 1000) {
        last_announce_ms = t;
        send(dcc_enc_hello(SEQ, port->fw_version, port->hw_name, tx, sizeof tx));
    }
    if (m->connected && !dcc_ui_is_ambient() && idle_ms && t - last_activity_ms > idle_ms) dcc_ui_set_ambient(true);
    settle_prediction(t);
    if (t - last_ui_tick_ms >= UI_TICK_MS) {
        last_ui_tick_ms = t;
        dcc_ui_tick(t);
    }
}
