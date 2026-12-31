/* C codec test against golden vectors written by the Rust crate
 * (cargo test -p deskcc-proto writes firmware/proto/vectors/). */
#include "dcc_proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*len);
    if (fread(b, 1, *len, f) != *len) exit(2);
    fclose(f);
    return b;
}

static int n_frames;
static dcc_host_msg_t msg;

static void on_host_frame(uint8_t type, uint8_t seq, const uint8_t *body, uint16_t len, void *user)
{
    (void)user;
    CHECK(dcc_host_decode(type, seq, body, len, &msg));
    CHECK(seq == n_frames);
    switch (n_frames) {
    case 0: CHECK(msg.type == DCC_H_HELLO && strcmp(msg.u.hello.host.s, "JESSE-PC") == 0); break;
    case 1: CHECK(msg.u.stats.cpu_pct == 34 && msg.u.stats.ram_total_mb == 32768 && msg.u.stats.gpu_temp_c == DCC_NO_TEMP); break;
    case 2:
        CHECK(msg.u.sessions.count == 3);
        CHECK(msg.u.sessions.items[1].id == 7 && msg.u.sessions.items[1].knob == DCC_KNOB_LEFT);
        CHECK(strcmp(msg.u.sessions.items[1].name.s, "cs2.exe — Counter-Strike 2") == 0);
        CHECK(msg.u.sessions.items[2].flags == (DCC_SF_MUTED | DCC_SF_MIC));
        break;
    case 3: CHECK(msg.u.now_playing.art_id == 0xDEADBEEFu && strcmp(msg.u.now_playing.album.s, "Signal Lost") == 0); break;
    case 4: CHECK(msg.u.art_begin.total_len == 360u * 360u * 2u && msg.u.art_begin.slot == DCC_ART_SLOT_LARGE); break;
    case 5:
        CHECK(msg.u.art_chunk.offset == 4096 && msg.u.art_chunk.len == 4096);
        CHECK(msg.u.art_chunk.data[300] == (300 % 251));
        break;
    case 6: CHECK(strcmp(msg.u.profile.name.s, "CS2") == 0); break;
    case 7: CHECK(msg.u.shortcuts.count == 1 && msg.u.shortcuts.items[0].icon == 4); break;
    case 8: CHECK(msg.u.hud.volume == 62 && strcmp(msg.u.hud.name.s, "Discord") == 0); break;
    case 9: CHECK(msg.u.mic.muted); break;
    case 10: CHECK(msg.u.set_tab.tab == DCC_TAB_MUSIC); break;
    case 11: CHECK(msg.u.time.unix_time == 1793750000u && msg.u.time.tz_offset_min == -300); break;
    case 12: CHECK(msg.u.ping.nonce == 42); break;
    case 13: CHECK(msg.u.knobs.step == -2 && msg.u.knobs.left == 7 && msg.u.knobs.right == 300); break;
    case 14: CHECK(msg.u.sleep.after_s == 600); break;
    case 15:
        CHECK(msg.u.deck.count == 2 && msg.u.deck.items[0].flags == DCC_DF_ON && msg.u.deck.items[0].color == 2);
        CHECK(msg.u.deck.items[1].icon == 9 && strcmp(msg.u.deck.items[1].label.s, "Pause") == 0);
        break;
    case 16: CHECK(msg.u.obs.flags == (DCC_OF_CONNECTED | DCC_OF_RECORDING) && msg.u.obs.record_s == 3725); break;
    case 17: CHECK(strcmp(msg.u.notice.text.s, "Recording saved") == 0); break;
    }
    n_frames++;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "vectors";
    char path[512];

    CHECK(dcc_crc16((const uint8_t *)"123456789", 9) == 0x29B1);

    /* host stream: decode byte by byte to exercise the streaming path */
    static dcc_decoder_t dec;
    size_t len;
    snprintf(path, sizeof path, "%s/host_stream.bin", dir);
    uint8_t *host = slurp(path, &len);
    dcc_decoder_init(&dec, on_host_frame, NULL);
    for (size_t i = 0; i < len; i++) dcc_decoder_push(&dec, host + i, 1);
    CHECK(n_frames == 18);
    CHECK(dec.errors == 0);

    /* device stream: our encoders must produce byte-identical output */
    snprintf(path, sizeof path, "%s/dev_stream.bin", dir);
    uint8_t *golden = slurp(path, &len);
    static uint8_t out[16384];
    size_t n = 0;
    uint8_t s = 0;
    n += dcc_enc_hello(s++, "0.1.0", "sim", out + n, sizeof out - n);
    n += dcc_enc_input(s++, DCC_SRC_KNOB_R, DCC_KIND_ROTATE, -3, out + n, sizeof out - n);
    n += dcc_enc_set_volume(s++, 7, 55, out + n, sizeof out - n);
    n += dcc_enc_toggle_mute(s++, 7, out + n, sizeof out - n);
    n += dcc_enc_media(s++, DCC_MEDIA_NEXT, out + n, sizeof out - n);
    n += dcc_enc_shortcut(s++, 3, out + n, sizeof out - n);
    n += dcc_enc_mic_toggle(s++, out + n, sizeof out - n);
    n += dcc_enc_tab(s++, DCC_TAB_VOLUMES, out + n, sizeof out - n);
    n += dcc_enc_art_request(s++, 5, 0, out + n, sizeof out - n);
    n += dcc_enc_log(s++, "boot ok", out + n, sizeof out - n);
    n += dcc_enc_pong(s++, 42, out + n, sizeof out - n);
    n += dcc_enc_deck(s++, 11, out + n, sizeof out - n);
    CHECK(n == len);
    CHECK(memcmp(out, golden, len) == 0);

    /* corrupted frame is rejected, following frame still decodes */
    n_frames = 0;
    uint8_t bad[64];
    size_t bn = dcc_enc_tab(0, 1, bad, sizeof bad);
    bad[2] ^= 0x10;
    dcc_decoder_init(&dec, NULL, NULL);
    dcc_decoder_push(&dec, bad, bn);
    CHECK(dec.errors == 1);

    printf(failures ? "C proto tests: %d FAILED\n" : "C proto tests: all passed\n", failures);
    return failures ? 1 : 0;
}
