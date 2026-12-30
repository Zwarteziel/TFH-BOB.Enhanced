/* BOB Enhanced - experimental high-resolution 3D view. GPL-3.0-or-later.
 *
 * The game draws its 3D view in a 16-colour buffer (two bytes per four
 * pixels, 154 rows) and copies it to the VGA screen through a colour table
 * and a mask that leaves the cockpit alone. This module notes, while a frame
 * is drawn, what the game draws where:
 *
 *  - the sky and the ground: one routine fills the buffer above and below
 *    the horizon; the horizon itself is computed here from the camera
 *    matrix and the projection, so it is exact at any resolution;
 *  - polygons (land, sea, fields, buildings): projected with 32-bit screen
 *    coordinates; the same projection is done here in floating point and
 *    the polygon's corners are taken from it before the game clips them;
 *  - pictures (aircraft, smoke, fire, explosions): 51 views of each, picked
 *    by angle, scaled by distance and turned with the horizon. The same view
 *    is drawn again from the large set of pictures (the game takes the small
 *    set far away), at the precise place and size (pc/sprites.h);
 *  - everything else (bullets, lines, the cockpit frame): left as the game
 *    drew it.
 *
 * Every write to the buffer is attributed to one of these by the routine
 * that makes it. When the picture is composed, each game pixel drawn by
 * the sky, the ground or a polygon is drawn again at n x n: sharp edges, the
 * game's own colours and dither patterns. Other pixels are only enlarged.
 *
 * Offsets are those of BOB.EXE 1.0; the routines are found by their code
 * and the game's variables are read from that code, so 1.1 works the same.
 *   1FF9:E72F  projection (far): camera x, y, z (32 bit) -> 43B0
 *   1FF9:43B0  x = 120 x/z, y = 120 y/z, roll as a 2D rotation, y * 0.91,
 *              plus the centre -> [5F70], [5F74] (32 bit, y up)
 *   1FF9:4793  world -> camera: matrix [5EE0..5EEE] with signs [5EF0..5EFE]
 *   1FF9:590A  sky and ground (far); sky word [74D2], ground colour [74CA]
 *   1FF9:DBE0  clips a polygon to the screen (list, count)
 *   1FF9:DDD8  fills a polygon (list, colour, count << 4 | flags)
 *   1FF9:D0CC  copies the buffer to the screen (present)
 * and for the pictures (offsets of the Classics version, segment 1FF1):
 *   05FA:0000  draws an aircraft or effect (far): picks the pictures
 *   1FF1:41FE  world point -> screen, at 4388 the result (x, y) as above
 *   1FF1:46AF  distance -> scale / 4 from two tables; 4DD0 value * factor
 *   1FF1:01B3  sets the angle and the colours
 *   1FF1:0238  draws a picture (x, y, scale / 256, far pointer) */
#include "machine.h"
#include "game.h"
#include "bob.h"
#include "dots.h"
#include "sprites.h"
#include "light.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

uint32_t bob_sky_colour(int mode, double d);   /* game.c: sky band at d pixels above the horizon */

#define VW_MAX 320
#define VH_MAX 200
#define MAX_POLYS 1024
#define MAX_VERTS 8192
#define HASH_SIZE 4096
#define MAX_SPRITES 512
#define MAX_POINTS 512
#define W 0x100

enum { OWN_OTHER = 0, OWN_BG = 1, OWN_POLY = 2, OWN_SPRITE = 0x8000, OWN_LINE = 0xFFF0, OWN_SUN = 0xFFF1, OWN_FLAT = 0xFFF2 };   /* owner: 2 + polygon number, 8000h + picture number */
enum { ID_SKY = 0xFFFF, ID_GROUND = 0xFFFE, ID_NONE = 0xFFFD, ID_SPRITE = 0x8000 /* | colour */ };

typedef struct { float x, y; } V2;
typedef struct { uint32_t first; uint16_t n; uint8_t col, par, gnd; } Poly;   /* gnd: lies on the ground */
typedef struct { int32_t x, y; float fx, fy; uint32_t gen; int8_t gnd; } Slot;  /* gnd: 1 on the ground, 0 not */

typedef struct { int32_t x, y; float fx, fy; } Point;           /* a projected object: the game's rounded place, the precise one */

/* the routines that draw pictures, and their variables */
typedef struct {
    int ok;
    uint32_t caller;            /* linear address of the caller (05FA:0000) */
    uint16_t o_sun, o_sun_ret;  /* draws the sun; 0 = not found */
    uint16_t o_world, o_world_ret, o_scale, o_mul, o_angle, o_draw, o_draw_in, o_draw_ret;
    uint16_t v_t1, v_t2;        /* scale by distance / 256 and / 65536 */
    uint16_t v_ptr;             /* far pointer to the table of far pointers */
    uint16_t v_small, v_large;  /* first picture of the sets: of this object, */
    uint16_t v_smallk, v_largek;/* by kind of object */
    uint16_t v_col, v_mir, v_ox, v_oy;
} SprVars;

typedef struct {
    int ok; uint64_t serial;
    /* the view: buffer size, where it is on the screen, the mask */
    int vw, vh, x0, y0, R;
    uint8_t vis[VW_MAX * VH_MAX];       /* 1 = the screen shows this pixel of the 3D view */
    uint8_t buf[VW_MAX / 2 * VH_MAX];   /* the buffer as presented */
    uint16_t own[VW_MAX * VH_MAX];
    uint32_t nib_rgba[16];              /* the game's 16 colours at this hour */
    uint8_t nib_col[16];                /* their numbers in the palette */
    uint32_t noon_rgba[16];             /* and at noon: what the light starts from */
    uint8_t hour, min, sec;
    uint16_t pat[64][2];                /* dither words per colour and row parity */
    uint16_t sky_word; int ground_col, ground_on;
    /* horizon: sky where s * (ay * Y + 120 az) > 0 (Y before the rotation) */
    int hz_ok; BobProj pj; int s;
    int cam_ok; BobCam cam;             /* for the ground dots */
    Poly polys[MAX_POLYS]; int np;
    V2 verts[MAX_VERTS]; int nv;
    Sprite spr[MAX_SPRITES]; uint16_t spr_np[MAX_SPRITES]; int ns;   /* spr_np: polygons drawn before it */
} Frame;

typedef struct {
    int found;                  /* 1 = routines found, -1 = not supported, 0 = not yet */
    uint16_t ds;
    BobVars bv;
    int line_active; uint64_t lines;
    unsigned tries;
    uint8_t bpmap[8192];
    /* the frame being drawn, the one being copied to the screen and the one
     * on the screen */
    Frame *cur, *pend_fr, *shown;
    int hz_ok; BobProj pj;      /* noted at 590A for cur */
    int cam_ok; BobCam cam;
    int s;                      /* sky side (+1/-1), from the game's picture */
    /* projection in floating point, by the rounded result */
    Slot hash[HASH_SIZE]; uint32_t gen;
    int pend_ok; float pend_x, pend_y; int8_t pend_g;
    /* pictures */
    SprVars sv; SpriteCache *sprites;
    int flat;                   /* a polygon drawn as one row of pixels (small or far away) is being drawn */
    int sun_active;             /* the sun is being drawn (1FF1:00BE) */
    int spr_active;             /* a picture is being drawn that is drawn again */
    Point pts[MAX_POINTS]; int npts;
    int pt_ok; float pt_x, pt_y;
    uint16_t angle; uint32_t dist; uint16_t mul_v, mul_f;
    struct { int16_t gx, gy; int n; uint32_t gen; float x, y; } follow[256];
    /* polygon before clipping (DBE0), for the next fill */
    uint16_t pre_list; int pre_ok; uint32_t pre_first; int pre_n, pre_gnd;
    int active;                 /* polygon being filled, -1 = none */
    /* write tracking over both buffers */
    uint32_t lo, len, stride, bsize, bufa, bufb;
    uint8_t *pend, *pold; uint16_t *ptag;
    uint16_t *own;              /* per pixel of the tracked range (2 per byte) */
    /* compose */
    uint32_t low[320 * 200];
    uint16_t *hid; size_t hid_size;
    uint8_t *gmask; size_t gmask_size;   /* ground under each hires pixel (ground dots) */
    uint64_t hid_serial; int hid_n;    /* frame and factor the map was drawn for */
    double hz[3];                      /* its horizon (ga, gb, gc) */
    uint64_t frames, hits, misses, polys;
    /* what the picture in the app's buffer was made from (Machine.hires_keep) */
    struct Look { uint32_t *out; uint64_t serial; int n, plain, light, bands, sources, dots, random, spacing, no_sea; } look;
    uint32_t made[320 * 200]; uint8_t made_hour, made_min, made_sec;
} Hires;

/* where the middle of a picture's middle pixel lies in the game's pixel */
#define SPR_X 0.5f
#define SPR_Y 0.5f

static uint16_t rd16(const Machine *m, uint32_t a) { return (uint16_t)(m->mem[a] | m->mem[a + 1] << 8); }
static int32_t rd32(const Machine *m, uint32_t a) { return (int32_t)((uint32_t)rd16(m, a) | (uint32_t)rd16(m, a + 2) << 16); }

static int match(const uint8_t *p, const uint16_t *sig, size_t n) {
    for (size_t i = 0; i < n; i++) if (sig[i] != W && p[i] != sig[i]) return 0;
    return 1;
}
static long find(const Machine *m, uint32_t lo, uint32_t hi, const uint16_t *sig, size_t n) {
    if (hi > 0xA0000 - n) hi = 0xA0000 - (uint32_t)n;
    for (uint32_t a = lo; a < hi; a++) if (m->mem[a] == sig[0] && match(m->mem + a, sig, n)) return (long)a;
    return -1;
}
/* the 16-bit operand at code offset off, if the opcode bytes before it are op */
static int operand(const Machine *m, uint32_t base, uint16_t off, const uint8_t *op, int nop, uint16_t *out) {
    for (int i = 0; i < nop; i++) if (m->mem[base + (uint16_t)(off - nop + i)] != op[i]) return 0;
    *out = rd16(m, base + off);
    return 1;
}
#define OPND(base, off, out, ...) do { static const uint8_t op_[] = {__VA_ARGS__}; \
    if (!operand(m, base, (uint16_t)(off), op_, (int)sizeof op_, &(out))) return 0; } while (0)

static const uint16_t sig_caller[] = {0xB8, W, W, 0x50, 0x9A, W, W, W, W, 0x83, 0xC4, 0x04, 0x0B, 0xC0, 0x74, 0x14,
    0xFF, 0x36, W, W, 0xB8, 0x01, 0x00, 0x50, 0xB8, W, W, 0x50, 0x9A, W, W, W, W, 0x83, 0xC4, 0x06};
static const uint16_t sig_proj[] = {0x55, 0x8B, 0xEC, 0x57, 0x56, 0x8B, 0x5E, 0x06, 0x8B, 0x46, 0x08, 0xA3, W, W,
    0x0B, 0xC0, 0x79, 0x07, 0xF7, 0xD8, 0xF7, 0xDB, 0x1D, 0x00, 0x00, 0x8B, 0x56, 0x0A};
static const uint16_t sig_cam[] = {0x2B, 0x1E, W, W, 0x1B, 0x06, W, W, 0xA3, W, W, 0x79, 0x07, 0xF7, 0xD8, 0xF7, 0xDB,
    0x1D, 0x00, 0x00, 0x89, 0x1E};
/* the clock: seconds, minutes, hours (inc; cmp 60; reset) */
static const uint16_t sig_clock[] = {0xFE, 0x06, W, W, 0x80, 0x3E, W, W, 0x3C, 0x72, W, 0xC6, 0x06, W, W, 0x00,
    0xFE, 0x06, W, W, 0x80, 0x3E, W, W, 0x3C, 0x72, W, 0xC6, 0x06, W, W, 0x00, 0xFE, 0x06, W, W, 0x80, 0x3E, W, W, 0x18};
static const uint16_t sig_bg[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0xA1, W, W, 0xD1, 0xE0, 0xD1, 0xE0, 0xA3, W, W,
    0xFC, 0xA1, W, W, 0xA3, W, W, 0xA1, W, W, 0xA3, W, W, 0x8B, 0x46, 0x06, 0xBF};

/* the routines and variables, from one place where the game calls the
 * polygon clipper and filler */
static int find_at(BobVars *v, Machine *m, long a) {
    uint16_t cs = rd16(m, (uint32_t)a + 7), cs2 = rd16(m, (uint32_t)a + 31);
    if (cs != cs2) return -1;
    v->cs = cs; v->base = (uint32_t)cs << 4;
    v->o_clip = rd16(m, (uint32_t)a + 5); v->o_poly = rd16(m, (uint32_t)a + 29);
    uint32_t b = v->base;
    if (m->mem[b + (uint16_t)(v->o_poly + 0x362)] != 0xCB) return -1;
    v->o_poly_ret = (uint16_t)(v->o_poly + 0x362);
    long p = find(m, b, b + 0x10000, sig_proj, sizeof sig_proj / 2);
    long c = find(m, b, b + 0x10000, sig_cam, sizeof sig_cam / 2);
    long g = find(m, b, b + 0x10000, sig_bg, sizeof sig_bg / 2);
    if (p < 0 || c < 0 || g < 0) return -1;
    v->o_proj = (uint16_t)(p - b); v->o_cam = (uint16_t)(c - b); v->o_bg = (uint16_t)(g - b);
    if (m->mem[b + (uint16_t)(v->o_proj + 0x72)] != 0xE8) return -1;
    v->o_proj_ret = (uint16_t)(v->o_proj + 0x75);
    v->o_p = (uint16_t)(v->o_proj_ret + rd16(m, b + (uint16_t)(v->o_proj + 0x73)));
    v->o_line = (uint16_t)(v->o_proj + 0x79); v->o_line_ret = (uint16_t)(v->o_line + 0x228);
    if (m->mem[b + v->o_line] != 0x55 || m->mem[b + v->o_line_ret] != 0xCB) return -1;
    uint16_t P = v->o_p, C = v->o_cam, G = v->o_bg;
    OPND(b, P + 0x21, v->v_f86, 0xF7, 0x06);
    OPND(b, P + 0x5D, v->v_f88, 0xF7, 0x06);
    OPND(b, P + 0xA5, v->v_b, 0xF7, 0x26);
    OPND(b, P + 0xB2, v->v_s6, 0x33, 0x06);
    OPND(b, P + 0xBE, v->v_a, 0xF7, 0x26);
    OPND(b, P + 0xCB, v->v_s4, 0x33, 0x06);
    OPND(b, P + 0xEE, v->v_ox1, 0x03, 0x06);
    OPND(b, P + 0xF2, v->v_ox2, 0x03, 0x06);
    OPND(b, P + 0x151, v->v_c9c, 0x2B, 0x16);
    OPND(b, P + 0x166, v->v_oy1, 0x03, 0x06);
    OPND(b, P + 0x16A, v->v_oy2, 0x03, 0x06);
    OPND(b, P + 0x29A, v->v_c9e, 0x1B, 0x16);
    OPND(b, C + 0x190, v->v_ay, 0xF7, 0x26);
    OPND(b, C + 0x1A6, v->v_ays, 0x33, 0x36);
    OPND(b, C + 0xAE, v->v_az, 0xF7, 0x26);
    OPND(b, C + 0xC4, v->v_azs, 0x33, 0x36);
    OPND(b, C + 0x02, v->v_cam[0], 0x2B, 0x1E);
    OPND(b, C + 0x1D, v->v_cam[1], 0x2B, 0x0E);
    OPND(b, C + 0x3A, v->v_cam[2], 0x2B, 0x3E);
    {   /* the matrix: depth from dx, dy, dz; x from dx, dy; y from dx, dy, dz */
        static const uint16_t mo[8] = {0x5A, 0x84, 0xAE, 0xE0, 0x10A, 0x13C, 0x166, 0x190};
        for (int k = 0; k < 8; k++) {
            OPND(b, C + mo[k], v->v_mm[k], 0xF7, 0x26);
            OPND(b, C + mo[k] + 0x16, v->v_ms[k], 0x33, 0x36);
        }
    }
    OPND(b, G + 0x7, v->v_gcol, 0xA1);
    OPND(b, G + 0xAB, v->v_R, 0x2B, 0x06);
    OPND(b, G + 0x111, v->v_gon, 0xF7, 0x06);
    OPND(b, G + 0x4B2, v->v_sky, 0x3B, 0x06);
    OPND(b, G + 0x5C1, v->v_pat, 0x8B, 0x87);
    v->v_hour = v->v_min = v->v_sec = 0;
    long k = find(m, 0x500, 0xA0000, sig_clock, sizeof sig_clock / 2);
    if (k >= 0) { v->v_sec = rd16(m, (uint32_t)k + 2); v->v_min = rd16(m, (uint32_t)k + 18); v->v_hour = rd16(m, (uint32_t)k + 34); }
    /* the present routine (found by the profile's scan: cpu.watch_lin) */
    uint32_t w = m->cpu.watch_lin;
    if (!w || w < b || w >= b + 0x10000) return 0;
    uint16_t o = (uint16_t)(w - b);
    OPND(b, o + 0x07, v->v_rows, 0xA1);
    OPND(b, o + 0x0E, v->v_words, 0xA1);
    OPND(b, o + 0x15, v->v_mstride, 0xA1);
    OPND(b, o + 0x1D, v->v_vofs, 0x8B, 0x1E);
    OPND(b, o + 0x2E, v->v_mask, 0xBB);
    OPND(b, o + 0x81, v->v_ctab, 0x2E, 0x03, 0x1E);
    OPND(b, o + 0x86, v->v_ctab2, 0x2E, 0x8A, 0x87);
    return 1;
}

int bob_find(BobVars *v, Machine *m) {
    /* every match, until one checks out: memory can also hold old copies */
    int r = 0;
    for (long a = 0x500; (a = find(m, (uint32_t)a, 0xA0000, sig_caller, sizeof sig_caller / 2)) >= 0; a++) {
        BobVars t;
        int q = find_at(&t, m, a);
        if (q > 0) { *v = t; return 1; }
        if (q < 0) r = -1;
    }
    return r;
}

/* the routines for the pictures; without them the pictures stay as the game
 * draws them */
static int find_sprites(Hires *h, Machine *m) {
    static const uint16_t sig[] = {0x83, 0xC4, 0x0C, 0xFF, 0x46, 0xE2, 0xFF, 0x46, 0xE8, 0xFE, 0x46, 0xDC, 0x8A, 0x46, 0xF0};
    SprVars *v = &h->sv;
    const BobVars *bv = &h->bv;
    uint32_t b = bv->base;
    for (long a = 0x500 + 0x275; (a = find(m, (uint32_t)a, 0xA0000, sig, sizeof sig / 2)) >= 0; a++) {
        uint32_t A = (uint32_t)a - 0x275;
        uint16_t seg[4], off[4], cam;
        static const uint16_t calls[4] = {0x72, 0xB2, 0x19C, 0x270};
        int ok = m->mem[A] == 0x55;
        for (int i = 0; i < 4; i++) {
            ok = ok && m->mem[A + calls[i]] == 0x9A;
            off[i] = rd16(m, A + calls[i] + 1); seg[i] = rd16(m, A + calls[i] + 3);
            ok = ok && seg[i] == bv->cs;
        }
        if (!ok) continue;
        v->caller = A;
        v->o_scale = off[0]; v->o_angle = off[1]; v->o_mul = off[2]; v->o_draw = off[3];
        v->o_draw_in = (uint16_t)(v->o_draw + 0x77); v->o_draw_ret = (uint16_t)(v->o_draw + 0x7D);
        v->o_world = (uint16_t)(bv->o_p - 0x1B2); v->o_world_ret = (uint16_t)(bv->o_p - 0x28);
        if (m->mem[b + v->o_draw] != 0x55 || m->mem[b + v->o_draw_in] != 0xE8 || m->mem[b + v->o_draw_ret] != 0xCB) return 0;
        if (m->mem[b + v->o_world] != 0x55 || m->mem[b + (uint16_t)(v->o_world_ret - 3)] != 0xE8) return 0;
        if ((uint16_t)(v->o_world_ret + rd16(m, b + (uint16_t)(v->o_world_ret - 2))) != bv->o_p) return 0;
        OPND(b, v->o_world + 0x0A, cam, 0x2B, 0x1E);
        if (cam != bv->v_cam[0]) return 0;
        v->o_sun = (uint16_t)(v->o_angle - 0xF5); v->o_sun_ret = (uint16_t)(v->o_angle - 1);
        if (m->mem[b + v->o_sun] != 0x55 || m->mem[b + v->o_sun_ret] != 0xCB) v->o_sun = v->o_sun_ret = 0;
        OPND(b, v->o_scale + 0x1B, v->v_t1, 0x8A, 0x8F);
        OPND(b, v->o_scale + 0x36, v->v_t2, 0x8A, 0x8F);
        OPND(b, v->o_angle + 0x1D, v->v_col, 0x89, 0x84);
        OPND(b, v->o_draw + 0x89, v->v_mir, 0xF7, 0x06);
        OPND(b, v->o_draw + 0x97, v->v_ox, 0x02, 0x06);
        OPND(b, v->o_draw + 0xA3, v->v_oy, 0x02, 0x06);
        OPND(A, 0x25A, v->v_ptr, 0x03, 0x1E);
        OPND(A, 0x22B, v->v_small, 0x03, 0x06);
        OPND(A, 0x249, v->v_large, 0x03, 0x06);
        OPND(A, 0x204, v->v_smallk, 0x8B, 0x87);
        OPND(A, 0x214, v->v_largek, 0x8B, 0x87);
        return 1;
    }
    return 0;
}

static int find_all(Hires *h, Machine *m) {
    int r = bob_find(&h->bv, m);
    if (r <= 0) return r;
    h->sv.ok = find_sprites(h, m);
    memset(h->bpmap, 0, sizeof h->bpmap);
    const uint16_t bps[] = {h->bv.o_proj, h->bv.o_proj_ret, h->bv.o_clip, h->bv.o_poly, h->bv.o_poly_ret, h->bv.o_bg, h->bv.o_line, h->bv.o_line_ret};
    for (size_t i = 0; i < sizeof bps / sizeof bps[0]; i++) h->bpmap[bps[i] >> 3] |= (uint8_t)(1 << (bps[i] & 7));
    const uint16_t sps[] = {h->sv.o_sun, h->sv.o_sun_ret, h->sv.o_world, h->sv.o_world_ret, h->sv.o_scale, h->sv.o_mul, h->sv.o_angle, h->sv.o_draw_in, h->sv.o_draw_ret};
    if (h->sv.ok)
        for (size_t i = 0; i < sizeof sps / sizeof sps[0]; i++) h->bpmap[sps[i] >> 3] |= (uint8_t)(1 << (sps[i] & 7));
    return 1;
}

static void *hires_create(void) {
    Hires *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->cur = calloc(1, sizeof(Frame)); h->shown = calloc(1, sizeof(Frame)); h->pend_fr = calloc(1, sizeof(Frame));
    h->sprites = sprites_create();
    if (!h->cur || !h->shown || !h->pend_fr || !h->sprites) { sprites_destroy(h->sprites); free(h->cur); free(h->shown); free(h->pend_fr); free(h); return NULL; }
    h->active = -1; h->gen = 1; h->s = 1;
    return h;
}

static void hires_destroy(void *v) {
    Hires *h = v;
    if (!h) return;
    sprites_destroy(h->sprites);
    free(h->cur); free(h->shown); free(h->pend_fr); free(h->pend); free(h->pold); free(h->ptag); free(h->own); free(h->hid); free(h->gmask);
    free(h);
}

static void attach(Hires *h, Machine *m) {
    m->cpu.bp_map = h->bpmap;
    m->cpu.bp_cs = h->bv.cs;
}

static void hires_detach(void *v, Machine *m) {
    (void)v;
    m->cpu.bp_cs = 0;
    m->cpu.sh_len = 0;
}

static int hires_scan(void *v, Machine *m, int in_3d) {
    Hires *h = v;
    if (h->found > 0) {
        /* still there? (the overlay can be reloaded) */
        if (m->mem[h->bv.base + h->bv.o_poly_ret] != 0xCB || m->mem[h->bv.base + h->bv.o_proj] != 0x55) h->found = 0;
        else { attach(h, m); return 1; }
    }
    if (!in_3d) return 0;
    int r = find_all(h, m);   /* also after "not supported": try again */
    if (r > 0) { h->found = 1; attach(h, m); }
    else if (r < 0) h->found = -1;
    return h->found > 0;
}

static const char *hires_state(void *v) {
    Hires *h = v;
    if (!h) return "";
    if (h->found < 0) return "game version not supported";
    if (h->found == 0) return "waiting for flight";
    return "";
}

/* ----------------------------------------------------------- projection */
static double s16(uint16_t w) { return (int16_t)w < 0 ? -1.0 : 1.0; }

void bob_proj(const BobVars *v, const Machine *m, uint16_t ds, BobProj *p) {
    uint32_t d = (uint32_t)ds << 4;
    p->C = rd16(m, d + v->v_b) / 65536.0 * s16(rd16(m, d + v->v_s6));
    p->S = rd16(m, d + v->v_a) / 65536.0 * s16(rd16(m, d + v->v_s4));
    p->ox = (int16_t)rd16(m, d + v->v_ox1) + (int16_t)rd16(m, d + v->v_ox2);
    p->oy = (int16_t)rd16(m, d + v->v_oy1) + (int16_t)rd16(m, d + v->v_oy2);
    p->c9c = (double)(int32_t)((uint32_t)rd16(m, d + v->v_c9c) | (uint32_t)rd16(m, d + v->v_c9e) << 16);
    p->k = rd16(m, d + v->v_f86) ? 0xE8BA / 65536.0 : 0xE9 / 256.0;
    p->ay = rd16(m, d + v->v_ay) / 65536.0 * s16(rd16(m, d + v->v_ays));
    p->az = rd16(m, d + v->v_az) / 65536.0 * s16(rd16(m, d + v->v_azs));
}

void bob_camera(const BobVars *v, const Machine *m, uint16_t ds, BobCam *cam) {
    uint32_t d = (uint32_t)ds << 4;
    double e[8];
    for (int k = 0; k < 8; k++) e[k] = rd16(m, d + v->v_mm[k]) / 65536.0 * s16(rd16(m, d + v->v_ms[k]));
    for (int k = 0; k < 3; k++) cam->pos[k] = rd32(m, d + v->v_cam[k]);
    /* x: e3 dx - e4 dy; y: -e5 dx - e6 dy + e7 dz; depth: e0 dx + e1 dy + e2 dz */
    cam->M[0][0] = e[3];  cam->M[0][1] = -e[4]; cam->M[0][2] = 0;
    cam->M[1][0] = -e[5]; cam->M[1][1] = -e[6]; cam->M[1][2] = e[7];
    cam->M[2][0] = e[0];  cam->M[2][1] = e[1];  cam->M[2][2] = e[2];
}

int bob_line(const BobProj *p, int R, int sky, double l[3]) {
    /* a game point (x, y up) before the rotation: u = x - ox,
     * v = (y - oy + c9c) / k, Y = -u S + v C; the horizon is ay Y + 120 az = 0
     * (camera directions level with the ground); y = R - row */
    double A = -p->ay * p->S, B = p->ay * p->C / p->k;
    l[0] = A; l[1] = -B; l[2] = -A * p->ox + B * (R - p->oy + p->c9c) + 120 * p->az;
    if (sky < 0) { l[0] = -l[0]; l[1] = -l[1]; l[2] = -l[2]; }
    double norm = sqrt(l[0] * l[0] + l[1] * l[1]);
    if (norm < 1e-9) { l[2] = l[2] > 0 ? 1e6 : -1e6; l[0] = l[1] = 0; return 0; }
    l[0] /= norm; l[1] /= norm; l[2] /= norm;
    return 1;
}

void bob_horizon(const BobVars *v, const Machine *m, uint16_t ds, BobHorizon *hz) {
    uint32_t d = (uint32_t)ds << 4;
    BobProj p;
    bob_proj(v, m, ds, &p);
    uint16_t vofs = rd16(m, d + v->v_vofs);
    hz->x0 = vofs % 320; hz->y0 = vofs / 320;
    hz->w = rd16(m, d + v->v_words) * 4; hz->h = rd16(m, d + v->v_rows);
    double l[3];
    bob_line(&p, rd16(m, d + v->v_R), 1, l);
    /* col = x - x0, row = y - y0 */
    hz->l[0] = l[0]; hz->l[1] = l[1]; hz->l[2] = l[2] - l[0] * hz->x0 - l[1] * hz->y0;
    hz->ok = hz->w > 0 && hz->w <= 320 && hz->h > 0 && hz->h <= 200;
}

static unsigned hkey(int32_t x, int32_t y) { return ((unsigned)x * 73856093u ^ (unsigned)y * 19349663u) & (HASH_SIZE - 1); }

static int lookup(Hires *h, int32_t x, int32_t y, float *fx, float *fy, int *gnd) {
    unsigned i = hkey(x, y);
    for (int k = 0; k < 8; k++, i = (i + 1) & (HASH_SIZE - 1)) {
        Slot *s = &h->hash[i];
        if (s->gen != h->gen) return 0;
        if (s->x == x && s->y == y) { *fx = s->fx; *fy = s->fy; *gnd = s->gnd; return 1; }
    }
    return 0;
}

static void store(Hires *h, int32_t x, int32_t y, float fx, float fy, int gnd) {
    unsigned i = hkey(x, y);
    for (int k = 0; k < 8; k++, i = (i + 1) & (HASH_SIZE - 1)) {
        Slot *s = &h->hash[i];
        if (s->gen != h->gen || (s->x == x && s->y == y)) { s->x = x; s->y = y; s->fx = fx; s->fy = fy; s->gen = h->gen; s->gnd = (int8_t)gnd; return; }
    }
    h->hash[hkey(x, y)] = (Slot){x, y, fx, fy, h->gen, (int8_t)gnd};
}

/* E72F entry: the camera point (32 bit each) on the stack */
static void on_proj(Hires *h, Machine *m, CPU *c) {
    uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    double x = rd32(m, sp + 4), y = rd32(m, sp + 8), z = rd32(m, sp + 12);
    h->pend_ok = 0;
    if (z <= 0) return;
    h->ds = c->s[DS];
    BobProj p;
    bob_proj(&h->bv, m, h->ds, &p);
    double C = p.C, S = p.S, ox = p.ox, oy = p.oy, c9c = p.c9c, k = p.k;
    double X = 120.0 * x / z, Y = 120.0 * y / z;
    uint32_t d = (uint32_t)h->ds << 4;
    if (rd16(m, d + h->bv.v_f86) && rd16(m, d + h->bv.v_f88)) Y -= 1;
    h->pend_x = (float)(X * C - Y * S + ox);
    h->pend_y = (float)(k * (X * S + Y * C) - c9c + oy);
    h->pend_ok = 1;
    /* the point's height in the world: on the ground or not (for the
     * ground dots: they go on fields and the sea, not on buildings) */
    BobCam cam;
    bob_camera(&h->bv, m, h->ds, &cam);
    double zw = cam.pos[2] + cam.M[0][2] * x + cam.M[1][2] * y + cam.M[2][2] * z;
    h->pend_g = fabs(zw) < 12.0 + 0.002 * z;
}

/* after the projection: the game's rounded result */
static void on_proj_ret(Hires *h, Machine *m, CPU *c) {
    if (!h->pend_ok || c->r[AX] != 0) { h->pend_ok = 0; return; }
    uint32_t d = (uint32_t)c->s[DS] << 4;
    /* [5F70] and [5F74]: the operands of the first two stores in 43B0 */
    int32_t ix = rd32(m, d + rd16(m, h->bv.base + h->bv.o_p + 0x0E));
    int32_t iy = rd32(m, d + rd16(m, h->bv.base + h->bv.o_p + 0x42));
    if (fabsf(h->pend_x - (float)ix) <= 1.5f && fabsf(h->pend_y - (float)iy) <= 1.5f) { store(h, ix, iy, h->pend_x, h->pend_y, h->pend_g); h->hits++; }
    else h->misses++;
    h->pend_ok = 0;
}

/* ---------------------------------------------------------- pictures */
/* 41FE: a point in the world (an aircraft, an explosion) to the screen */
static void on_world(Hires *h, Machine *m, CPU *c) {
    uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    BobCam cam; BobProj p;
    h->pt_ok = 0;
    bob_camera(&h->bv, m, c->s[DS], &cam);
    bob_proj(&h->bv, m, c->s[DS], &p);
    double d[3], q[3];
    for (int i = 0; i < 3; i++) d[i] = (double)rd32(m, sp + 4 + 4 * (uint32_t)i) - cam.pos[i];
    for (int i = 0; i < 3; i++) q[i] = cam.M[i][0] * d[0] + cam.M[i][1] * d[1] + cam.M[i][2] * d[2];
    if (q[2] <= 0) return;
    double X = 120.0 * q[0] / q[2], Y = 120.0 * q[1] / q[2];
    h->pt_x = (float)(X * p.C - Y * p.S + p.ox);
    h->pt_y = (float)(p.k * (X * p.S + Y * p.C) - p.c9c + p.oy);
    h->pt_ok = 1;
}

static void on_world_ret(Hires *h, Machine *m, CPU *c) {
    if (!h->pt_ok || c->r[AX] != 0) { h->pt_ok = 0; return; }
    h->pt_ok = 0;
    uint32_t d = (uint32_t)c->s[DS] << 4;
    int32_t ix = rd32(m, d + rd16(m, h->bv.base + h->bv.o_p + 0x0E)), iy = rd32(m, d + rd16(m, h->bv.base + h->bv.o_p + 0x42));
    if (fabsf(h->pt_x - (float)ix) > 2.5f || fabsf(h->pt_y - (float)iy) > 2.5f || h->npts >= MAX_POINTS) return;
    h->pts[h->npts++] = (Point){ix, iy, h->pt_x, h->pt_y};
}

/* The outside camera keeps the aircraft it follows on the same pixel, but
 * aims in small jerks that the game's rounding hides. An object that has
 * stayed on the pixel in the middle of the view for a while is kept at its
 * mean place. */
static V2 steady(Hires *h, int obj, int gx, int gy, int mid, V2 p) {
    if (abs(gx - mid) > 1) { h->follow[obj].n = 0; return p; }
    int same = h->follow[obj].n && h->follow[obj].gx == gx && h->follow[obj].gy == gy && h->gen - h->follow[obj].gen <= 1;
    if (!same) { h->follow[obj].n = 0; h->follow[obj].x = p.x; h->follow[obj].y = p.y; }
    h->follow[obj].gx = (int16_t)gx; h->follow[obj].gy = (int16_t)gy;
    if (!same || h->follow[obj].gen != h->gen) {   /* once per frame */
        if (h->follow[obj].n < 1000) h->follow[obj].n++;
        h->follow[obj].x += (p.x - h->follow[obj].x) / 24.f;
        h->follow[obj].y += (p.y - h->follow[obj].y) / 24.f;
        h->follow[obj].gen = h->gen;
    }
    float w = (h->follow[obj].n - 8) / 16.f;
    w = w < 0.f ? 0.f : w > 1.f ? 1.f : w;
    return (V2){p.x + (h->follow[obj].x - p.x) * w, p.y + (h->follow[obj].y - p.y) * w};
}

/* scale / 4 for a distance, without the steps of the game's tables */
static float smooth_scale(const Machine *m, uint32_t t1, uint32_t t2, uint32_t dist) {
    uint32_t hi = dist >> 16;
    if (hi) {
        const uint8_t *tb = m->mem + t2 + (hi & 0xFF);
        return (float)tb[0] + ((float)tb[1] - (float)tb[0]) * (float)(dist & 0xFFFF) / 65536.f;
    }
    /* the table holds whole numbers, far away the same one a few times: the
     * mean of the entries around */
    float at = (float)dist / 256.f, sum = 0, wt = 0, r = at < 60.f ? 1.f + at / 30.f : 3.f;
    for (int i = (int)ceilf(at - r); i <= at + r; i++) {
        if (i < 0 || i > 256) continue;
        float w = r - fabsf(i - at);
        sum += w * m->mem[t1 + (uint32_t)i]; wt += w;
    }
    return wt > 0 ? sum / wt : m->mem[t1 + (dist >> 8)];
}

/* inside 0238: a picture is about to be drawn */
static void on_sprite(Hires *h, Machine *m, CPU *c) {
    const SprVars *v = &h->sv;
    Frame *f = h->cur;
    h->spr_active = 0;
    if (!hires_aircraft || f->ns >= MAX_SPRITES) return;
    uint32_t ss = (uint32_t)c->s[SS] << 4, d = (uint32_t)c->s[DS] << 4;
    uint16_t bp = c->r[BP];
#define ARG(o) rd16(m, ss + (uint16_t)(bp + (o)))
    int gx = (int16_t)ARG(6), gy = (int16_t)ARG(8), sc = ARG(0xA);
    uint16_t po = ARG(0xC), pseg = ARG(0xE), cb = ARG(0);
    uint32_t ret = ((uint32_t)ARG(4) << 4) + ARG(2), data = ((uint32_t)pseg << 4) + po;
    if (sc < 1 || data >= 0xA0000) return;
    Sprite *s = &f->spr[f->ns];
    memset(s, 0, sizeof *s);
    s->img = -1;
    s->ox = (int8_t)m->mem[d + v->v_ox]; s->oy = (int8_t)m->mem[d + v->v_oy];
    /* the scale from the distance, without the steps */
    float scale = sc / 256.f, fac = h->mul_f == 0xFFFF ? 1.f : h->mul_f / 65536.f;
    float t = smooth_scale(m, d + v->v_t1, d + v->v_t2, h->dist);
    int g1 = (int)(h->mul_v * fac + 0.5f), twice = 0;
    if (abs(g1 - sc) <= 1 || (twice = abs(2 * g1 - sc) <= 2)) {
        if ((h->dist >> 16) < 0x100 && fabsf(t * 4.f - h->mul_v) <= 8.f) scale = t * 4.f * fac * (twice ? 2.f : 1.f) / 256.f;
        else scale = h->mul_v * fac * (twice ? 2.f : 1.f) / 256.f;   /* a fixed scale (the followed aircraft) */
    }
    /* the same picture in the large set */
    int obj = -1;
#define LOC(o) rd16(m, ss + (uint16_t)(cb - (o)))
    if (ret == v->caller + 0x275) {
        obj = rd16(m, ss + (uint16_t)(cb + 0x0A)) & 0xFF;
        uint16_t k = (uint16_t)(ARG(-2) * 2), idx = LOC(0x0C), small, large;   /* DI saved on the stack: the kind */
        uint8_t view = m->mem[d + LOC(0x1E)];
        uint16_t word = rd16(m, d + (uint16_t)(LOC(2) + 2 * view));
        if (word & 0x8000) { small = rd16(m, d + v->v_small); large = rd16(m, d + v->v_large); }
        else { small = rd16(m, d + (uint16_t)(v->v_smallk + k)); large = rd16(m, d + (uint16_t)(v->v_largek + k)); }
        uint32_t tab = ((uint32_t)rd16(m, d + v->v_ptr + 2) << 4) + rd16(m, d + v->v_ptr);
        if (small && large && twice && idx == (uint16_t)(small + (word & 0x7FFF)) && idx < 4096 && tab < 0x9C000 &&
            rd16(m, tab + 4u * idx) == po && rd16(m, tab + 4u * idx + 2) == pseg) {
            uint32_t li = (uint32_t)large + (word & 0x7FFF), a = li < 4096 ? ((uint32_t)rd16(m, tab + 4 * li + 2) << 4) + rd16(m, tab + 4 * li) : 0xA0000;
            if (a >= 0x500 && a < 0x9FF00) s->img = sprites_get(h->sprites, m->mem + a, 0xA0000 - a > 16384 ? 16384 : 0xA0000 - a, &s->key);
            /* the same view: half as large, give or take a pixel */
            if (s->img >= 0) { scale *= 0.5f; s->ox *= 2.f; s->oy *= 2.f; }
        }
    }
    if (s->img < 0) s->img = sprites_get(h->sprites, m->mem + data, 0xA0000 - data > 16384 ? 16384 : 0xA0000 - data, &s->key);
    if (s->img < 0) return;
    /* the precise place */
    V2 p = {(float)gx, (float)gy};
    int exact = 0;
    for (int i = h->npts - 1; i >= 0 && !exact; i--)
        if ((int16_t)h->pts[i].x == gx && (int16_t)h->pts[i].y == gy) { p.x = h->pts[i].fx; p.y = h->pts[i].fy; exact = 1; }
    if (obj >= 0 && exact) {
        BobProj pj;
        bob_proj(&h->bv, m, c->s[DS], &pj);
        p = steady(h, obj, gx, gy, (int)pj.ox, p);
    }
    s->x = p.x + SPR_X;
    s->row = (float)rd16(m, d + h->bv.v_R) - p.y + SPR_Y;
    s->scale = scale;
    float w = h->angle * 6.2831853f / 65536.f;
    s->turned = h->angle != 0; s->c = cosf(w); s->s = sinf(w);
    s->mirror = (rd16(m, d + v->v_mir) & 0x8000) != 0;
    for (int i = 0; i < 16; i++) s->cmap[i] = m->mem[d + v->v_col + 2 * (uint32_t)i] & 15;
    f->spr_np[f->ns++] = (uint16_t)f->np;
    h->spr_active = 1;
}

/* ---------------------------------------------------------- polygons */
static int add_verts(Hires *h, Machine *m, uint32_t list, int n, uint32_t *first, int *gnd) {
    Frame *f = h->cur;
    if (n < 3 || n > 64 || f->nv + n > MAX_VERTS) return 0;
    *first = (uint32_t)f->nv;
    int on = 0, off = 0;
    for (int i = 0; i < n; i++) {
        int32_t x = rd32(m, list + 8 * i), y = rd32(m, list + 8 * i + 4);
        float fx = (float)x, fy = (float)y; int g;
        if (lookup(h, x, y, &fx, &fy, &g)) { if (g) on++; else off++; }
        f->verts[f->nv++] = (V2){fx, fy};
    }
    /* corners made by the clipping are not known: the others decide */
    *gnd = on > 0 && off == 0;
    return 1;
}

static void on_clip(Hires *h, Machine *m, CPU *c) {
    uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    uint16_t list = rd16(m, sp + 4); int n = (int16_t)rd16(m, sp + 6);
    Frame *f = h->cur;
    int nv0 = f->nv;
    h->pre_ok = add_verts(h, m, ((uint32_t)c->s[DS] << 4) + list, n, &h->pre_first, &h->pre_gnd);
    if (h->pre_ok) { h->pre_list = list; h->pre_n = n; f->nv = nv0 + n; }
}

static void on_poly(Hires *h, Machine *m, CPU *c) {
    uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    uint16_t list = rd16(m, sp + 4), col = rd16(m, sp + 6), fl = rd16(m, sp + 8);
    Frame *f = h->cur;
    h->active = -1;
    h->flat = (fl & 15) == 15;
    if (h->flat || f->np >= MAX_POLYS) { h->pre_ok = 0; return; }
    Poly p = {0, 0, (uint8_t)(col & 63), 0, 0};
    if (h->pre_ok && h->pre_list == list) { p.first = h->pre_first; p.n = (uint16_t)h->pre_n; p.gnd = (uint8_t)h->pre_gnd; }
    else {
        uint32_t first; int g;
        if (!add_verts(h, m, ((uint32_t)c->s[DS] << 4) + list, fl >> 4, &first, &g)) { h->pre_ok = 0; return; }
        p.first = first; p.n = (uint16_t)(fl >> 4); p.gnd = (uint8_t)g;
    }
    h->pre_ok = 0;
    f->polys[f->np] = p;
    h->active = f->np++;
    h->polys++;
}

/* 590A: sky and ground; note the horizon of this frame */
static void on_bg(Hires *h, Machine *m, CPU *c) {
    (void)m;
    h->ds = c->s[DS];
    bob_proj(&h->bv, m, h->ds, &h->pj);
    h->hz_ok = 1;
    bob_camera(&h->bv, m, h->ds, &h->cam);
    h->cam_ok = 1;
}

static void hires_breakpoint(void *v, Machine *m, CPU *c) {
    Hires *h = v;
    if (h->found <= 0) return;
    uint16_t ip = c->ip;
    if (ip == h->bv.o_proj) on_proj(h, m, c);
    else if (ip == h->bv.o_proj_ret) on_proj_ret(h, m, c);
    else if (ip == h->bv.o_clip) on_clip(h, m, c);
    else if (ip == h->bv.o_poly) on_poly(h, m, c);
    else if (ip == h->bv.o_poly_ret) { h->active = -1; h->flat = 0; }
    else if (ip == h->bv.o_bg) on_bg(h, m, c);
    else if (ip == h->bv.o_line) { h->line_active = 1; h->lines++; }
    else if (ip == h->bv.o_line_ret) h->line_active = 0;
    else if (h->sv.ok) {
        uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
        if (h->sv.o_sun && ip == h->sv.o_sun) h->sun_active = 1;
        else if (h->sv.o_sun && ip == h->sv.o_sun_ret) h->sun_active = 0;
        else if (ip == h->sv.o_world) on_world(h, m, c);
        else if (ip == h->sv.o_world_ret) on_world_ret(h, m, c);
        else if (ip == h->sv.o_scale) h->dist = (uint32_t)rd32(m, sp + 4);
        else if (ip == h->sv.o_mul) { h->mul_v = rd16(m, sp + 4); h->mul_f = rd16(m, sp + 6); }
        else if (ip == h->sv.o_angle) h->angle = rd16(m, sp + 4);
        else if (ip == h->sv.o_draw_in) on_sprite(h, m, c);
        else if (ip == h->sv.o_draw_ret) h->spr_active = 0;
    }
}

/* ------------------------------------------------------ write tracking */
static int pattern_nib(uint16_t w, int x) {
    int k = x & 3, b = k >> 1 ? w >> 8 : w & 0xFF;
    return k & 1 ? b & 15 : b >> 4;
}
static int buf_nib(const Frame *f, int x, int y) {
    uint8_t b = f->buf[(y * f->vw + x) >> 1];
    return x & 1 ? b & 15 : b >> 4;
}

/* the write before this one to byte i: which of its pixels it changed */
static void resolve(Hires *h, Machine *m, uint32_t i) {
    if (!h->pend[i]) return;
    h->pend[i] = 0;
    uint8_t now = m->mem[h->lo + i], old = h->pold[i];
    uint16_t tag = h->ptag[i];
    for (int k = 0; k < 2; k++) {
        int sh = k ? 0 : 4, nn = now >> sh & 15, on = old >> sh & 15;
        int take = nn != on || tag == OWN_BG;
        if (!take && tag >= OWN_POLY && tag < OWN_SPRITE) {
            /* unchanged: still the polygon's own colour there? (edges of a
             * span are written with a mask that keeps the neighbours) */
            Poly *p = &h->cur->polys[tag - OWN_POLY];
            uint32_t a = h->lo + i, rel = a >= h->bufb && a < h->bufb + h->bsize ? a - h->bufb : a - h->bufa;
            uint32_t px = (rel % h->stride) * 2 + (uint32_t)k, row = rel / h->stride;
            uint16_t wd = h->cur->pat[p->col][(row ^ p->par) & 1];
            take = pattern_nib(wd, (int)px) == nn;
        }
        if (take) h->own[i * 2 + (uint32_t)k] = tag;
    }
}

static void hires_data_write(void *v, Machine *m, CPU *c, uint32_t a) {
    Hires *h = v;
    uint32_t i = a - h->lo;
    uint16_t tag = OWN_OTHER;
    if (c->s[CS] == h->bv.cs) {
        /* the polygon filler (DDD8 up to its span routine) or sky and ground */
        if (h->spr_active) tag = (uint16_t)(OWN_SPRITE + h->cur->ns - 1);
        else if (h->active >= 0 && (uint16_t)(c->ip - h->bv.o_poly) < 0x6A0) tag = (uint16_t)(OWN_POLY + h->active);
        else if ((uint16_t)(c->ip - h->bv.o_bg) < 0x620) tag = OWN_BG;
        else if (h->line_active) tag = OWN_LINE;
        else if (h->flat) tag = OWN_FLAT;
        else if (h->sun_active) tag = OWN_SUN;
    }
    for (uint32_t j = i; j <= i + 1 && j < h->len; j++) {
        resolve(h, m, j);
        h->pend[j] = 1; h->pold[j] = m->mem[h->lo + j]; h->ptag[j] = tag;
    }
}

/* -------------------------------------------------------------- present */
static void track(Hires *h, Machine *m, uint32_t a, uint32_t b, uint32_t size) {
    uint32_t lo = a < b ? a : b, hi = (a < b ? b : a) + size;
    if (hi - lo > 0x20000) return;
    if (lo != h->lo || hi - lo != h->len) {
        free(h->pend); free(h->pold); free(h->ptag); free(h->own);
        h->len = hi - lo; h->lo = lo;
        h->pend = calloc(h->len, 1); h->pold = calloc(h->len, 1);
        h->ptag = calloc(h->len, 2); h->own = calloc(h->len * 2, 2);
        if (!h->pend || !h->pold || !h->ptag || !h->own) { h->len = 0; return; }
    }
    m->cpu.sh_lo = h->lo; m->cpu.sh_len = h->len;
}

static void hires_present(void *v, Machine *m, CPU *c) {
    Hires *h = v;
    if (h->found <= 0 && m->vmode == 0x13 && h->tries++ % 30 == 0) {
        /* switched on in flight: look for the routines now, not at the next scan */
        int r = find_all(h, m);
        if (r > 0) { h->found = 1; attach(h, m); }
        else if (r < 0) h->found = -1;
    }
    if (h->found <= 0 || m->vmode != 0x13) return;
    uint32_t sp = ((uint32_t)c->s[SS] << 4) + c->r[SP];
    uint32_t nb = ((uint32_t)rd16(m, sp + 6) << 4) + rd16(m, sp + 4);
    uint32_t ob = ((uint32_t)rd16(m, sp + 10) << 4) + rd16(m, sp + 8);
    uint32_t d = (uint32_t)c->s[DS] << 4;
    int rows = rd16(m, d + h->bv.v_rows), words = rd16(m, d + h->bv.v_words);
    Frame *f = h->cur;
    f->ok = 0;
    uint32_t size = (uint32_t)rows * words * 2;
    if (rows <= 0 || rows > VH_MAX || words <= 0 || words * 4 > VW_MAX) goto reset;
    if (h->len && nb >= h->lo && nb + size <= h->lo + h->len) {
        for (uint32_t i = 0; i < h->len; i++) resolve(h, m, i);
        f->vw = words * 4; f->vh = rows;
        uint16_t vofs = rd16(m, d + h->bv.v_vofs);
        f->x0 = vofs % 320; f->y0 = vofs / 320;
        f->R = rd16(m, d + h->bv.v_R);
        uint16_t mstride = rd16(m, d + h->bv.v_mstride);
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < f->vw; x++) {
                uint8_t mb = m->mem[h->bv.base + (uint16_t)(h->bv.v_mask + y * mstride + (x >> 2))];
                f->vis[y * f->vw + x] = (mb >> (6 - 2 * (x & 3)) & 3) != 0 && f->y0 + y < 200;
                f->own[y * f->vw + x] = h->own[(nb - h->lo) * 2 + (uint32_t)(y * f->vw + x)];
            }
        memcpy(f->buf, m->mem + nb, size);
        uint16_t sel = rd16(m, h->bv.base + h->bv.v_ctab);
        for (int i = 0; i < 16; i++)
            f->nib_rgba[i] = m->palette_rgba[(f->nib_col[i] = m->mem[h->bv.base + (uint16_t)(h->bv.v_ctab2 + sel + i)]) & m->dac_mask];
        for (int i = 0; i < 16; i++)   /* set 6 of the twelve is noon */
            f->noon_rgba[i] = m->palette_rgba[m->mem[h->bv.base + (uint16_t)(h->bv.v_ctab2 + 6 * 16 + i)] & m->dac_mask];
        if (h->bv.v_hour) { f->hour = m->mem[d + h->bv.v_hour]; f->min = m->mem[d + h->bv.v_min]; f->sec = m->mem[d + h->bv.v_sec]; }
        else f->hour = 99;
        f->sky_word = rd16(m, d + h->bv.v_sky);
        f->ground_col = rd16(m, d + h->bv.v_gcol) & 63;
        f->ground_on = rd16(m, d + h->bv.v_gon) != 0;
        /* polygons: which row parity their dither uses */
        for (int i = 0; i < f->np; i++) {
            Poly *p = &f->polys[i];
            if (f->pat[p->col][0] == f->pat[p->col][1]) continue;
            int votes[2] = {0, 0};
            for (int y = 0; y < rows; y += 1)
                for (int x = 0; x < f->vw; x += 3)
                    if (f->own[y * f->vw + x] == OWN_POLY + i) {
                        int nib = buf_nib(f, x, y);
                        for (int q = 0; q < 2; q++) votes[q] += pattern_nib(f->pat[p->col][(y ^ q) & 1], x) == nib;
                    }
            p->par = votes[1] > votes[0];
        }
        f->hz_ok = h->hz_ok;
        f->cam_ok = h->cam_ok; f->cam = h->cam;
        if (h->hz_ok) {
            f->pj = h->pj;
            /* which side is sky: as the game drew it */
            double l[3];
            bob_line(&f->pj, f->R, 1, l);
            int agree = 0, total = 0;
            for (int y = 0; y < rows; y += 2)
                for (int x = 1; x < f->vw; x += 4) {
                    if (f->own[y * f->vw + x] != OWN_BG) continue;
                    int nib = buf_nib(f, x, y), skyn = pattern_nib(f->sky_word, x);
                    double fv = l[0] * x + l[1] * y + l[2];
                    if (fabs(fv) < 0.5) continue;
                    total++; agree += (nib == skyn) == (fv > 0);
                }
            if (total > 20) h->s = agree * 2 >= total ? 1 : -1;
            f->s = h->s;
        }
        f->ok = 1;
        f->serial = ++h->frames;
        Frame *t = h->pend_fr; h->pend_fr = f; h->cur = t;
    }
    h->stride = (uint32_t)words * 2; h->bsize = size; h->bufa = nb; h->bufb = ob;
    track(h, m, nb, ob, size);
reset:
    /* the next frame */
    f = h->cur;
    f->np = 0; f->nv = 0; f->ns = 0; f->ok = 0;
    for (int i = 0; i < 64; i++) { f->pat[i][0] = rd16(m, d + (uint16_t)(h->bv.v_pat + i * 4)); f->pat[i][1] = rd16(m, d + (uint16_t)(h->bv.v_pat + i * 4 + 2)); }
    h->hz_ok = 0; h->cam_ok = 0; h->active = -1; h->pre_ok = 0; h->line_active = 0;
    h->spr_active = 0; h->sun_active = 0; h->flat = 0; h->npts = 0;
    h->gen++;
    if (!h->gen) h->gen = 1;
}

/* the present routine has returned: its frame is on the screen */
static void hires_present_done(void *v, Machine *m, CPU *c) {
    Hires *h = v; (void)m; (void)c;
    if (!h->pend_fr->ok) return;
    Frame *t = h->shown; h->shown = h->pend_fr; h->pend_fr = t;
    h->pend_fr->ok = 0;
}

/* -------------------------------------------------------------- compose */
/* fills polygon id into the hires map: pixel centres inside the outline */
static void fill_poly(uint16_t *map, int W_, int H_, const V2 *v, int n, uint16_t id) {
    float ymin = 1e30f, ymax = -1e30f;
    for (int i = 0; i < n; i++) { if (v[i].y < ymin) ymin = v[i].y; if (v[i].y > ymax) ymax = v[i].y; }
    int y0 = (int)ceilf(ymin - 0.5f), y1 = (int)floorf(ymax - 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 >= H_) y1 = H_ - 1;
    float xs[64];
    for (int y = y0; y <= y1; y++) {
        float cy = y + 0.5f; int nx = 0;
        for (int i = 0; i < n; i++) {
            V2 a = v[i], b = v[(i + 1) % n];
            if ((a.y <= cy) == (b.y <= cy)) continue;
            xs[nx++] = a.x + (cy - a.y) * (b.x - a.x) / (b.y - a.y);
        }
        for (int i = 1; i < nx; i++) for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
        for (int i = 0; i + 1 < nx; i += 2) {
            int xa = (int)ceilf(xs[i] - 0.5f), xb = (int)floorf(xs[i + 1] - 0.5f);
            if (xa < 0) xa = 0;
            if (xb >= W_) xb = W_ - 1;
            for (int x = xa; x <= xb; x++) map[(size_t)y * W_ + x] = id;
        }
    }
}

/* water: a colour whose dither is clearly blue (the sea and rivers are
 * polygons of colour 1 in the missions seen, but the colours are looked up
 * rather than assumed) */
static int is_water(const Frame *f, int col) {
    int r = 0, g = 0, b = 0;
    for (int q = 0; q < 2; q++)
        for (int x = 0; x < 4; x++) {
            uint32_t c = f->nib_rgba[pattern_nib(f->pat[col & 63][q], x)];
            r += c & 0xFF; g += (c >> 8) & 0xFF; b += (c >> 16) & 0xFF;
        }
    return b > r + 8 * 40 && b > g + 8 * 30;
}

/* ground dots (pc/dots.h): points on the ground, projected as the game
 * projects its own corners, drawn where the hires map has bare ground or a
 * polygon lying on the ground */
#define DOT_SOFT 0.42f   /* how much darker than the ground */
typedef struct { const Frame *f; int n; uint32_t *px; int stride, w, h; const uint8_t *mask; float dark; int light; } DotCtx;
/* a dot in the light of the hour (time_of_day=1): weaker, with a soft edge,
 * and paler in the haze, like the ground it lies on. As visible for its size
 * as dots_disc: a dot smaller than a pixel is a weaker pixel */
static void dot_soft(const DotCtx *d, float x, float y, float r, float a) {
    if (r < 0.9f) { a *= r > 0.45f ? sqrtf(r / 0.9f) : 0.7f; r = 0.9f; }
    float out = r * 1.25f + 0.5f, in = r * 0.35f;
    int x0 = (int)floorf(x - out), x1 = (int)ceilf(x + out), y0 = (int)floorf(y - out), y1 = (int)ceilf(y + out);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > d->w - 1) x1 = d->w - 1;
    if (y1 > d->h - 1) y1 = d->h - 1;
    for (int yy = y0; yy <= y1; yy++)
        for (int xx = x0; xx <= x1; xx++) {
            if (!d->mask[yy * d->w + xx]) continue;
            float dx = xx + 0.5f - x, dy = yy + 0.5f - y, t = (out - sqrtf(dx * dx + dy * dy)) / (out - in);
            if (t <= 0) continue;
            if (t > 1) t = 1;
            float k = 1 - DOT_SOFT * a * t * t * (3 - 2 * t);
            uint32_t *p = d->px + (size_t)yy * d->stride + xx, c = *p;
            *p = (c & 0xFF000000u) | (uint32_t)((c >> 16 & 255) * k + .5f) << 16 | (uint32_t)((c >> 8 & 255) * k + .5f) << 8 | (uint32_t)((c & 255) * k + .5f);
        }
}
static void dot_emit(void *v, double wx, double wy, double r, double alpha) {
    DotCtx *d = v; const Frame *f = d->f; const BobCam *cm = &f->cam; const BobProj *p = &f->pj;
    double dx = wx - cm->pos[0], dy = wy - cm->pos[1], dz = -cm->pos[2];
    double cx = cm->M[0][0] * dx + cm->M[0][1] * dy + cm->M[0][2] * dz;
    double cy = cm->M[1][0] * dx + cm->M[1][1] * dy + cm->M[1][2] * dz;
    double cz = cm->M[2][0] * dx + cm->M[2][1] * dy + cm->M[2][2] * dz;
    if (cz < 24) return;
    double X = 120.0 * cx / cz, Y = 120.0 * cy / cz;
    double gx = X * p->C - Y * p->S + p->ox, gy = p->k * (X * p->S + Y * p->C) - p->c9c + p->oy;
    float hx = (float)((gx + 0.5) * d->n), hy = (float)((f->R - gy + 0.5) * d->n);
    float rp = (float)(r * 120.0 / cz * d->n);
    if (hx < -8 || hy < -8 || hx > d->w + 8 || hy > d->h + 8) return;
    if (d->light) {
        double ray[3] = {dx, dy, dz};
        dot_soft(d, hx, hy, rp, (float)alpha * light_clear(ray, cm->pos[2] > 0 ? cm->pos[2] : 0));
        return;
    }
    dots_disc(d->px, d->stride, d->w, d->h, d->mask, hx, hy, rp, (float)alpha, d->dark);
}
/* the light at one row of corners of the game's pixels (see dot_emit for the
 * projection, here the other way round) */
static void light_row(const Frame *f, double y, float *glow, float *haze) {
    const BobProj *p = &f->pj; const BobCam *cm = &f->cam;
    double b = (f->R - (y - 0.5) - p->oy + p->c9c) / p->k;
    for (int x = 0; x <= f->vw; x++) {
        double a = x - 0.5 - p->ox, X = a * p->C + b * p->S, Y = -a * p->S + b * p->C, d[3];
        for (int i = 0; i < 3; i++) d[i] = cm->M[0][i] * X + cm->M[1][i] * Y + cm->M[2][i] * 120;
        light_ray(d, cm->pos[2] > 0 ? cm->pos[2] : 0, glow + x, haze + x);
    }
}
#define SUN_R 12.f   /* the size of the game's sun, in its pixels */
/* where the sun is in the view, in hires pixels; 0 = behind */
static int sun_at(const Frame *f, const double *dir, int n, float *hx, float *hy) {
    const BobProj *p = &f->pj; const BobCam *cm = &f->cam;
    double q[3];   /* the game has it at 10000 * 65536 inches */
    for (int i = 0; i < 3; i++) { q[i] = 0; for (int j = 0; j < 3; j++) q[i] += cm->M[i][j] * (dir[j] * 655360000. - cm->pos[j]); }
    if (q[2] <= 0) return 0;
    double X = 120.0 * q[0] / q[2], Y = 120.0 * q[1] / q[2];
    if (fabs(X) > 2000 || fabs(Y) > 2000) return 0;
    *hx = (float)((X * p->C - Y * p->S + p->ox + 0.5) * n);
    *hy = (float)((f->R - (p->k * (X * p->S + Y * p->C) - p->c9c + p->oy) + 0.5) * n);
    return 1;
}
static void draw_dots(const Frame *f, int n, int light, int grid, int spacing, uint32_t *px, int stride, int w, int h, const uint8_t *mask) {
    DotsCfg c;
    dots_defaults(&c, 1.0 / 12);   /* the world is in inches */
    if (spacing > 0) c.spacing = spacing * 12.0;
    if (grid) c.jitter = 0;
    DotCtx d = {f, n, px, stride, w, h, mask, c.dark, light};
    dots_ground(&c, f->cam.pos[0], f->cam.pos[1], f->cam.pos[2], dot_emit, &d);
}

/* the bands of the sky in the light of the hour: upper edges in game pixels
 * from the horizon, as SWOTL has them */
static const uint8_t sky_edge[L_BANDS - 1] = {3, 6, 9, 13, 18, 24, 31, 41, 54, 72, 94};
#define SKY_RGBA 0xFFFFD351u   /* the game's sky at midday */

static int hires_compose(void *v, Machine *m, int n, uint32_t *out) {
    Hires *h = v;
    Frame *f = h->shown;
    if (h->found <= 0 || !f->ok || m->vmode != 0x13 || !machine_in_3d(m) || n < 2 || n > 4) return 0;
    int w, hh;
    if (!machine_render(m, h->low, &w, &hh) || w != 320 || hh != 200) return 0;
    int OW = 320 * n;
    /* does the screen still show this frame, or the next one that is being
     * copied over it? Not when the map has just been opened or the mission
     * has ended: the game keeps the 3D view in memory. Every pixel counts, the
     * sky too: looking up there is nothing else, and the sky then stayed in
     * the windows of a cockpit that had gone. And the colours must be those of
     * the frame: the game makes them black before another screen comes */
    const Frame *nx = h->pend_fr->ok && h->pend_fr->vw == f->vw && h->pend_fr->vh == f->vh && h->pend_fr->x0 == f->x0 && h->pend_fr->y0 == f->y0 ? h->pend_fr : f;
    const uint8_t *vram = m->mem + 0xA0000;
    int bad = 0, tot = 0; uint8_t dim[16];
    for (int i = 0; i < 16; i++) dim[i] = ((m->palette_rgba[f->nib_col[i] & m->dac_mask] ^ f->nib_rgba[i]) & 0xFFFFFF) != 0;
    for (int row = 0; row < f->vh && f->y0 + row < 200; row += 3)
        for (int col = row % 5; col < f->vw; col += 5) {
            if (!f->vis[row * f->vw + col]) continue;
            int nib = buf_nib(f, col, row); uint8_t v = vram[(f->y0 + row) * 320 + f->x0 + col];
            tot++;
            bad += dim[nib] || (v != f->nib_col[nib] && v != nx->nib_col[buf_nib(nx, col, row)]);
        }
    int plain = tot > 0 && bad * 10 > tot;   /* only enlarged */
    /* The app asks for the picture at every refresh of the monitor, several
     * times per frame of the game: only the rows where something changed are
     * drawn again (hires_keep: the picture is still in out). */
    uint8_t todo[200];
    {
        struct Look l; memset(&l, 0, sizeof l);
        l.out = out; l.serial = f->serial; l.n = n; l.plain = plain; l.light = light_mode; l.bands = m->post_fx; l.sources = m->hires_sources;
        l.dots = m->ground_dots; l.random = m->dots_random; l.spacing = m->dots_spacing; l.no_sea = m->dots_no_sea;
        struct Look o = h->look; o.serial = l.serial;
        int all = !m->hires_keep || memcmp(&l, &o, sizeof l) != 0;
        int view = f->serial != h->look.serial, rows = 0;
        /* the cockpit's light changes with the clock, and the game's colours with the hour */
        if (view && (f->hour != h->made_hour || f->min != h->made_min || f->sec != h->made_sec)) all |= light_mode;
        for (int y = 0; y < 200; y++) {
            int in = y >= f->y0 && y < f->y0 + f->vh;
            todo[y] = all || (view && in) || memcmp(h->made + y * 320, h->low + y * 320, 320 * 4);
            if (todo[y] && in) view = 1;
            rows += todo[y];
        }
        if (!rows) return 1;
        /* the ground dots lie over the finished view: then all of it */
        if (view && !plain) for (int y = f->y0; y < f->y0 + f->vh && y < 200; y++) todo[y] = 1;
        h->look = l; h->made_hour = f->hour; h->made_min = f->min; h->made_sec = f->sec;
        memcpy(h->made, h->low, sizeof h->made);
    }
    int light = !plain && f->cam_ok && f->hz_ok && light_begin(m, f->hour, f->min, f->sec);
    /* the screen enlarged; in the light of the hour what is not the 3D view
     * (the cockpit) gets its own light */
    uint32_t was = 0, is = light ? light_cockpit(0) : 0;
    for (int y = 0; y < 200; y++) {
        if (!todo[y]) continue;
        const uint32_t *src = h->low + y * 320;
        uint32_t *dst = out + (size_t)y * n * OW;
        int r0 = y - f->y0;
        const uint8_t *vis = light && r0 >= 0 && r0 < f->vh ? f->vis + r0 * f->vw : NULL;
        for (int x = 0; x < 320; x++) {
            uint32_t c = src[x];
            if (light && !(vis && x >= f->x0 && x < f->x0 + f->vw && vis[x - f->x0])) {
                if (c != was) { was = c; is = light_cockpit(c); }
                c = is;
            }
            for (int xx = 0; xx < n; xx++) *dst++ = c;
        }
        for (int yy = 1; yy < n; yy++) memcpy(out + ((size_t)y * n + yy) * OW, out + (size_t)y * n * OW, (size_t)OW * 4);
    }
    if (plain) return 1;
    if (f->y0 >= 200 || !todo[f->y0]) return 1;   /* only the cockpit changed */
    int HW = f->vw * n, HH = f->vh * n;
    size_t need = (size_t)HW * HH;
    if (need > h->hid_size) { free(h->hid); h->hid = malloc(need * 2); h->hid_size = h->hid ? need : 0; if (!h->hid) return 0; }
    uint16_t *hid = h->hid;
    /* sky and ground: the horizon at each hires pixel */
    double gx_k = 1.0 / n;
    double ga = 0, gb = 0, gc = 0;   /* f(x, row) = ga x + gb row + gc in game pixels, > 0 sky */
    int fresh = h->hid_serial != f->serial || h->hid_n != n;
    if (!fresh) { ga = h->hz[0]; gb = h->hz[1]; gc = h->hz[2]; }
    else if (f->hz_ok) {
        double l[3];
        bob_line(&f->pj, f->R, f->s, l);
        ga = l[0]; gb = l[1]; gc = l[2];
    }
    for (int y = 0; fresh && y < HH; y++) {
        double row = (y + 0.5) * gx_k - 0.5;
        uint16_t *r = hid + (size_t)y * HW;
#define SKY_AT(x) (ga * (((x) + 0.5) * gx_k - 0.5) + gb * row + gc > 0)
        /* one row crosses the horizon at most once: find where */
        int first = f->hz_ok && SKY_AT(0), lo = 0, hi = HW;   /* lo: as the first pixel, hi: not (or the end) */
        if (f->hz_ok && SKY_AT(HW - 1) != first) { hi = HW - 1; while (hi - lo > 1) { int mid = (lo + hi) / 2; if (SKY_AT(mid) == first) lo = mid; else hi = mid; } }
#undef SKY_AT
        uint16_t a = !f->hz_ok ? ID_NONE : first ? ID_SKY : ID_GROUND, b = first ? ID_GROUND : ID_SKY;
        for (int x = 0; x < hi; x++) r[x] = a;
        for (int x = hi; x < HW; x++) r[x] = b;
    }
    /* polygons in the order drawn */
    V2 tv[64];
    int ns = 0;
    for (int i = 0; fresh && i <= f->np; i++) {
        for (; ns < f->ns && (f->spr_np[ns] <= i || i == f->np); ns++)
            sprites_draw_map(h->sprites, &f->spr[ns], hid, ID_SPRITE, HW, HH, n);
        if (i == f->np) break;
        Poly *p = &f->polys[i];
        for (int k = 0; k < p->n; k++) {
            V2 a = f->verts[p->first + k];
            tv[k].x = (float)((a.x + 0.5) * n);
            tv[k].y = (float)((f->R - a.y + 0.5) * n);
        }
        fill_poly(hid, HW, HH, tv, p->n, (uint16_t)i);
    }
    h->hid_serial = f->serial; h->hid_n = n; h->hz[0] = ga; h->hz[1] = gb; h->hz[2] = gc;
    /* the picture */
    int bands = m->post_fx;
    int dots = m->ground_dots && f->cam_ok && f->hz_ok;
    if (dots && need > h->gmask_size) { free(h->gmask); h->gmask = malloc(need); h->gmask_size = h->gmask ? need : 0; if (!h->gmask) dots = 0; }
    if (dots) memset(h->gmask, 0, need);
    /* which surfaces get dots: the ground and polygons on it, without water
     * if the ini says so */
    uint8_t dotok[MAX_POLYS + 1];
    int dot_ground = 0;
    if (dots) {
        for (int i = 0; i < f->np; i++) dotok[i] = f->polys[i].gnd && !(m->dots_no_sea && is_water(f, f->polys[i].col));
        dot_ground = !(m->dots_no_sea && f->ground_on && is_water(f, f->ground_col));
    }
    /* the light of the hour on the view */
    static float lg[2][VW_MAX + 1], lz[2][VW_MAX + 1]; int lrow = -1;
    const uint32_t *lt[L_SLOTS] = {0};
    float sunx = 0, suny = 0; uint32_t sunc = 0; int sun = 0;
#define LT(slot, c) (lt[slot] ? lt[slot] : (lt[slot] = light_table(slot, c)))
    if (light) {
        double sd[3];
        sun = light_sun(sd, &sunc) && sun_at(f, sd, n, &sunx, &suny);
    }
    int day_sky = (f->nib_rgba[pattern_nib(f->sky_word, 0)] & 0xFFFFFF) == (SKY_RGBA & 0xFFFFFF);   /* the bands are for the sky of midday */
    for (int y = 0; y < HH; y++) {
        int row = y / n, sy = f->y0 + row;
        if (sy >= 200) break;
        double grow = (y + 0.5) * gx_k - 0.5;
        uint32_t *dst = out + (size_t)(sy * n + y % n) * OW + f->x0 * n;
        const uint16_t *r = hid + (size_t)y * HW;
        if (light && row != lrow) {
            if (lrow < 0) light_row(f, row, lg[1], lz[1]);
            memcpy(lg[0], lg[1], sizeof lg[0]); memcpy(lz[0], lz[1], sizeof lz[0]);
            light_row(f, row + 1, lg[1], lz[1]); lrow = row;
        }
        float fy = (y % n + 0.5f) * (float)gx_k;
        for (int col = 0; col < f->vw; col++) {
            int pi = row * f->vw + col;
            if (!f->vis[pi]) continue;
            const uint16_t own = f->own[pi];
            const int nib = buf_nib(f, col, row), skyn = pattern_nib(f->sky_word, col);
            for (int x = col * n; x < (col + 1) * n; x++) {
            if (light) {
                uint16_t o = own, id = r[x];
                float fx = (x % n + 0.5f) * (float)gx_k;
                float g0 = lg[0][col] + (lg[1][col] - lg[0][col]) * fy, g1 = lg[0][col + 1] + (lg[1][col + 1] - lg[0][col + 1]) * fy;
                int g = (int)(g0 + (g1 - g0) * fx + 0.5f), z = 0, slot, use;
                if (o == OWN_SUN && id < ID_SPRITE) o = OWN_BG;
                int land = 0, air = 0, sky = 0;   /* air: stands in the air, without the haze of the ground behind it */
                if (o == OWN_FLAT) { use = nib; land = 1; sky = nib == skyn && id == ID_SKY; }
                else if (o == OWN_OTHER || o == OWN_LINE || id == ID_NONE || (o == OWN_SUN && id == ID_SKY)) { use = nib; air = 1; sky = nib == skyn || o == OWN_SUN; }
                else if (id >= ID_SPRITE && id < ID_SPRITE + 16) { use = id & 15; air = 1; }
                else if (id == ID_SKY) { use = skyn; sky = 1; }
                else if (id == ID_GROUND) { land = 1; use = (o == OWN_BG && nib != skyn) || !(f->ground_on || o >= OWN_SPRITE) ? nib : pattern_nib(f->pat[f->ground_col][row & 1], col); }
                else { const Poly *p = &f->polys[id]; land = p->gnd; use = o == OWN_POLY + id ? nib : pattern_nib(f->pat[p->col][(row ^ p->par) & 1], col); }
                if (dots && o != OWN_OTHER && o != OWN_LINE && o != OWN_FLAT && (id == ID_GROUND ? dot_ground : id < f->np && dotok[id])) h->gmask[(size_t)y * HW + x] = 1;
                if (sky) {
                    double d = ga * ((x + 0.5) * gx_k - 0.5) + gb * grow + gc;
                    int band = 0;
                    while (band < L_BANDS - 1 && d >= sky_edge[band]) band++;
                    slot = L_SKY + band;
                    uint32_t c = LT(slot, bob_sky_colour(bands ? bands : 3, band ? sky_edge[band - 1] : 0))[g];
                    if (sun) {
                        float ex = x + 0.5f - sunx, ey = y + 0.5f - suny, rs = SUN_R * n, q = ex * ex + ey * ey;
                        if (q < (rs + 1) * (rs + 1)) {
                            float a = rs + 0.5f - sqrtf(q);
                            a = a < 0 ? 0 : a > 1 ? 1 : a;
                            uint32_t v = 0xFF000000u;
                            for (int i = 0; i < 24; i += 8) v |= (uint32_t)((c >> i & 255) + ((float)(sunc >> i & 255) - (float)(c >> i & 255)) * a + 0.5f) << i;
                            c = v;
                        }
                    }
                    dst[x] = c;
                    continue;
                }
                if (!air) {
                    float z0 = lz[0][col] + (lz[1][col] - lz[0][col]) * fy, z1 = lz[0][col + 1] + (lz[1][col + 1] - lz[0][col + 1]) * fy;
                    z = (int)(z0 + (z1 - z0) * fx + 0.5f);
                }
                slot = (land ? L_LAND : L_THING) + use;
                dst[x] = LT(slot, f->noon_rgba[use])[z * L_GLOW + g];
                continue;
            }
            uint16_t o = own;
            if (o == OWN_OTHER || o == OWN_SUN || o == OWN_FLAT) continue;
            if (o == OWN_LINE) { if (m->hires_sources) dst[x] = 0xFF00FFFFu; continue; }
            if (o == OWN_BG && !f->hz_ok) continue;
            uint16_t id = r[x];
            if (dots && (id == ID_GROUND ? dot_ground : id < f->np && dotok[id])) h->gmask[(size_t)y * HW + x] = 1;
            int use;
            uint32_t c;
            if (id >= ID_SPRITE && id < ID_SPRITE + 16) use = id & 15;
            else if (id == ID_NONE) use = nib;
            else if (id == ID_SKY) {
                if (bands && f->hz_ok && day_sky) {
                    double d = ga * ((x + 0.5) * gx_k - 0.5) + gb * grow + gc;
                    dst[x] = bob_sky_colour(bands, d);
                    continue;
                }
                use = skyn;
            } else if (id == ID_GROUND) {
                if (o == OWN_BG && nib != skyn) use = nib;
                else if (f->ground_on || (o >= OWN_SPRITE && o < OWN_LINE)) use = pattern_nib(f->pat[f->ground_col][row & 1], col);
                else use = nib;
            } else {
                Poly *p = &f->polys[id];
                use = o == OWN_POLY + id ? nib : pattern_nib(f->pat[p->col][(row ^ p->par) & 1], col);
            }
            c = f->nib_rgba[use];
            if (m->hires_sources) {
                uint32_t t = id >= ID_SPRITE && id < ID_SPRITE + 16 ? 0xFFC0C000u : o == OWN_BG ? 0xFF00C000u : 0xFFC00000u;
                c = ((c >> 1) & 0x7F7F7F) + ((t >> 1) & 0x7F7F7F) + 0xFF000000u;
            }
            dst[x] = c;
            }
        }
    }
    if (dots) draw_dots(f, n, light, !m->dots_random, m->dots_spacing, out + (size_t)f->y0 * n * OW + f->x0 * n, OW, HW, (200 - f->y0) * n < HH ? (200 - f->y0) * n : HH, h->gmask);
    return 1;
}

static void hires_debug(void *v, Machine *m, FILE *out) {
    Hires *h = v; (void)m;
    Frame *f = h->shown;
    if (getenv("LWAC_HPOLY"))
        for (int i = 0; i < f->np; i++) {
            Poly *p = &f->polys[i];
            fprintf(out, "[poly] %d col=%d par=%d n=%d:", i, p->col, p->par, p->n);
            for (int k = 0; k < p->n; k++) fprintf(out, " (%.2f,%.2f)", f->verts[p->first + k].x, f->verts[p->first + k].y);
            fprintf(out, "\n");
        }
    fprintf(out, "[hires] pictures: found=%d, %d in this frame\n", h->sv.ok, f->ns);
    fprintf(out, "[hires] lines=%llu found=%d cs=%04X frames=%llu polys=%llu proj hit=%llu miss=%llu | shown: ok=%d np=%d view %dx%d at %d,%d R=%d hz=%d s=%d ay=%.4f az=%.4f C=%.4f S=%.4f\n",
        (unsigned long long)h->lines, h->found, h->bv.cs, (unsigned long long)h->frames, (unsigned long long)h->polys, (unsigned long long)h->hits, (unsigned long long)h->misses,
        f->ok, f->np, f->vw, f->vh, f->x0, f->y0, f->R, f->hz_ok, f->s, f->pj.ay, f->pj.az, f->pj.C, f->pj.S);
}

const GameView bob_view = {
    .create = hires_create,
    .destroy = hires_destroy,
    .scan = hires_scan,
    .detach = hires_detach,
    .present = hires_present,
    .present_done = hires_present_done,
    .breakpoint = hires_breakpoint,
    .data_write = hires_data_write,
    .compose = hires_compose,
    .debug = hires_debug,
    .state = hires_state,
};
