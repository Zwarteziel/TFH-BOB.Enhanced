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
    .ega_monitor = 1,
    .args_example = "V 2 A",
    .default_mips = 3,
    .defaults = defaults,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .startup_keys = startup_keys,
    .startup_delay_ms = 3000,
    .joy_autocal = 1,
};
