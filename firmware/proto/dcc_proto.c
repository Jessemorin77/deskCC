#include "dcc_proto.h"

#include <string.h>

uint16_t dcc_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

size_t dcc_cobs_encode(const uint8_t *in, size_t len, uint8_t *out)
{
    size_t code_idx = 0, o = 1;
    uint8_t code = 1;
    for (size_t i = 0; i < len; i++) {
        if (in[i] == 0) {
            out[code_idx] = code;
            code_idx = o++;
            code = 1;
        } else {
            out[o++] = in[i];
            if (++code == 0xFF) {
                out[code_idx] = code;
                code_idx = o++;
                code = 1;
            }
        }
    }
    out[code_idx] = code;
    return o;
}

long dcc_cobs_decode(const uint8_t *in, size_t len, uint8_t *out)
{
    size_t i = 0, o = 0;
    while (i < len) {
        uint8_t code = in[i];
        if (code == 0 || i + code > len) return -1;
        for (size_t k = 1; k < code; k++) {
            if (in[i + k] == 0) return -1;
            out[o++] = in[i + k];
        }
        i += code;
        if (code < 0xFF && i < len) out[o++] = 0;
    }
    return (long)o;
}

size_t dcc_frame_encode(uint8_t type, uint8_t seq, const uint8_t *body, size_t body_len, uint8_t *out, size_t out_cap)
{
    static uint8_t raw[DCC_MAX_RAW];
    if (body_len > DCC_MAX_BODY) return 0;
    size_t raw_len = 4 + body_len + 2;
    size_t need = raw_len + raw_len / 254 + 2;
    if (out_cap < need) return 0;
    raw[0] = type;
    raw[1] = seq;
    raw[2] = (uint8_t)(body_len & 0xFF);
    raw[3] = (uint8_t)(body_len >> 8);
    if (body_len) memcpy(raw + 4, body, body_len);
    uint16_t crc = dcc_crc16(raw, 4 + body_len);
    raw[4 + body_len] = (uint8_t)(crc & 0xFF);
    raw[5 + body_len] = (uint8_t)(crc >> 8);
    size_t n = dcc_cobs_encode(raw, raw_len, out);
    out[n++] = 0;
    return n;
}

void dcc_decoder_init(dcc_decoder_t *d, dcc_frame_cb cb, void *user)
{
    memset(d, 0, sizeof(*d));
    d->cb = cb;
    d->user = user;
}

static void finish_frame(dcc_decoder_t *d)
{
    long rl = dcc_cobs_decode(d->enc, d->n, d->raw);
    if (rl < 6) { d->errors++; return; }
    uint16_t len = (uint16_t)(d->raw[2] | (d->raw[3] << 8));
    if (len > DCC_MAX_BODY || (size_t)rl != (size_t)len + 6) { d->errors++; return; }
    uint16_t crc = (uint16_t)(d->raw[4 + len] | (d->raw[5 + len] << 8));
    if (dcc_crc16(d->raw, 4 + (size_t)len) != crc) { d->errors++; return; }
    if (d->cb) d->cb(d->raw[0], d->raw[1], d->raw + 4, len, d->user);
}

void dcc_decoder_push(dcc_decoder_t *d, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (b == 0) {
            if (d->overflow) d->errors++;
            else if (d->n) finish_frame(d);
            d->n = 0;
            d->overflow = false;
        } else if (d->n < sizeof(d->enc)) {
            d->enc[d->n++] = b;
        } else {
            d->overflow = true;
        }
    }
}

/* ---- body reader ---- */
typedef struct { const uint8_t *b; uint16_t len, i; bool ok; } rd_t;

static uint8_t r_u8(rd_t *r) { if (r->i + 1 > r->len) { r->ok = false; return 0; } return r->b[r->i++]; }
static uint16_t r_u16(rd_t *r) { uint16_t lo = r_u8(r), hi = r_u8(r); return (uint16_t)(lo | (hi << 8)); }
static uint32_t r_u32(rd_t *r) { uint32_t a = r_u16(r), b = r_u16(r); return a | (b << 16); }
static void r_str(rd_t *r, dcc_str_t *s)
{
    uint8_t n = r_u8(r);
    if (!r->ok || r->i + n > r->len) { r->ok = false; s->len = 0; s->s[0] = 0; return; }
    memcpy(s->s, r->b + r->i, n);
    s->s[n] = 0;
    s->len = n;
    r->i += n;
}

bool dcc_host_decode(uint8_t type, uint8_t seq, const uint8_t *body, uint16_t len, dcc_host_msg_t *m)
{
    rd_t r = { body, len, 0, true };
    memset(m, 0, sizeof(*m));
    m->type = type;
    m->seq = seq;
    switch (type) {
    case DCC_H_HELLO: m->u.hello.proto = r_u8(&r); r_str(&r, &m->u.hello.host); break;
    case DCC_H_STATS: {
        dcc_stats_t *s = &m->u.stats;
        s->cpu_pct = r_u8(&r); s->ram_used_mb = r_u32(&r); s->ram_total_mb = r_u32(&r);
        s->net_down_kbps = r_u32(&r); s->net_up_kbps = r_u32(&r); s->gpu_pct = r_u8(&r);
        s->cpu_temp_c = (int8_t)r_u8(&r); s->gpu_temp_c = (int8_t)r_u8(&r);
        break;
    }
    case DCC_H_SESSIONS: {
        uint8_t n = r_u8(&r);
        if (n > DCC_MAX_SESSIONS) return false;
        m->u.sessions.count = n;
        for (uint8_t k = 0; k < n && r.ok; k++) {
            dcc_session_t *s = &m->u.sessions.items[k];
            s->id = r_u16(&r); s->flags = r_u8(&r); s->volume = r_u8(&r); s->knob = r_u8(&r);
            r_str(&r, &s->name);
        }
        break;
    }
    case DCC_H_NOW_PLAYING: {
        dcc_now_playing_t *p = &m->u.now_playing;
        p->state = r_u8(&r); p->pos_s = r_u16(&r); p->dur_s = r_u16(&r); p->art_id = r_u32(&r);
        r_str(&r, &p->title); r_str(&r, &p->artist); r_str(&r, &p->album); r_str(&r, &p->source);
        break;
    }
    case DCC_H_ART_BEGIN:
        m->u.art_begin.art_id = r_u32(&r); m->u.art_begin.slot = r_u8(&r);
        m->u.art_begin.width = r_u16(&r); m->u.art_begin.height = r_u16(&r);
        m->u.art_begin.format = r_u8(&r); m->u.art_begin.total_len = r_u32(&r);
        break;
    case DCC_H_ART_CHUNK:
        m->u.art_chunk.art_id = r_u32(&r); m->u.art_chunk.slot = r_u8(&r); m->u.art_chunk.offset = r_u32(&r);
        if (r.ok) { m->u.art_chunk.data = body + r.i; m->u.art_chunk.len = (uint16_t)(len - r.i); r.i = len; }
        break;
    case DCC_H_PROFILE: r_str(&r, &m->u.profile.name); break;
    case DCC_H_SHORTCUTS: {
        uint8_t n = r_u8(&r);
        if (n > DCC_MAX_SHORTCUTS) return false;
        m->u.shortcuts.count = n;
        for (uint8_t k = 0; k < n && r.ok; k++) {
            dcc_shortcut_t *s = &m->u.shortcuts.items[k];
            s->id = r_u8(&r); s->flags = r_u8(&r); s->icon = r_u8(&r); r_str(&r, &s->label);
        }
        break;
    }
    case DCC_H_HUD:
        m->u.hud.session_id = r_u16(&r); m->u.hud.volume = r_u8(&r); m->u.hud.flags = r_u8(&r);
        r_str(&r, &m->u.hud.name);
        break;
    case DCC_H_MIC: m->u.mic.muted = r_u8(&r) != 0; break;
    case DCC_H_SET_TAB: m->u.set_tab.tab = r_u8(&r); if (m->u.set_tab.tab >= DCC_TAB_COUNT) return false; break;
    case DCC_H_TIME: m->u.time.unix_time = r_u32(&r); m->u.time.tz_offset_min = (int16_t)r_u16(&r); break;
    case DCC_H_PING: m->u.ping.nonce = r_u32(&r); break;
    case DCC_H_KNOBS: m->u.knobs.step = (int8_t)r_u8(&r); m->u.knobs.left = r_u16(&r); m->u.knobs.right = r_u16(&r); break;
    case DCC_H_SLEEP: m->u.sleep.after_s = r_u16(&r); break;
    case DCC_H_DECK: {
        uint8_t n = r_u8(&r);
        if (n > DCC_MAX_DECK) return false;
        m->u.deck.count = n;
        for (uint8_t k = 0; k < n && r.ok; k++) {
            dcc_deck_btn_t *b = &m->u.deck.items[k];
            b->id = r_u8(&r); b->flags = r_u8(&r); b->icon = r_u8(&r); b->color = r_u8(&r); r_str(&r, &b->label);
        }
        break;
    }
    case DCC_H_OBS: m->u.obs.flags = r_u8(&r); m->u.obs.record_s = r_u32(&r); break;
    case DCC_H_NOTICE: r_str(&r, &m->u.notice.text); break;
    default: return false;
    }
    return r.ok;
}

/* ---- encoders ---- */
typedef struct { uint8_t b[DCC_STR_MAX * 2 + 16]; size_t n; } wr_t;
static void w_u8(wr_t *w, uint8_t v) { w->b[w->n++] = v; }
static void w_u16(wr_t *w, uint16_t v) { w_u8(w, (uint8_t)v); w_u8(w, (uint8_t)(v >> 8)); }
static void w_u32(wr_t *w, uint32_t v) { w_u16(w, (uint16_t)v); w_u16(w, (uint16_t)(v >> 16)); }
static void w_str(wr_t *w, const char *s)
{
    size_t n = s ? strlen(s) : 0;
    if (n > DCC_STR_MAX) {
        n = DCC_STR_MAX;
        while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--; /* don't split a UTF-8 char */
    }
    w_u8(w, (uint8_t)n);
    memcpy(w->b + w->n, s, n);
    w->n += n;
}
#define FINISH(type) return dcc_frame_encode((type), seq, w.b, w.n, out, cap)

size_t dcc_enc_hello(uint8_t seq, const char *fw, const char *hw, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_PROTO_VERSION); w_str(&w, fw); w_str(&w, hw); FINISH(DCC_D_HELLO); }
size_t dcc_enc_input(uint8_t seq, uint8_t source, uint8_t kind, int8_t delta, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, source); w_u8(&w, kind); w_u8(&w, (uint8_t)delta); FINISH(DCC_D_INPUT); }
size_t dcc_enc_set_volume(uint8_t seq, uint16_t session, uint8_t volume, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_SET_VOLUME); w_u16(&w, session); w_u8(&w, volume); FINISH(DCC_D_ACTION); }
size_t dcc_enc_toggle_mute(uint8_t seq, uint16_t session, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_TOGGLE_MUTE); w_u16(&w, session); FINISH(DCC_D_ACTION); }
size_t dcc_enc_media(uint8_t seq, uint8_t cmd, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_MEDIA); w_u8(&w, cmd); FINISH(DCC_D_ACTION); }
size_t dcc_enc_shortcut(uint8_t seq, uint8_t id, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_SHORTCUT); w_u8(&w, id); FINISH(DCC_D_ACTION); }
size_t dcc_enc_mic_toggle(uint8_t seq, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_MIC_TOGGLE); FINISH(DCC_D_ACTION); }
size_t dcc_enc_deck(uint8_t seq, uint8_t id, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, DCC_ACT_DECK); w_u8(&w, id); FINISH(DCC_D_ACTION); }
size_t dcc_enc_tab(uint8_t seq, uint8_t tab, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u8(&w, tab); FINISH(DCC_D_TAB); }
size_t dcc_enc_art_request(uint8_t seq, uint32_t art_id, uint8_t slot, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u32(&w, art_id); w_u8(&w, slot); FINISH(DCC_D_ART_REQUEST); }
size_t dcc_enc_log(uint8_t seq, const char *text, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_str(&w, text); FINISH(DCC_D_LOG); }
size_t dcc_enc_pong(uint8_t seq, uint32_t nonce, uint8_t *out, size_t cap)
{ wr_t w = {0}; w_u32(&w, nonce); FINISH(DCC_D_PONG); }
