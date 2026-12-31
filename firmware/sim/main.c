/* DeskCC desktop simulator.
 *
 * Runs the real device UI (LVGL) in an SDL window and exposes the device link as a TCP server,
 * so the PC app connects to it exactly like it will connect to the USB device.
 *
 *   Keys:  Q / W  left knob  -/+      A  left knob push
 *          O / P  right knob -/+      L  right knob push   (mouse wheel = right knob)
 *          1 2 3  keys 1-3            Z  toggle ambient    Esc  quit
 *
 *   Options: --port N (7878)  --bind ADDR (127.0.0.1; use 0.0.0.0 to test from another PC)
 *            --headless  --shots DIR (scripted screenshot run, then exit)  --idle-ms N
 */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define sock_close closesocket
#define SOCK_WOULDBLOCK() (WSAGetLastError() == WSAEWOULDBLOCK)
#define MSG_NOSIGNAL 0
static void sleep_ms(unsigned ms) { Sleep(ms); }
static void set_nonblock(sock_t s) { u_long one = 1; ioctlsocket(s, FIONBIO, &one); }
static void make_dir(const char *d) { _mkdir(d); }
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define sock_close close
#define SOCK_WOULDBLOCK() (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
static void sleep_ms(unsigned ms) { usleep(ms * 1000); }
static void set_nonblock(sock_t s) { fcntl(s, F_SETFL, O_NONBLOCK); }
static void make_dir(const char *d) { mkdir(d, 0755); }
#endif

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>

#include "lvgl.h"
#include "dcc_app.h"
#include "dcc_model.h"
#include "dcc_proto.h"
#include "dcc_ui.h"

static sock_t listen_fd = BAD_SOCK, client_fd = BAD_SOCK;
static volatile int running = 1;
static const char *shots_dir;
static bool headless;

static uint32_t now_ms(void)
{
#ifdef _WIN32
    return (uint32_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull);
#endif
}

/* ---------------- TCP link ---------------- */

static void link_send(const uint8_t *data, size_t len)
{
    if (client_fd == BAD_SOCK) return;
    while (len) {
        int n = (int)send(client_fd, (const char *)data, (int)len, MSG_NOSIGNAL);
        if (n < 0) {
            if (SOCK_WOULDBLOCK()) { sleep_ms(1); continue; }
            sock_close(client_fd);
            client_fd = BAD_SOCK;
            dcc_app_link_down();
            return;
        }
        data += n;
        len -= (size_t)n;
    }
}

static void link_open(const char *bind_addr, int port)
{
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    inet_pton(AF_INET, bind_addr, &a.sin_addr);
    if (bind(listen_fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(listen_fd, 1) < 0) {
        perror("listen");
        exit(1);
    }
    set_nonblock(listen_fd);
    printf("[sim] device link listening on %s:%d\n", bind_addr, port);
    fflush(stdout);
}

static void link_poll(void)
{
    if (client_fd == BAD_SOCK) {
        sock_t fd = accept(listen_fd, NULL, NULL);
        if (fd != BAD_SOCK) {
            set_nonblock(fd);
            int one = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
            client_fd = fd;
            printf("[sim] PC connected\n");
            fflush(stdout);
        }
        return;
    }
    static uint8_t buf[65536];
    for (;;) {
        int n = (int)recv(client_fd, (char *)buf, sizeof buf, 0);
        if (n > 0) { dcc_app_rx(buf, (size_t)n); continue; }
        if (n == 0 || !SOCK_WOULDBLOCK()) {
            printf("[sim] PC disconnected\n");
            fflush(stdout);
            sock_close(client_fd);
            client_fd = BAD_SOCK;
            dcc_app_link_down();
        }
        break;
    }
}

/* ---------------- no-app fallback (would be HID media keys on hardware) ---------------- */

static void fallback_input(uint8_t source, uint8_t kind, int8_t delta)
{
    printf("[sim] no-app mode: source %u kind %u delta %d -> would send HID media key\n", source, kind, delta);
}

/* ---------------- keyboard -> knobs (SDL event watch, queued) ---------------- */

typedef struct { uint8_t type, source; int8_t v; } in_ev_t; /* type 0 rotate, 1 button */
static in_ev_t q[64];
static volatile int q_head, q_tail;
static void q_push(uint8_t type, uint8_t source, int8_t v)
{
    int nh = (q_head + 1) % 64;
    if (nh == q_tail) return;
    q[q_head] = (in_ev_t){ type, source, v };
    q_head = nh;
}

static int sdl_watch(void *ud, SDL_Event *e)
{
    (void)ud;
    if (e->type == SDL_MOUSEWHEEL) q_push(0, DCC_SRC_KNOB_R, (int8_t)(e->wheel.y > 0 ? -1 : 1));
    if (e->type == SDL_MOUSEBUTTONDOWN) q_push(2, 0, 0);
    if (e->type != SDL_KEYDOWN && e->type != SDL_KEYUP) return 1;
    bool down = e->type == SDL_KEYDOWN;
    if (down && e->key.repeat) {
        SDL_Keycode k = e->key.keysym.sym;
        if (k == SDLK_q || k == SDLK_w || k == SDLK_o || k == SDLK_p) { /* allow held rotation */ }
        else return 1;
    }
    switch (e->key.keysym.sym) {
    case SDLK_q: if (down) q_push(0, DCC_SRC_KNOB_L, -1); break;
    case SDLK_w: if (down) q_push(0, DCC_SRC_KNOB_L, +1); break;
    case SDLK_o: if (down) q_push(0, DCC_SRC_KNOB_R, -1); break;
    case SDLK_p: if (down) q_push(0, DCC_SRC_KNOB_R, +1); break;
    case SDLK_a: q_push(1, DCC_SRC_KNOB_L, down); break;
    case SDLK_l: q_push(1, DCC_SRC_KNOB_R, down); break;
    case SDLK_1: q_push(1, DCC_SRC_KEY1, down); break;
    case SDLK_2: q_push(1, DCC_SRC_KEY2, down); break;
    case SDLK_3: q_push(1, DCC_SRC_KEY3, down); break;
    case SDLK_z: if (down) q_push(3, 0, 0); break;
    case SDLK_ESCAPE: running = 0; break;
    default: break;
    }
    return 1;
}

static void q_drain(void)
{
    while (q_tail != q_head) {
        in_ev_t ev = q[q_tail];
        q_tail = (q_tail + 1) % 64;
        if (ev.type == 0) dcc_app_rotate(ev.source, ev.v);
        else if (ev.type == 1) dcc_app_button(ev.source, ev.v != 0);
        else if (ev.type == 2) dcc_app_activity();
        else if (ev.type == 3) dcc_ui_set_ambient(!dcc_ui_is_ambient());
    }
}

/* ---------------- headless display + screenshots ---------------- */

static void null_flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    (void)a; (void)px;
    lv_display_flush_ready(d);
}

static void save_bmp(const char *name)
{
    lv_refr_now(NULL);
    lv_draw_buf_t *b = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB888);
    if (!b) { printf("[sim] snapshot failed\n"); return; }
    char path[512];
    snprintf(path, sizeof path, "%s/%s.bmp", shots_dir, name);
    FILE *f = fopen(path, "wb");
    uint32_t w = b->header.w, h = b->header.h, row = (w * 3 + 3) & ~3u, size = 54 + row * h;
    uint8_t hdr[54] = { 'B', 'M' };
    memcpy(hdr + 2, &size, 4);
    uint32_t off = 54, dib = 40, planes_bpp = 1 | (24 << 16), img = row * h;
    memcpy(hdr + 10, &off, 4);
    memcpy(hdr + 14, &dib, 4);
    memcpy(hdr + 18, &w, 4);
    memcpy(hdr + 22, &h, 4);
    memcpy(hdr + 26, &planes_bpp, 4);
    memcpy(hdr + 34, &img, 4);
    fwrite(hdr, 1, 54, f);
    static uint8_t pad[4];
    for (int y = (int)h - 1; y >= 0; y--) {
        fwrite(b->data + (size_t)y * b->header.stride, 1, w * 3, f); /* LVGL RGB888 is B,G,R in memory */
        fwrite(pad, 1, row - w * 3, f);
    }
    fclose(f);
    lv_draw_buf_destroy(b);
    printf("[sim] saved %s\n", path);
}

/* Scripted run: waits for the PC, captures every screen, exercises knobs and keys, exits. */
static void shots_step(void)
{
    static int step;
    static uint32_t t0, wait_until;
    uint32_t t = now_ms();
    if (!t0) t0 = t;
    if (t < wait_until) return;
    dcc_model_t *m = dcc_model();
    switch (step) {
    case 0: {
        static uint32_t next;
        static int n;
        if (dcc_ui_boot_active()) {
            if (t >= next) { char nm[32]; snprintf(nm, sizeof nm, "boot_%03d", n++); save_bmp(nm); next = t + 80; }
            break;
        }
        save_bmp("00_waiting_for_pc"); step++; t0 = t; break;
    }
    case 1:
        if (m->connected && m->hist_n >= 12 && m->art[1].complete) { step++; }
        else if (t - t0 > 20000) { printf("[sim] timeout waiting for host data\n"); running = 0; }
        break;
    case 2: dcc_ui_set_tab(DCC_TAB_HOME); save_bmp("01_home"); step++; break;
    case 3: dcc_ui_set_tab(DCC_TAB_VOLUMES); save_bmp("02_volumes"); step++; break;
    case 4: dcc_ui_set_tab(DCC_TAB_SYSTEM); save_bmp("03_system"); step++; break;
    case 5: dcc_ui_set_tab(DCC_TAB_MUSIC); save_bmp("04_music"); step++; break;
    case 6: dcc_ui_set_tab(DCC_TAB_DECK); save_bmp("05_deck"); step++; break;
    case 7: dcc_ui_set_tab(DCC_TAB_HOME); dcc_app_rotate(DCC_SRC_KNOB_R, 3); wait_until = t + 500; step++; break;
    case 8: save_bmp("06_hud_right_knob"); step++; break;
    case 9: dcc_app_button(DCC_SRC_KNOB_L, true); dcc_app_button(DCC_SRC_KNOB_L, false); wait_until = t + 500; step++; break;
    case 10: save_bmp("07_hud_left_knob_muted"); step++; break;
    case 11: dcc_app_button(DCC_SRC_KEY2, true); dcc_app_button(DCC_SRC_KEY2, false); wait_until = t + 2200; step++; break;
    case 12: dcc_ui_set_tab(DCC_TAB_VOLUMES); wait_until = t + 300; step++; break;
    case 13: save_bmp("08_volumes_after_mutes"); step++; break;
    case 14: dcc_app_button(DCC_SRC_KEY3, true); dcc_app_button(DCC_SRC_KEY3, false); wait_until = t + 600; step++; break;
    case 15: dcc_ui_set_tab(DCC_TAB_MUSIC); save_bmp("09_music_paused"); step++; break;
    case 16: dcc_ui_set_tab(DCC_TAB_DECK); dcc_app_deck_press(0); wait_until = t + 1500; step++; break;
    case 17: save_bmp("10_deck_after_record"); step++; break;
    case 18: dcc_ui_set_ambient(true); save_bmp("11_ambient"); step++; break;
    default: running = 0; break;
    }
}

static void on_sigint(int s) { (void)s; running = 0; }

int main(int argc, char **argv)
{
    const char *bind_addr = "127.0.0.1";
    int port = 7878;
    long idle = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bind") && i + 1 < argc) bind_addr = argv[++i];
        else if (!strcmp(argv[i], "--headless")) headless = true;
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots_dir = argv[++i];
        else if (!strcmp(argv[i], "--idle-ms") && i + 1 < argc) idle = atol(argv[++i]);
        else { printf("unknown option %s\n", argv[i]); return 2; }
    }
    signal(SIGINT, on_sigint);
    SDL_SetMainReady();
    if (shots_dir) make_dir(shots_dir);

    lv_init();
    lv_tick_set_cb(now_ms);
    if (headless) {
        lv_display_t *d = lv_display_create(DCC_UI_W, DCC_UI_H);
        static uint8_t fb[DCC_UI_W * 60 * 2];
        lv_display_set_buffers(d, fb, NULL, sizeof fb, LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(d, null_flush);
    } else {
        lv_display_t *d = lv_sdl_window_create(DCC_UI_W, DCC_UI_H);
        lv_sdl_window_set_title(d, "DeskCC simulator  |  Q/W A: left knob   O/P L: right knob   1 2 3: keys");
        lv_sdl_mouse_create();
        SDL_AddEventWatch(sdl_watch, NULL);
    }

    static const dcc_app_port_t app_port = {
        .send = link_send, .now_ms = now_ms, .fw_version = "0.1.0-sim", .hw_name = "simulator",
        .fallback_input = fallback_input,
    };
    dcc_app_init(&app_port);
    if (idle >= 0) dcc_app_set_idle_ms((uint32_t)idle);
    if (shots_dir) dcc_app_set_idle_ms(0);
    link_open(bind_addr, port);

    while (running) {
        link_poll();
        q_drain();
        dcc_app_tick();
        uint32_t wait = lv_timer_handler();
        if (shots_dir) shots_step();
        sleep_ms(wait > 5 ? 5 : wait);
    }
    if (client_fd != BAD_SOCK) sock_close(client_fd);
    return 0;
}
