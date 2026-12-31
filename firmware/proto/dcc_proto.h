/* DeskCC wire protocol, C side (device). Spec: docs/protocol.md */
#ifndef DCC_PROTO_H
#define DCC_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DCC_PROTO_VERSION 1
#define DCC_MAX_BODY 8192
#define DCC_MAX_RAW (DCC_MAX_BODY + 6)
#define DCC_MAX_WIRE (DCC_MAX_RAW + DCC_MAX_RAW / 254 + 3)
#define DCC_STR_MAX 255
#define DCC_MAX_SESSIONS 32
#define DCC_MAX_SHORTCUTS 12
#define DCC_MAX_DECK 12

/* Message types */
enum {
    DCC_H_HELLO = 0x01, DCC_H_STATS = 0x02, DCC_H_SESSIONS = 0x03, DCC_H_NOW_PLAYING = 0x04,
    DCC_H_ART_BEGIN = 0x05, DCC_H_ART_CHUNK = 0x06, DCC_H_PROFILE = 0x07, DCC_H_SHORTCUTS = 0x08,
    DCC_H_HUD = 0x09, DCC_H_MIC = 0x0A, DCC_H_SET_TAB = 0x0B, DCC_H_TIME = 0x0C, DCC_H_PING = 0x0D,
    DCC_H_KNOBS = 0x0E, DCC_H_SLEEP = 0x0F,
    DCC_H_DECK = 0x10, DCC_H_OBS = 0x11, DCC_H_NOTICE = 0x12,
    DCC_D_HELLO = 0x81, DCC_D_INPUT = 0x82, DCC_D_ACTION = 0x83, DCC_D_TAB = 0x84,
    DCC_D_ART_REQUEST = 0x85, DCC_D_LOG = 0x86, DCC_D_PONG = 0x8D,
};

enum { DCC_TAB_HOME, DCC_TAB_VOLUMES, DCC_TAB_SYSTEM, DCC_TAB_MUSIC, DCC_TAB_DECK, DCC_TAB_COUNT };
enum { DCC_SRC_KNOB_L, DCC_SRC_KNOB_R, DCC_SRC_KEY1, DCC_SRC_KEY2, DCC_SRC_KEY3 };
enum { DCC_KIND_ROTATE, DCC_KIND_PRESS, DCC_KIND_RELEASE, DCC_KIND_LONG };
enum { DCC_SF_MUTED = 1, DCC_SF_MASTER = 2, DCC_SF_MIC = 4, DCC_SF_ACTIVE = 8 };
enum { DCC_KNOB_NONE, DCC_KNOB_LEFT, DCC_KNOB_RIGHT };
enum { DCC_MEDIA_TOGGLE, DCC_MEDIA_NEXT, DCC_MEDIA_PREV };
enum { DCC_ART_SLOT_SMALL, DCC_ART_SLOT_LARGE };
enum { DCC_ART_FMT_RGB565, DCC_ART_FMT_JPEG };
enum { DCC_PLAY_NONE, DCC_PLAY_PLAYING, DCC_PLAY_PAUSED };
enum { DCC_ACT_SET_VOLUME = 1, DCC_ACT_TOGGLE_MUTE = 2, DCC_ACT_MEDIA = 3, DCC_ACT_SHORTCUT = 4, DCC_ACT_MIC_TOGGLE = 5, DCC_ACT_DECK = 6 };
enum { DCC_DF_ON = 1, DCC_DF_DIM = 2 }; /* button lit / can't do anything right now */
enum { DCC_OF_CONNECTED = 1, DCC_OF_RECORDING = 2, DCC_OF_PAUSED = 4, DCC_OF_STREAMING = 8 };
#define DCC_NO_GPU 255
#define DCC_NO_TEMP (-128)
#define DCC_ART_SMALL_PX 96
#define DCC_ART_LARGE_PX 360

typedef struct { uint8_t len; char s[DCC_STR_MAX + 1]; } dcc_str_t; /* always NUL-terminated */

typedef struct {
    uint8_t cpu_pct;
    uint32_t ram_used_mb, ram_total_mb, net_down_kbps, net_up_kbps;
    uint8_t gpu_pct;
    int8_t cpu_temp_c, gpu_temp_c;
} dcc_stats_t;

typedef struct { uint16_t id; uint8_t flags, volume, knob; dcc_str_t name; } dcc_session_t;

typedef struct {
    uint8_t state;
    uint16_t pos_s, dur_s;
    uint32_t art_id;
    dcc_str_t title, artist, album, source;
} dcc_now_playing_t;

typedef struct { uint8_t id, flags, icon; dcc_str_t label; } dcc_shortcut_t;

typedef struct { uint8_t id, flags, icon, color; dcc_str_t label; } dcc_deck_btn_t;

/* A decoded host->device message. Large members are kept in one union. */
typedef struct {
    uint8_t type;
    uint8_t seq;
    union {
        struct { uint8_t proto; dcc_str_t host; } hello;
        dcc_stats_t stats;
        struct { uint8_t count; dcc_session_t items[DCC_MAX_SESSIONS]; } sessions;
        dcc_now_playing_t now_playing;
        struct { uint32_t art_id; uint8_t slot; uint16_t width, height; uint8_t format; uint32_t total_len; } art_begin;
        struct { uint32_t art_id; uint8_t slot; uint32_t offset; const uint8_t *data; uint16_t len; } art_chunk; /* data points into decoder buffer */
        struct { dcc_str_t name; } profile;
        struct { uint8_t count; dcc_shortcut_t items[DCC_MAX_SHORTCUTS]; } shortcuts;
        struct { uint16_t session_id; uint8_t volume, flags; dcc_str_t name; } hud;
        struct { bool muted; } mic;
        struct { uint8_t tab; } set_tab;
        struct { uint32_t unix_time; int16_t tz_offset_min; } time;
        struct { uint32_t nonce; } ping;
        struct { int8_t step; uint16_t left, right; } knobs; /* signed % per detent; session ids, 0 = none */
        struct { uint16_t after_s; } sleep; /* 0 = never */
        struct { uint8_t count; dcc_deck_btn_t items[DCC_MAX_DECK]; } deck;
        struct { uint8_t flags; uint32_t record_s; } obs;
        struct { dcc_str_t text; } notice;
    } u;
} dcc_host_msg_t;

/* ---- low level ---- */
uint16_t dcc_crc16(const uint8_t *data, size_t len);
size_t dcc_cobs_encode(const uint8_t *in, size_t len, uint8_t *out); /* out needs len + len/254 + 1 */
/* returns decoded length, or -1 on malformed input */
long dcc_cobs_decode(const uint8_t *in, size_t len, uint8_t *out);

/* Encode one frame (delimiter included) into out. Returns bytes written, 0 if out_cap too small. */
size_t dcc_frame_encode(uint8_t type, uint8_t seq, const uint8_t *body, size_t body_len, uint8_t *out, size_t out_cap);

/* ---- streaming decoder ---- */
typedef void (*dcc_frame_cb)(uint8_t type, uint8_t seq, const uint8_t *body, uint16_t len, void *user);

typedef struct {
    uint8_t enc[DCC_MAX_WIRE];
    uint8_t raw[DCC_MAX_RAW];
    size_t n;
    bool overflow;
    uint32_t errors;
    dcc_frame_cb cb;
    void *user;
} dcc_decoder_t;

void dcc_decoder_init(dcc_decoder_t *d, dcc_frame_cb cb, void *user);
void dcc_decoder_push(dcc_decoder_t *d, const uint8_t *data, size_t len);

/* ---- host message decode ---- */
/* Returns true if the body was valid. `out` is fully overwritten. */
bool dcc_host_decode(uint8_t type, uint8_t seq, const uint8_t *body, uint16_t len, dcc_host_msg_t *out);

/* ---- device message encoders: write a complete frame into out, return bytes ---- */
size_t dcc_enc_hello(uint8_t seq, const char *fw, const char *hw, uint8_t *out, size_t cap);
size_t dcc_enc_input(uint8_t seq, uint8_t source, uint8_t kind, int8_t delta, uint8_t *out, size_t cap);
size_t dcc_enc_set_volume(uint8_t seq, uint16_t session, uint8_t volume, uint8_t *out, size_t cap);
size_t dcc_enc_toggle_mute(uint8_t seq, uint16_t session, uint8_t *out, size_t cap);
size_t dcc_enc_media(uint8_t seq, uint8_t cmd, uint8_t *out, size_t cap);
size_t dcc_enc_shortcut(uint8_t seq, uint8_t id, uint8_t *out, size_t cap);
size_t dcc_enc_mic_toggle(uint8_t seq, uint8_t *out, size_t cap);
size_t dcc_enc_deck(uint8_t seq, uint8_t id, uint8_t *out, size_t cap);
size_t dcc_enc_tab(uint8_t seq, uint8_t tab, uint8_t *out, size_t cap);
size_t dcc_enc_art_request(uint8_t seq, uint32_t art_id, uint8_t slot, uint8_t *out, size_t cap);
size_t dcc_enc_log(uint8_t seq, const char *text, uint8_t *out, size_t cap);
size_t dcc_enc_pong(uint8_t seq, uint32_t nonce, uint8_t *out, size_t cap);

#ifdef __cplusplus
}
#endif
#endif
