#include "dcc_model.h"

#include <stdlib.h>
#include <string.h>

static dcc_model_t g_model;

dcc_model_t *dcc_model(void) { return &g_model; }

void dcc_model_init(void)
{
    memset(&g_model, 0, sizeof g_model);
    g_model.art[DCC_ART_SLOT_SMALL].cap = DCC_ART_SMALL_PX * DCC_ART_SMALL_PX * 2;
    g_model.art[DCC_ART_SLOT_LARGE].cap = DCC_ART_LARGE_PX * DCC_ART_LARGE_PX * 2;
    for (int i = 0; i < 2; i++) g_model.art[i].buf = calloc(1, g_model.art[i].cap); /* PSRAM on device */
}

static void shift_in_u8(uint8_t *h, uint8_t v)
{
    memmove(h, h + 1, (DCC_HIST - 1) * sizeof *h);
    h[DCC_HIST - 1] = v;
}
static void shift_in_u32(uint32_t *h, uint32_t v)
{
    memmove(h, h + 1, (DCC_HIST - 1) * sizeof *h);
    h[DCC_HIST - 1] = v;
}

void dcc_model_push_stats(const dcc_stats_t *s)
{
    g_model.stats = *s;
    g_model.have_stats = true;
    uint8_t ram_pct = s->ram_total_mb ? (uint8_t)((uint64_t)s->ram_used_mb * 100 / s->ram_total_mb) : 0;
    shift_in_u8(g_model.cpu_hist, s->cpu_pct);
    shift_in_u8(g_model.ram_hist, ram_pct);
    shift_in_u8(g_model.gpu_hist, s->gpu_pct == DCC_NO_GPU ? 0 : s->gpu_pct);
    shift_in_u32(g_model.down_hist, s->net_down_kbps);
    shift_in_u32(g_model.up_hist, s->net_up_kbps);
    if (g_model.hist_n < DCC_HIST) g_model.hist_n++;
}

const dcc_session_t *dcc_model_session_by_id(uint16_t id)
{
    for (int i = 0; i < g_model.session_count; i++)
        if (g_model.sessions[i].id == id) return &g_model.sessions[i];
    return NULL;
}

const dcc_session_t *dcc_model_session_by_knob(uint8_t knob)
{
    if (g_model.have_knobs && (knob == DCC_KNOB_LEFT || knob == DCC_KNOB_RIGHT)) {
        uint16_t id = g_model.knob_id[knob == DCC_KNOB_RIGHT]; /* both knobs may control the same session */
        return id ? dcc_model_session_by_id(id) : NULL;
    }
    for (int i = 0; i < g_model.session_count; i++)
        if (g_model.sessions[i].knob == knob) return &g_model.sessions[i];
    return NULL;
}

const dcc_session_t *dcc_model_session_by_flag(uint8_t flag)
{
    for (int i = 0; i < g_model.session_count; i++)
        if (g_model.sessions[i].flags & flag) return &g_model.sessions[i];
    return NULL;
}

uint32_t dcc_model_now(uint32_t now_ms)
{
    if (!g_model.time_unix) return 0;
    return g_model.time_unix + (now_ms - g_model.time_rx_ms) / 1000;
}

uint32_t dcc_model_rec_s(uint32_t now_ms)
{
    int32_t since = (int32_t)(now_ms - g_model.obs_rx_ms);
    bool running = (g_model.obs_flags & DCC_OF_RECORDING) && !(g_model.obs_flags & DCC_OF_PAUSED);
    return g_model.obs_rec_s + (running && since > 0 ? (uint32_t)since / 1000 : 0);
}

uint32_t dcc_model_np_pos(uint32_t now_ms)
{
    uint32_t pos = g_model.np.pos_s;
    /* signed: a caller's timestamp may be slightly older than np_rx_ms, which must not wrap to "end of song" */
    int32_t since = (int32_t)(now_ms - g_model.np_rx_ms);
    if (g_model.np.state == DCC_PLAY_PLAYING && since > 0) pos += (uint32_t)since / 1000;
    if (g_model.np.dur_s && pos > g_model.np.dur_s) pos = g_model.np.dur_s;
    return pos;
}
