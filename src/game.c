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
#include "icon.inc"
#include "bob.h"
#include "sprites.h"
#include "machine.h"
#include "light.h"
#include "host.h"
#include "bob_menu.h"

static int campaign_hours;   /* see campaign_hour */
static int look_up = 1;         /* ini look_up: hat up and keypad 0 look up */

static void defaults(Config *c) { c->graphics = 0; c->detail = 2; c->sky_bands = 3; look_up = 1;
    strcpy(c->pad[9], "G"); strcpy(c->pad[10], "P");   /* LB, RB: to a gunner, to the pilot; the core has the rudder there, which this game does not have */
}

static void ini_write(FILE *f, const Config *c) {
    fprintf(f,
        "; Graphics: vga (VGA/MCGA, 320x200; mostly the EGA artwork with a few\n"
        "; extra colours for sky, ground and cockpit) or ega (640x200, 16 colours)\n"
        "graphics=%s\n"
        "; Ground detail 0-2 (2 = most)\n"
        "detail=%d\n"
        "; Look up (an addition: the game has no up view) with the hat or right stick\n"
        "; pushed up and with keypad 0: as far up as the game's own down view (keypad\n"
        "; 5) looks down. 1 = on (default), 0 = hat up looks down, as in the game\n"
        "look_up=%d\n"
        "; Aircraft, smoke and explosions in the high-resolution 3D view (hires): 0 = as\n"
        "; the game draws them, 1 = at the high resolution, 2 = also with smooth edges\n"
        "; (default)\n"
        "hires_aircraft=%d\n"
        "; Time of day in the high-resolution 3D view (hires): 1 = the light follows the\n"
        "; clock of the mission, with dawn, day, dusk and night, a glow round the sun and\n"
        "; haze in the distance; 0 = the game's own colours for each hour (default).\n"
        "; Ctrl+T switches it. It only changes what you see\n"
        "time_of_day=%d\n"
        "; Hour at which the missions of a campaign start: 0 = as the game draws it, from\n"
        "; 10 to 17 (default); 1 = from 5 to 20, so also at first light and at dusk\n"
        "campaign_hours=%d\n",
        c->graphics == 1 ? "ega" : "vga", c->detail, look_up, hires_aircraft, light_mode, campaign_hours);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (!strcmp(k, "graphics")) { c->graphics = !strcasecmp(v, "ega") ? 1 : 0; return 1; }
    if (!strcmp(k, "detail")) { c->detail = atoi(v); return 1; }
    if (!strcmp(k, "look_up")) { look_up = atoi(v) != 0; return 1; }
    if (!strcmp(k, "campaign_hours")) { campaign_hours = atoi(v) != 0; return 1; }
    if (!strcmp(k, "time_of_day")) { light_mode = atoi(v) != 0; return 1; }
    if (!strcmp(k, "hires_aircraft")) { int n = atoi(v); hires_aircraft = n < 0 ? 0 : n > 2 ? 2 : n; return 1; }
    return 0;
}

/* Ctrl+T: the light follows the clock of the mission, on / off */
static int key(Machine *m, int sdl, int down, int repeat, int mods) {
    if (sdl != 23 || !(mods & 0xC0) || (mods & 0x303)) return 0;   /* SDL_SCANCODE_T; SDL_KMOD_CTRL without Shift or Alt */
    if (!down || repeat) return 1;
    light_mode = !light_mode;
    host_ini_set("game", "time_of_day", light_mode ? "1" : "0");
    host_status(!light_mode ? "Time of day: off (the game's own colours)" :
                m->hires ? "Time of day: the light follows the clock of the mission" :
                "Time of day: on, shows in the high-resolution view (Ctrl+F4)");
    return 1;
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    (void)joy; /* the game asks whether a joystick is used */
    int det = c->detail < 0 ? 0 : (c->detail > 2 ? 2 : c->detail);
    snprintf(out, n, "%c %d %c", c->graphics == 1 ? 'E' : 'V', det, c->sound == 1 || c->sound == 2 ? 'A' : 'I');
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
static void label_up(Machine *m);
static void leave_check(Machine *m);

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
 * The horizon is the game's own: the camera matrix says which camera
 * directions are level with the ground, the projection where they land on
 * the screen (see hires.c and bob.h). Both are read when the game presents
 * a frame (frame_shown), so the bands belong to the frame on the screen.
 * This holds in every view. Only the picture changes, not the game. */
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
static BobVars bv;
static int bv_found;            /* 1 found, 0 not yet, -1 unknown version */
static BobHorizon shown_hz;     /* the horizon of the frame on the screen */

static void frame_shown(Machine *m) {
    static unsigned tries;
    leave_check(m);
    label_up(m);
    shown_hz.ok = 0;
    if (!m->post_fx || m->vmode != 0x13 || !m->present_ds) return;
    if (bv_found > 0 && m->mem[bv.base + bv.o_cam] != 0x2B) bv_found = 0;   /* overlay reloaded */
    if (bv_found <= 0 && (tries++ & 63) == 0) bv_found = bob_find(&bv, m);     /* not every frame */
    if (bv_found > 0) bob_horizon(&bv, m, m->present_ds, &shown_hz);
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
    if (w != 320 || h != 200 || !shown_hz.ok) return;   /* VGA only */
    const BobHorizon *z = &shown_hz;
    int x1 = z->x0 + z->w, y1 = z->y0 + z->h;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = z->y0; y < y1; y++) {
        uint32_t *row = px + y * w;
        double d0 = z->l[1] * y + z->l[2];
        for (int x = z->x0; x < x1; x++)
            if (row[x] == SKY_RGBA) row[x] = bob_sky_colour(m->post_fx, z->l[0] * x + d0);
    }
}

/* Look up. The game's views are a switch on the view number (1-5); the
 * down view (5) asks for the direction 0x7000 (pitch; 0x4000 is ahead, so
 * 67.5 degrees down) at heading 0 relative to the aircraft, and the game
 * turns that into the camera, the horizon and everything else. The up view
 * is the down view with 0x1000 there (67.5 degrees up): the game's own
 * camera, so aircraft above are drawn as in any other view. The cockpit
 * stays the one of the down view; its label says UP (below). */
static const uint16_t sig_down[] = {0xF7, 0xD8, 0xA3, W, W, 0xB8, 0x00, W, 0x50, 0x2B, 0xC0, 0x50, 0x0E, 0xE8, W, W, 0x83, 0xC4, 0x04};
#define DOWN_IMM 7             /* the high byte of the direction in it */
static uint32_t down_at;       /* linear address of that code, 0 = not found */
static int up_view;            /* 1 = the down view looks up */
static int leaving;            /* up view left for another view the game has not shown yet */
static int leave_frames;       /* frames since then (for when the view number is not found) */
/* the view number: a byte the views switch on (0 = ahead, 1-5, 5 = down) */
static const uint16_t sig_vsw[] = {0xA0, W, W, 0x2A, 0xE4, 0x3D, 0x01, 0x00, 0x74, W, 0x3D, 0x02, 0x00, 0x74, W,
                                   0x3D, 0x03, 0x00, 0x74, W, 0x3D, 0x04, 0x00, 0x74, W, 0x3D, 0x05, 0x00};
static uint32_t vsw_at;        /* linear address of that code, 0 = not found */

static void apply_up(Machine *m) {
    uint32_t a = down_at;
    const size_t n = sizeof sig_down / 2;
#define DOWN_OK(p) (match(m->mem + (p), sig_down, n) && (m->mem[(p) + DOWN_IMM] == 0x70 || m->mem[(p) + DOWN_IMM] == 0x10))
    if (!a || !DOWN_OK(a)) {
        down_at = a = 0;
        for (uint32_t p = 0x500; p < 0xA0000 - n; p++)
            if (m->mem[p] == 0xF7 && DOWN_OK(p)) { down_at = a = p; break; }
        if (!a) return;
    }
    m->mem[a + DOWN_IMM] = (up_view || leaving) && look_up ? 0x10 : 0x70;
#undef DOWN_OK
}

/* The panel's view label: DOWN (white letters, 5 rows, on black) becomes
 * UP while the down view looks up. Its place differs per aircraft (above the
 * artificial horizon, on the window frame, in the middle of the panel), so it
 * is looked for on the screen. Only where the game's own DOWN is on the
 * screen (VGA), so nothing else is ever drawn over. */
static int lbl_at = 108 * 320 + 149;   /* where it was last; first that of the Spitfire and Hurricane */
static const char *const lbl_down[5] = {
    "111000110010001010010", "100101001010001011010", "100101001010101011110",
    "100101001001010010110", "111000110001010010010" };
static const char *const lbl_up[5] = {
    "100101110", "100101001", "100101110", "100101000", "011001000" };
static void label_put(uint8_t *v, const char *const *pat, int w, int dx) {
    for (int r = 0; r < 5; r++) {
        for (int x = 0; x < 21; x++) v[lbl_at + r * 320 + x] = 0;
        for (int x = 0; x < w; x++) if (pat[r][x] == '1') v[lbl_at + r * 320 + dx + x] = 15;
    }
}
static int label_is(const uint8_t *v, int at, const char *const *pat, int w, int dx) {
    for (int r = 0; r < 5; r++)
        for (int x = 0; x < 21; x++) {
            int on = x >= dx && x < dx + w && pat[r][x - dx] == '1';
            if (v[at + r * 320 + x] != (on ? 15 : 0)) return 0;
        }
    return 1;
}
static int label_find(const uint8_t *v) {
    if (label_is(v, lbl_at, lbl_down, 20, 0)) return 1;
    for (int y = 0; y <= 200 - 5; y++)
        for (int x = 0; x <= 320 - 21; x++)
            if (v[y * 320 + x] == 15 && label_is(v, y * 320 + x, lbl_down, 20, 0)) { lbl_at = y * 320 + x; return 1; }
    return 0;
}
/* the game draws the label only when the view changes: put back DOWN when
 * the down view looks down again */
static void label_up(Machine *m) {
    if (m->vmode != 0x13) return;
    uint8_t *v = m->mem + 0xA0000;
    int up = (up_view || leaving) && look_up;
    if (up && !label_is(v, lbl_at, lbl_up, 9, 5) && label_find(v)) label_put(v, lbl_up, 9, 5);
    else if (!up && label_is(v, lbl_at, lbl_up, 9, 5)) label_put(v, lbl_down, 20, 0);
}

/* The view the game shows now (0 = ahead, 1-5; 5 = down), -1 = not known. */
static int view_now(Machine *m) {
    const size_t n = sizeof sig_vsw / 2;
    if (!vsw_at || !match(m->mem + vsw_at, sig_vsw, n)) {
        vsw_at = 0;
        for (uint32_t p = 0x500; p < 0xA0000 - n; p++)
            if (m->mem[p] == 0xA0 && match(m->mem + p, sig_vsw, n)) { vsw_at = p; break; }
        if (!vsw_at) return -1;
    }
    if (!m->present_ds) return -1;
    return m->mem[((uint32_t)m->present_ds << 4) + (m->mem[vsw_at + 1] | m->mem[vsw_at + 2] << 8)];
}

/* While leaving the up view for another view, the down view keeps looking
 * up (and its label says UP) until the game shows that other view: else
 * it would look down, with DOWN on the panel, for a frame or two. */
static void leave_check(Machine *m) {
    if (!leaving) return;
    int v = view_now(m);
    if ((v >= 0 && v != 5) || ++leave_frames > 30) { leaving = 0; apply_up(m); }
}

/* the hat or right stick: up is keypad 0, the up view (below) */
static int look(Machine *m, int dir, int key) {
    (void)m;
    if (!look_up) return key;
    return dir == 3 ? 0x52 : key;
}

/* Every key the game gets, from the keyboard, a gamepad or stick button
 * (set to KP0 or KP5 in the ini) or the hat: keypad 0 (not used by the
 * game) is the up view, the down view (keypad 5) looking up; keypad 5
 * looks down again; the other keypad keys choose the game's own views. */
static int key_filter(Machine *m, int sc, int ext, int down) {
    static int inject;
    if (inject || ext || !look_up || !machine_in_3d(m)) return 0;
    if (sc == 0x52) {
        if (down) { up_view = 1; leaving = 0; apply_up(m); }
        inject = 1; machine_key(m, 0x4C, 0, down); inject = 0;
        return 1;
    }
    if (down && sc == 0x4C) { up_view = 0; leaving = 0; apply_up(m); }
    else if (down && sc >= 0x47 && sc <= 0x51 && sc != 0x4A && sc != 0x4E && (up_view || leaving)) {
        up_view = 0; leaving = 1; leave_frames = 0;
    }
    return 0;
}

/* The Air Combat Classics edition (1993) adds a last step to the joystick
 * calibration: centre the stick once more. Answered for the player too. */
static void classics_calibration(Machine *m) {
    static const char ask[] = "lower right\n\0then click button.\0\0Center joystick";
    static int looked;
    if (m->joy_autocal != 1 || looked > 30) return;   /* only in the first half minute */
    looked++;
    for (uint32_t a = 0x500; a < 0xA0000 - sizeof ask; a++)
        if (m->mem[a] == 'l' && !memcmp(m->mem + a, ask, sizeof ask - 1)) { m->joy_autocal = 2; return; }
}

/* The campaign draws the hour of each mission: random number, and al,7; add
 * al,10; mov [hour],al, so 10 to 17. campaign_hours=1 makes that and al,15;
 * add al,5: 5 to 20, from first light to dusk. The screen with the date, the
 * colours and the sun all follow from that hour. */
static void campaign_hour(Machine *m) {
    static const uint16_t sig[] = {0x24, W, 0x04, W, 0xA2, W, W, 0x80, 0x3E, W, W, 0x00, 0x74, 0x03, 0xE9};
    static uint32_t at;
    size_t n = sizeof sig / 2;
#define DRAW(c) (((c)[1] == 7 && (c)[3] == 10) || ((c)[1] == 15 && (c)[3] == 5))
    if (!at || !match(m->mem + at, sig, n) || !DRAW(m->mem + at)) {
        at = 0;
        if (!campaign_hours) return;
        for (uint32_t a = 0x500; a < 0xA0000 - n && !at; a++)
            if (m->mem[a] == 0x24 && match(m->mem + a, sig, n) && DRAW(m->mem + a)) at = a;
        if (!at) return;
    }
#undef DRAW
    m->mem[at + 1] = campaign_hours ? 15 : 7;
    m->mem[at + 3] = campaign_hours ? 5 : 10;
}

static void scan(Machine *m) {
    campaign_hour(m);
    classics_calibration(m);
    frame_estimate(m);
    apply_up(m);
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
    .icon = icon_px,
    .icon_size = icon_px_size,
    .exe = {"BOB.EXE", NULL},
    .files_hint = " and the FLTS, PI and SCREENS folders",
    .original = "Their Finest Hour (1989)",
    .ega_monitor = 0,
    .args_example = "V 2 A",
    .default_mips = 3,
    .default_fps = 30,
    .even_frames = 1,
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
    .look = look,
    .key_filter = key_filter,
    .key = key,
    .menu = bob_menu,
    .menu_theme = "ice",
    .menu_custom = bob_menu_custom,
    .menu_actions = bob_menu_actions,
    .view = &bob_view,
    .view_help = "; Experimental high-resolution 3D view (VGA only; Ctrl+F4 switches it): sky,\n; ground and polygons (land, sea, fields, buildings) are drawn at 2, 3 or 4\n; times the resolution, and so are the aircraft; the cockpit stays as it is.\n; 0 = off\n",
    .post_help = "; Bands of colour in the sky in the flight view (VGA only): 3 = subtle, ending\n; in the game's own sky colour (default), 2 = subtle, as SWOTL draws them,\n; 1 = light to deep blue, 0 = the game's single sky colour\n",
    .dots_help = "; Ground dots (an addition, not in the original): points fixed on the ground\n; that show your height above it when flying low. Only with the high-resolution\n; 3D view. 1 = on, 0 = off (default). Ctrl+D switches them during the game\n",
    .dots_spacing = 120,
};
