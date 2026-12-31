/* Device-side state: everything the UI shows. Updated by dcc_app from host messages. */
#ifndef DCC_MODEL_H
#define DCC_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#include "dcc_proto.h"

#define DCC_HIST 60 /* samples kept for charts (2 Hz host rate -> 30 s) */

typedef struct {
    uint32_t art_id;      /* id being received / shown */
    uint16_t w, h;
    uint32_t total, received;
    bool complete;
    uint8_t *buf;         /* RGB565, w*h*2 bytes, allocated once at max size */
    uint32_t cap;
} dcc_art_t;

typedef struct {
    bool connected;
    char host[64];
    char profile[64];
    bool mic_muted;

    dcc_stats_t stats;
    bool have_stats;
    uint8_t cpu_hist[DCC_HIST], ram_hist[DCC_HIST], gpu_hist[DCC_HIST];
    uint32_t down_hist[DCC_HIST], up_hist[DCC_HIST]; /* kbps */
    uint16_t hist_n;                                 /* number of valid samples (<= DCC_HIST) */

    uint8_t session_count;
    dcc_session_t sessions[DCC_MAX_SESSIONS];

    dcc_now_playing_t np;
    uint32_t np_rx_ms; /* when pos_s was received, to animate progress locally */

    dcc_art_t art[2]; /* [DCC_ART_SLOT_SMALL], [DCC_ART_SLOT_LARGE] */

    bool have_knobs;      /* PC told us what each knob controls (DCC_H_KNOBS) */
    int8_t knob_step;     /* signed volume % per detent */
    uint16_t knob_id[2];  /* session per knob, [0] left, [1] right; 0 = none */

    uint8_t shortcut_count;
    dcc_shortcut_t shortcuts[DCC_MAX_SHORTCUTS];

    uint8_t deck_count;
    dcc_deck_btn_t deck[DCC_MAX_DECK];

    uint8_t obs_flags;    /* DCC_OF_* */
    uint32_t obs_rec_s, obs_rx_ms; /* recording length when received */

    uint32_t time_unix;   /* local wall-clock seconds at time_rx_ms; 0 = unknown */
    uint32_t time_rx_ms;

    uint8_t tab;
} dcc_model_t;

dcc_model_t *dcc_model(void);
void dcc_model_init(void);
void dcc_model_push_stats(const dcc_stats_t *s);

/* Session helpers */
const dcc_session_t *dcc_model_session_by_id(uint16_t id);
const dcc_session_t *dcc_model_session_by_knob(uint8_t knob);
const dcc_session_t *dcc_model_session_by_flag(uint8_t flag);

/* Current local time (seconds); 0 if unknown. */
uint32_t dcc_model_now(uint32_t now_ms);
/* Seconds OBS has been recording, counted on while it isn't paused. */
uint32_t dcc_model_rec_s(uint32_t now_ms);
/* Current playback position in seconds, extrapolated while playing. */
uint32_t dcc_model_np_pos(uint32_t now_ms);

#endif
