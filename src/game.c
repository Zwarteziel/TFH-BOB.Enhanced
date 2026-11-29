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
#include "game.h"
#include "machine.h"

static void defaults(Config *c) { c->graphics = 0; c->detail = 2; }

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
 * any PC. With frame_rate set, the frame rate no longer follows the CPU
 * speed the game measured (mips=10 gave 83 and a game 3x too slow at 30
 * frames per second), so the estimate is set to the frame rate held. The
 * word is found through the code that stores it. */
static const uint16_t sig_est[] = {0x89, 0x46, 0xF8, 0x3D, 0x03, 0x00, 0x76, 0x06, 0xA3, W, W, 0xEB, 0x07, 0x90, 0xC7, 0x06};
static uint16_t est_off;

static int match(const uint8_t *p, const uint16_t *sig, size_t n);

static void frame_estimate(Machine *m) {
    if (m->pace_fps <= 0 || !machine_in_3d(m) || !m->present_ds) return;
    size_t n = sizeof sig_est / 2;
    if (!est_off)
        for (uint32_t a = 0x500; a < 0xA0000 - n; a++)
            if (m->mem[a] == 0x89 && match(m->mem + a, sig_est, n)) { est_off = (uint16_t)(m->mem[a + 9] | m->mem[a + 10] << 8); break; }
    if (!est_off) return;
    uint32_t lin = ((uint32_t)m->present_ds << 4) + est_off;
    int want = (int)(m->pace_fps + 0.5);
    int cur = m->mem[lin] | m->mem[lin + 1] << 8;
    if (cur < 3 || cur > 400) return; /* not the word we expect: leave it */
    if (cur != want) { m->mem[lin] = (uint8_t)want; m->mem[lin + 1] = (uint8_t)(want >> 8); }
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

const GameInfo GAME = {
    .name = "Their Finest Hour Enhanced",
    .short_name = "tfh",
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
};
