/* Their Finest Hour Enhanced - game profile for the Lucasfilm WW2 Air Combat
 * core (see core/src/game.h). GPL-3.0-or-later.
 *
 * Their Finest Hour: The Battle of Britain (Lucasfilm Games, 1989). Works
 * with version 1.0 (BOB.EXE of 2 October 1989) and the 1.1 update
 * ("Version 1.1 7/24/90"). Command line: BOB <graphics> <ground detail>
 * <sound>, e.g. BOB V 2 A: V = VGA/MCGA (mode 13h), E = EGA (mode 0Eh,
 * 640x200), detail 0-2 (2 = most), A = AdLib, I = PC speaker. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>
#include "game.h"
#include "machine.h"

static void defaults(Config *c) { c->graphics = 0; c->detail = 2; c->sky_bands = 3; }

static void ini_write(FILE *f, const Config *c) {
    fprintf(f,
        "; Graphics: vga (VGA/MCGA, 320x200; mostly the EGA artwork with a few\n"
        "; extra colours for sky, ground and cockpit) or ega (640x200, 16 colours)\n"
        "graphics=%s\n"
        "; Ground detail 0-2 (2 = most)\n"
        "detail=%d\n",
        c->graphics == 1 ? "ega" : "vga", c->detail);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (!strcmp(k, "graphics")) { c->graphics = !strcasecmp(v, "ega") ? 1 : 0; return 1; }
    if (!strcmp(k, "detail")) { c->detail = atoi(v); return 1; }
    return 0;
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    (void)joy; /* the game asks whether a joystick is used */
    int det = c->detail < 0 ? 0 : (c->detail > 2 ? 2 : c->detail);
    snprintf(out, n, "%c %d %c", c->graphics == 1 ? 'E' : 'V', det, c->sound ? 'A' : 'I');
}

/* The 3D view is written to the screen once per frame by a routine that the
 * menus never use (it writes only what changed since the previous frame):
 * for VGA a copy that converts two 16-colour pixels per byte, for EGA one
 * that writes the planes. Found in version 1.0 at linear 2D05C and 2B04C
 * (load segment 01D1); the data addresses are wildcards. The core counts the
 * calls of the routine at cpu.watch_lin (frames, machine_in_3d). */
#define W 0x100 /* any byte */
static const uint16_t sig_vga[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0xA1, W, W, 0x2E, 0xA3, W, W, 0xA1, W, W, 0x2E, 0xA3, W, W,
    0xA1, W, W, 0x2E, 0xA3, W, W, 0x8B, 0x1E, W, W, 0x2E, 0x89, 0x1E, W, W, 0x8B, 0x1E, W, W, 0x2E, 0x89, 0x1E, W, W,
    0xBB, W, W, 0x2E, 0x89, 0x1E, W, W, 0xC5, 0x76, 0x06, 0xC4, 0x7E, 0x0A, 0xFC};
static const uint16_t sig_ega[] = {0x55, 0x8B, 0xEC, 0x1E, 0x56, 0x57, 0x2E, 0xC7, 0x06, W, W, 0x00, 0x00, 0xA1, W, W, 0x2E, 0xA3, W, W,
    0xA1, W, W, 0x2E, 0xA3, W, W, 0xA1, W, W, 0x2E, 0xA3, W, W, 0x8B, 0x1E, W, W, 0x2E, 0x89, 0x1E, W, W};

static int match(const uint8_t *p, const uint16_t *sig, size_t n) {
    for (size_t i = 0; i < n; i++) if (sig[i] != W && p[i] != sig[i]) return 0;
    return 1;
}

/* Speed compensation. At start TFH times 5000 calls of a routine against its
 * 236.7 Hz timer and keeps 500 / ticks in a word of its data (1.0: DS:AC32,
 * 1.1: DS:AC52; minimum 3): an estimate of the frame rate. Everything moves
 * by (its speed) / (that estimate) per frame, so the game keeps real time on
 * any PC, and at the start of a mission further values are derived from it
 * (the guns' rate of fire, for one). With frame_rate set, the frame rate no
 * longer follows the CPU speed the game measured (mips=10 gave 83: a game,
 * and later only its guns, 3x too slow at 30 frames per second), so the
 * estimate is made the frame rate held: the code that stores it is changed
 * to store that number (always take its "minimum" branch, with the minimum
 * set to the frame rate), and in flight the word itself is kept at it. A
 * second measurement (65535 loops timed with the BIOS clock, the ticks
 * looked up in a table; it runs later and has the last word) gets "mov
 * ax,<frame rate>" in place of the table lookup. */
static const uint16_t sig_est[] = {0x89, 0x46, 0xF8, 0x3D, 0x03, 0x00, W /* 76 jna */, 0x06, 0xA3, W, W, 0xEB, 0x07, 0x90,
    0xC7, 0x06, W, W, W, 0x00};
static const uint16_t sig_est2[] = {0x83, 0xFB, 0x0A, 0x73, 0x11, 0x32, 0xE4, 0x8A, 0x87, W, W, 0xA3, W, W};
static uint32_t est_code, est2_code;
static uint16_t est_off;

static int match(const uint8_t *p, const uint16_t *sig, size_t n);

static void frame_estimate(Machine *m) {
    if (m->pace_fps <= 0) return;
    size_t n = sizeof sig_est / 2;
    int want = (int)(m->pace_fps + 0.5);
    if (want < 3) want = 3;
    if (want > 255) want = 255;
    uint8_t *c = est_code ? m->mem + est_code : NULL;
    if (!c || !match(c, sig_est, n) || c[9] != c[16] || c[10] != c[17]) {
        est_code = 0;
        for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
            if (m->mem[a] == 0x89 && match(m->mem + a, sig_est, n) && m->mem[a + 9] == m->mem[a + 16] && m->mem[a + 10] == m->mem[a + 17]) {
                est_code = a; est_off = (uint16_t)(m->mem[a + 9] | m->mem[a + 10] << 8);
                break;
            }
        if (!est_code) return;
        c = m->mem + est_code;
    }
    c[6] = 0xEB;            /* jna -> jmp: always the minimum branch */
    c[18] = (uint8_t)want;  /* ... and the minimum is the frame rate */
    size_t n2 = sizeof sig_est2 / 2;
    if (!est2_code)
        for (uint32_t a = 0x500; a < 0xA0000 - n2; a++)
            if (m->mem[a] == 0x83 && match(m->mem + a, sig_est2, n2) && m->mem[a + 12] == c[9] && m->mem[a + 13] == c[10]) { est2_code = a; break; }
    if (est2_code) {        /* xor ah,ah; mov al,[bx+table] -> mov ax,<frame rate>; 3x nop */
        uint8_t *q = m->mem + est2_code + 5;
        if ((q[0] == 0x32 && q[1] == 0xE4 && q[2] == 0x8A && q[3] == 0x87) || q[0] == 0xB8) {
            q[0] = 0xB8; q[1] = (uint8_t)want; q[2] = 0; q[3] = q[4] = q[5] = 0x90;
        } else est2_code = 0;
    }
    /* the game's data segment: DS at its frame-present call, or before the
     * first flight its stack segment (Microsoft C: DS = SS = DGROUP) */
    uint16_t ds = m->present_ds ? m->present_ds : m->cpu.s[SS];
    uint32_t lin = ((uint32_t)ds << 4) + est_off;
    int cur = m->mem[lin] | m->mem[lin + 1] << 8;
    if (cur < 3 || cur > 400) return; /* not the word we expect: leave it */
    if (cur != want) { m->mem[lin] = (uint8_t)want; m->mem[lin + 1] = (uint8_t)(want >> 8); }
}

/* Bands of colour in the sky (sky_bands=1), as SWOTL has them: the game
 * paints its whole sky in one colour (VGA 20,52,63, used for nothing else);
 * every sky pixel gets a shade by its distance from the horizon: light at
 * the horizon, deeper blue above, in steps of 7 pixels.
 *
 * The horizon comes from the attitude of the view: the code that sets up the
 * camera each frame copies the pitch (+90 degrees, 65536 = 360) to a word and
 * the roll (negated) to another (1.0: DS:A020 and DS:A146; found through that
 * code). A line through the screen follows from those with the game's
 * projection, measured on 60 frames of a flight: centre 158.4,65.1, scale
 * -127.3 / -113.0 pixels, camera 3.9 degrees down (median error 1.2 pixels).
 * Pitch and roll are noted when the game presents a frame (frame_shown), so
 * the bands belong to the frame on the screen, not to the one being drawn.
 * That holds for the forward view. The other views (keypad 1-9 but 8, while
 * held; the game keeps the key in a word, 1.0 DS:C4CA, found through the code
 * that picks the view) show the horizon elsewhere: there it is taken from
 * the picture, where the sky colour meets sea or land (and kept for half a
 * second when it leaves the picture). Only the picture changes, not the
 * game. */
#define SKY_RGBA 0xFFFFD351u /* R 81, G 211, B 255 */
/* sky_bands=1: seven shades from light to deep blue, 7 pixels each */
static const uint32_t sky_blue[] = {0xFFFFE896u, 0xFFFFDE75u, SKY_RGBA, 0xFFF6BA3Cu, 0xFFE8A02Cu, 0xFFD68620u, 0xFFC26E18u};
/* sky_bands=2: the bands SWOTL draws (taken from a SWOTL picture): near
 * white at the horizon to light cyan above, narrow near the horizon and
 * wider higher up; upper edges in pixels from the horizon */
static const uint32_t sky_swotl[] = {0xFFF7F7BAu, 0xFFF7F7AEu, 0xFFF7F7A2u, 0xFFF7F78Au, 0xFFF7F769u,
    0xFFF7EF5Du, 0xFFF7E75Du, 0xFFF7E359u, 0xFFF7DF55u, 0xFFF7DB51u};
static const uint8_t sky_swotl_edge[] = {3, 6, 9, 13, 18, 24, 31, 41, 54};
/* sky_bands=3: the same subtle steps and widths, ending in the game's own
 * sky colour (81,211,255) instead of SWOTL's: red as in SWOTL, green 28 above
 * the sky colour at the horizon, blue full */
static const uint32_t sky_tfh[] = {0xFFFFEFBAu, 0xFFFFEFAEu, 0xFFFFEFA2u, 0xFFFFEF8Au, 0xFFFFEF69u, 0xFFFFE75Du, 0xFFFFDF5Du, 0xFFFFDB59u, 0xFFFFD755u, 0xFFFFD351u};
#define NB(a) (int)(sizeof a / sizeof a[0])
#define CAM_CX 158.4
#define CAM_CY 65.1
#define CAM_FX (-127.3)
#define CAM_FY (-113.0)
#define CAM_TILT (-0.0675)

static const uint16_t sig_att[] = {0xD1, 0xE7, 0x8B, 0x85, W, W, 0xA3, W, W, 0x8B, 0x85, W, W, 0xA3, W, W,
    0x8B, 0x85, W, W, 0xF7, 0xD8, 0xA3, W, W};
static uint32_t att_code;
static uint16_t att_pitch, att_roll;
static const uint16_t sig_view[] = {0x83, 0x3E, W, W, 0x01, 0x74, 0x15, 0x83, 0x3E, W, W, 0x37, 0x74, 0x0E, 0x83, 0x3E, W, W, 0x31, 0x74, 0x07, 0x83, 0x3E, W, W, 0x34};
static uint32_t view_code;
static uint16_t view_key;
static int shown_ok, shown_view; static int16_t shown_pitch, shown_roll; /* noted at the last present */

static void find_attitude(Machine *m) {
    size_t n = sizeof sig_att / 2, nv = sizeof sig_view / 2;
    if (!att_code || !match(m->mem + att_code, sig_att, n)) {
        att_code = 0;
        for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
            if (m->mem[a] == 0xD1 && match(m->mem + a, sig_att, n)) {
                att_code = a;
                att_pitch = (uint16_t)(m->mem[a + 14] | m->mem[a + 15] << 8);
                att_roll = (uint16_t)(m->mem[a + 23] | m->mem[a + 24] << 8);
                break;
            }
    }
    if (!view_code || !match(m->mem + view_code, sig_view, nv)) {
        view_code = 0;
        for (uint32_t a = 0x500; a < 0xA0000 - nv; a++)
            if (m->mem[a] == 0x83 && match(m->mem + a, sig_view, nv)) {
                view_code = a; view_key = (uint16_t)(m->mem[a + 2] | m->mem[a + 3] << 8);
                break;
            }
    }
}

static void frame_shown(Machine *m) {
    static int tries;
    if (!m->post_fx) return;
    if ((!att_code || !view_code) && (tries++ & 63) == 0) find_attitude(m);  /* not every frame */
    shown_ok = att_code && view_code && m->present_ds;
    if (!shown_ok) return;
    const uint8_t *ds = m->mem + ((uint32_t)m->present_ds << 4);
    shown_pitch = (int16_t)((ds[att_pitch] | ds[att_pitch + 1] << 8) - 16384);
    shown_roll = (int16_t)(ds[att_roll] | ds[att_roll + 1] << 8);
    int key = ds[view_key] | ds[view_key + 1] << 8;
    shown_view = key >= '1' && key <= '9' && key != '8';
}

static int is_ground(uint32_t c) {
    int r = c & 0xFF, g = c >> 8 & 0xFF, b = c >> 16 & 0xFF;
    return (b > 120 && r < 100 && g < 100) || (g > r + 20 && g > b + 20);
}

/* horizon as A x + B y + C (pixels, > 0 on the sky side, |(A,B)| = 1) */
typedef struct { double a, b, c; } Line;

static int attitude_line(Machine *m, Line *l) {
    (void)m;
    if (!shown_ok) return 0;
    double u = 6.283185307179586 / 65536, ph = shown_roll * u, th = shown_pitch * u + CAM_TILT;
    /* cos th (sin ph (x-cx)/fx + cos ph (y-cy)/fy) - sin th > 0 is sky */
    double a = cos(th) * sin(ph) / CAM_FX, b = cos(th) * cos(ph) / CAM_FY;
    double c = -a * CAM_CX - b * CAM_CY - sin(th);
    double k = sqrt(a * a + b * b);
    if (k < 1e-6) k = 1e-6;   /* straight up or down: horizon far away */
    l->a = a / k; l->b = b / k; l->c = c / k;
    return 1;
}

/* the colour of the sky d pixels above the horizon, for sky_bands=mode */
uint32_t bob_sky_colour(int mode, double d) {
    if (mode == 2 || mode == 3) {
        int band = 0;
        while (band < NB(sky_swotl_edge) && d >= sky_swotl_edge[band]) band++;
        return mode == 2 ? sky_swotl[band] : sky_tfh[band];
    }
    int band = d <= 0 ? 0 : (int)(d / 7.0);
    if (band >= NB(sky_blue)) band = NB(sky_blue) - 1;
    return sky_blue[band];
}

static void sky_bands(Machine *m, uint32_t *px, int w, int h) {
    static Line pic; static double pic_t = -1e9; /* last horizon from the picture (other views) */
    if (w != 320) return;                         /* VGA only */
    int nsky = 0;
    for (int i = 0; i < w * h; i += 7) nsky += px[i] == SKY_RGBA;
    if (!nsky) return;
    /* the horizon in the picture: first sky/ground meeting in every other column */
    static int hx[160]; static double hy[160];
    int nh = 0;
    for (int x = 0; x < w; x += 2)
        for (int y = 1; y < h; y++) {
            uint32_t a = px[(y - 1) * w + x], b = px[y * w + x];
            if ((a == SKY_RGBA && is_ground(b)) || (is_ground(a) && b == SKY_RGBA)) { hx[nh] = x; hy[nh] = y - 0.5; nh++; break; }
        }
    Line att, use;
    int have_att = attitude_line(m, &att) && !shown_view, from_pic = 0;
    if (have_att) pic_t = -1e9;   /* forward view: the attitude decides */
    else if (nh >= 8) {
        {
            /* not the forward view (or no attitude): fit the picture */
            double k = 0, c = 0;
            for (int pass = 0; pass < 2; pass++) {
                double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
                for (int i = 0; i < nh; i++) {
                    if (pass && fabs(hy[i] - (k * hx[i] + c)) > 3) continue;
                    sx += hx[i]; sy += hy[i]; sxx += (double)hx[i] * hx[i]; sxy += hx[i] * hy[i]; n++;
                }
                if (n < 6 || n * sxx - sx * sx == 0) break;
                k = (n * sxy - sx * sy) / (n * sxx - sx * sx);
                c = (sy - k * sx) / n;
            }
            /* y = kx + c as a line; the sky side is where most sky is */
            double norm = 1 / sqrt(1 + k * k), sum = 0;
            pic.a = k * norm; pic.b = -norm; pic.c = c * norm;
            for (int i = 0; i < w * h; i += 13)
                if (px[i] == SKY_RGBA) sum += pic.a * (i % w) + pic.b * (i / w) + pic.c;
            if (sum < 0) { pic.a = -pic.a; pic.b = -pic.b; pic.c = -pic.c; }
            pic_t = m->time_us;
            from_pic = 1;
        }
    }
    if (have_att) use = att;
    else if (from_pic || (m->time_us - pic_t < 500000.0)) use = pic;
    else { use.a = use.b = 0; use.c = 1e9; }  /* nothing known: top band */
    for (int y = 0; y < h; y++) {
        uint32_t *row = px + y * w;
        double d0 = use.b * y + use.c;
        for (int x = 0; x < w; x++) {
            if (row[x] != SKY_RGBA) continue;
            row[x] = bob_sky_colour(m->post_fx, use.a * x + d0);
        }
    }
}

static void scan(Machine *m) {
    frame_estimate(m);
    int vga = m->vmode == 0x13;
    const uint16_t *sig = vga ? sig_vga : sig_ega;
    size_t n = vga ? sizeof sig_vga / 2 : sizeof sig_ega / 2;
    uint32_t w = m->cpu.watch_lin;
    if (w && match(m->mem + w, sig, n)) return;
    m->cpu.watch_lin = 0;
    for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
        if (m->mem[a] == 0x55 && match(m->mem + a, sig, n)) { m->cpu.watch_lin = a; break; }
}

/* After the intro the game asks "Are you using a joystick?" (Y/N); with Y it
 * asks to centre the stick, then upper left and lower right, each with the
 * button. The answer is typed for the player and the calibration is
 * answered by the core (joy_autocal). */
static void startup_keys(const Config *c, int joy, uint8_t *codes) {
    (void)c;
    codes[0] = joy ? 0x15 /* Y */ : 0x31 /* N */;
}

extern const GameView bob_view;

const GameInfo GAME = {
    .name = "BOB Enhanced",
    .short_name = "bob",
    .exe = {"BOB.EXE", NULL},
    .files_hint = " and the FLTS, PI and SCREENS folders",
    .original = "Their Finest Hour (1989)",
    .ega_monitor = 0,
    .args_example = "V 2 A",
    .default_mips = 3,
    .default_fps = 30,
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .startup_keys = startup_keys,
    .startup_delay_ms = 3000,
    .joy_autocal = 1,
    .scan = scan,
    .post_render = sky_bands,
    .frame_shown = frame_shown,
    .view = &bob_view,
    .view_help = "; Experimental high-resolution 3D view (VGA only; Ctrl+F4 switches it): sky,\n; ground and polygons (land, sea, fields, buildings) are drawn at 2, 3 or 4\n; times the resolution; aircraft and the cockpit stay as they are. 0 = off\n",
    .post_help = "; Bands of colour in the sky in the flight view (VGA only): 3 = subtle, ending\n; in the game's own sky colour (default), 2 = subtle, as SWOTL draws them,\n; 1 = light to deep blue, 0 = the game's single sky colour\n",
};
