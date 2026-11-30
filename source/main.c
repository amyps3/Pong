/*
 * Pong para PS3 (PSL1GHT)
 * Controles: D-Pad ou analogico esquerdo move a raquete. START pausa.
 * Jogador 1 = controle 1. Jogador 2 = controle 2 (se conectado), senao CPU.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <math.h>
#include <sys/process.h>
#include <io/pad.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>

#define CB_SIZE    0x100000
#define HOST_SIZE  (32 * 1024 * 1024)
#define MAX_PADS   7
#define WIN_SCORE  7

typedef struct {
    int width, height;
    uint32_t *ptr;
    uint32_t offset;
} buffer;

static gcmContextData *context;
static videoResolution res;
static buffer *buffers[2];
static int cur_buf = 0;
static int running = 1;

/* ---------- video ---------- */

static void waitFlip(void)
{
    while (gcmGetFlipStatus() != 0)
        usleep(200);
    gcmResetFlipStatus();
}

static void flip(s32 id)
{
    if (gcmSetFlip(context, id) == 0) {
        rsxFlushBuffer(context);
        gcmSetWaitFlip(context);
    }
}

static void make_buffer(int id)
{
    buffer *b = malloc(sizeof(buffer));
    int size = res.width * res.height * 4;
    b->ptr = (uint32_t *)rsxMemalign(16, size);
    rsxAddressToOffset(b->ptr, &b->offset);
    gcmSetDisplayBuffer(id, b->offset, res.width * 4, res.width, res.height);
    b->width = res.width;
    b->height = res.height;
    buffers[id] = b;
}

static void init_screen(void)
{
    videoState state;
    videoConfiguration vconfig;
    void *host = memalign(1024 * 1024, HOST_SIZE);

    rsxInit(&context, CB_SIZE, HOST_SIZE, host);

    videoGetState(0, 0, &state);
    videoGetResolution(state.displayMode.resolution, &res);

    memset(&vconfig, 0, sizeof(vconfig));
    vconfig.resolution = state.displayMode.resolution;
    vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
    vconfig.pitch = res.width * sizeof(uint32_t);
    videoConfigure(0, &vconfig, NULL, 0);
    videoGetState(0, 0, &state);

    gcmSetFlipMode(GCM_FLIP_VSYNC);
    make_buffer(0);
    make_buffer(1);
    gcmResetFlipStatus();
    flip(1);
}

/* ---------- desenho ---------- */

static void rect(buffer *b, int x, int y, int w, int h, uint32_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > b->width)  w = b->width - x;
    if (y + h > b->height) h = b->height - y;
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = b->ptr + (y + j) * b->width + x;
        for (int i = 0; i < w; i++) row[i] = c;
    }
}

/* display de 7 segmentos: bits a(topo) b c d(base) e f g(meio) */
static const uint8_t SEG[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

static void digit(buffer *b, int x, int y, int w, int h, int t, int d, uint32_t c)
{
    uint8_t s = SEG[d % 10];
    if (s & 0x01) rect(b, x, y, w, t, c);
    if (s & 0x02) rect(b, x + w - t, y, t, h / 2, c);
    if (s & 0x04) rect(b, x + w - t, y + h / 2, t, h / 2, c);
    if (s & 0x08) rect(b, x, y + h - t, w, t, c);
    if (s & 0x10) rect(b, x, y + h / 2, t, h / 2, c);
    if (s & 0x20) rect(b, x, y, t, h / 2, c);
    if (s & 0x40) rect(b, x, y + h / 2 - t / 2, w, t, c);
}

/* ---------- jogo ---------- */

static float S;                 /* escala em relacao a 720p */
static float W, H;
static float pw, ph, bs;        /* raquete largura/altura, bola tamanho */
static float p1y, p2y;
static float bx, by, bvx, bvy;
static int score1 = 0, score2 = 0;

static void reset_ball(int dir)
{
    bx = W / 2 - bs / 2;
    by = H / 2 - bs / 2;
    bvx = dir * 8.0f * S;
    bvy = ((rand() % 2) ? 1 : -1) * (3.0f + (rand() % 40) / 10.0f) * S;
}

static void init_game(void)
{
    W = res.width;
    H = res.height;
    S = H / 720.0f;
    pw = 20 * S;
    ph = 120 * S;
    bs = 16 * S;
    p1y = p2y = H / 2 - ph / 2;
    reset_ball(1);
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void bounce_paddle(float py, int dir)
{
    float offset = ((by + bs / 2) - (py + ph / 2)) / (ph / 2);
    float speed = fabsf(bvx) * 1.06f;
    if (speed > 18.0f * S) speed = 18.0f * S;
    bvx = dir * speed;
    bvy = clampf(offset, -1.0f, 1.0f) * 9.0f * S;
}

static void update(float in1, float in2, int cpu)
{
    float margin = 40 * S;
    float spd = 9.0f * S;

    p1y = clampf(p1y + in1 * spd, 0, H - ph);

    if (cpu) {
        float target = (bvx > 0) ? (by + bs / 2 - ph / 2) : (H / 2 - ph / 2);
        float diff = target - p2y;
        float max = 6.0f * S;
        p2y += clampf(diff, -max, max);
        p2y = clampf(p2y, 0, H - ph);
    } else {
        p2y = clampf(p2y + in2 * spd, 0, H - ph);
    }

    bx += bvx;
    by += bvy;

    /* paredes */
    if (by < 0)          { by = 0;          bvy = -bvy; }
    if (by + bs > H)     { by = H - bs;     bvy = -bvy; }

    /* raquete esquerda */
    if (bvx < 0 && bx <= margin + pw && bx + bs >= margin &&
        by + bs >= p1y && by <= p1y + ph) {
        bx = margin + pw;
        bounce_paddle(p1y, 1);
    }
    /* raquete direita */
    float rx = W - margin - pw;
    if (bvx > 0 && bx + bs >= rx && bx <= rx + pw &&
        by + bs >= p2y && by <= p2y + ph) {
        bx = rx - bs;
        bounce_paddle(p2y, -1);
    }

    /* pontos */
    if (bx + bs < 0)  { score2++; reset_ball(1); }
    if (bx > W)       { score1++; reset_ball(-1); }

    if (score1 >= WIN_SCORE || score2 >= WIN_SCORE) {
        score1 = score2 = 0;
        reset_ball(1);
    }
}

static void draw(buffer *b)
{
    float margin = 40 * S;
    const uint32_t WHITE = 0x00FFFFFF, GRAY = 0x00555555;

    rect(b, 0, 0, b->width, b->height, 0x00000000);

    /* rede */
    for (int y = 0; y < (int)H; y += (int)(30 * S))
        rect(b, (int)(W / 2 - 3 * S), y, (int)(6 * S), (int)(16 * S), GRAY);

    /* placar */
    int dw = (int)(40 * S), dh = (int)(70 * S), t = (int)(8 * S);
    digit(b, (int)(W / 2 - 100 * S), (int)(30 * S), dw, dh, t, score1, WHITE);
    digit(b, (int)(W / 2 + 60 * S),  (int)(30 * S), dw, dh, t, score2, WHITE);

    /* raquetes e bola */
    rect(b, (int)margin, (int)p1y, (int)pw, (int)ph, WHITE);
    rect(b, (int)(W - margin - pw), (int)p2y, (int)pw, (int)ph, WHITE);
    rect(b, (int)bx, (int)by, (int)bs, (int)bs, WHITE);
}

/* ---------- entrada ---------- */

static float read_axis(padData *d)
{
    float v = 0;
    if (d->BTN_UP)   v -= 1.0f;
    if (d->BTN_DOWN) v += 1.0f;
    float a = ((int)d->ANA_L_V - 128) / 128.0f;
    if (fabsf(a) > 0.15f) v = a;
    return v;
}

static void sysutil_cb(u64 status, u64 param, void *usrdata)
{
    (void)param; (void)usrdata;
    if (status == SYSUTIL_EXIT_GAME)
        running = 0;
}

int main(int argc, const char *argv[])
{
    (void)argc; (void)argv;
    padInfo padinfo;
    padData paddata;
    int paused = 0, prev_start = 0;

    init_screen();
    ioPadInit(MAX_PADS);
    sysUtilRegisterCallback(0, sysutil_cb, NULL);
    srand(12345);
    init_game();

    while (running) {
        sysUtilCheckCallback();
        waitFlip();

        float in1 = 0, in2 = 0;
        int have2 = 0, start = 0;

        ioPadGetInfo(&padinfo);
        for (int i = 0; i < MAX_PADS; i++) {
            if (!padinfo.status[i]) continue;
            ioPadGetData(i, &paddata);
            if (paddata.len <= 0) continue;
            if (i == 0) {
                in1 = read_axis(&paddata);
                start = paddata.BTN_START;
            } else if (i == 1) {
                in2 = read_axis(&paddata);
                have2 = 1;
            }
        }

        if (start && !prev_start) paused = !paused;
        prev_start = start;

        if (!paused) update(in1, in2, !have2);

        draw(buffers[cur_buf]);
        flip(cur_buf);
        cur_buf ^= 1;
    }

    gcmSetWaitFlip(context);
    for (int i = 0; i < 2; i++)
        rsxFree(buffers[i]->ptr);
    rsxFinish(context, 1);
    ioPadEnd();
    return 0;
}
