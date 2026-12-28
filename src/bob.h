/* BOB Enhanced - the game's 3D routines and variables, shared by the
 * high-resolution view (hires.c) and the sky bands (game.c). GPL-3.0-or-later. */
#ifndef BOB_H
#define BOB_H
#include "machine.h"

typedef struct {
    uint16_t cs;
    uint32_t base;              /* CS << 4 */
    /* routines (offsets in CS) */
    uint16_t o_proj, o_proj_ret, o_p, o_cam, o_bg, o_clip, o_poly, o_poly_ret, o_line, o_line_ret;
    /* variables (DS offsets, CS for the mask and colour table), read from the code */
    uint16_t v_a, v_b, v_s4, v_s6, v_ox1, v_ox2, v_oy1, v_oy2, v_c9c, v_c9e, v_f86, v_f88;
    uint16_t v_ay, v_ays, v_az, v_azs;
    uint16_t v_gcol, v_R, v_gon, v_sky, v_pat;
    uint16_t v_rows, v_words, v_mstride, v_vofs, v_mask, v_ctab, v_ctab2;
    /* world -> camera (the routine at o_cam): camera position, the matrix's
     * magnitudes and their sign words */
    uint16_t v_cam[3], v_mm[8], v_ms[8];
    /* the clock of the mission (bytes); 0 = not found */
    uint16_t v_hour, v_min, v_sec;
} BobVars;

/* 1 = found, 0 = not (yet), -1 = this is not a version we know */
int bob_find(BobVars *v, Machine *m);

/* the projection as the game holds it now (DS = the game's data segment) */
typedef struct { double C, S, ox, oy, c9c, k, ay, az; } BobProj;
void bob_proj(const BobVars *v, const Machine *m, uint16_t ds, BobProj *p);

/* the camera in the world (world units are inches; x, y level, z up,
 * the ground at z = 0): position, and the matrix from (dx, dy, dz) to the
 * camera's (x right, y up, depth); the roll comes after the projection */
typedef struct { double pos[3]; double M[3][3]; } BobCam;
void bob_camera(const BobVars *v, const Machine *m, uint16_t ds, BobCam *cam);

/* the horizon in the 3D buffer (col, row; row 0 at the top, R = [74C2]):
 * l[0] col + l[1] row + l[2] = distance in pixels, > 0 on the sky side
 * (sky = +1 or -1 for the side). Returns 0 if the view has no horizon
 * direction (looking straight up or down). */
int bob_line(const BobProj *p, int R, int sky, double l[3]);

/* the horizon of the frame being presented, in screen pixels (x, y of the
 * 320 x 200 screen): l[0] x + l[1] y + l[2] > 0 is sky. With the view's
 * place and size. */
typedef struct { int ok; double l[3]; int x0, y0, w, h; } BobHorizon;
void bob_horizon(const BobVars *v, const Machine *m, uint16_t ds, BobHorizon *hz);
#endif
