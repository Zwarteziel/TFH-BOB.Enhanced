/* BOB Enhanced - light that follows the clock of the mission. GPL-3.0-or-later. */
#ifndef LIGHT_H
#define LIGHT_H
#include <stdint.h>
#include "machine.h"
#define L_GLOW 48                 /* steps towards the sun */
#define L_HAZE 64                 /* steps into the distance */
#define L_BANDS 12                /* bands of the sky */
/* kinds of colour: the game's 16 colours on the ground, those of everything
 * else, the bands of the sky from the horizon up */
enum { L_LAND = 0, L_THING = 16, L_SKY = 32, L_SLOTS = L_SKY + L_BANDS };
extern int light_mode;            /* time_of_day= : 1 = the light follows the clock of the mission, 0 = the game's own colours (default) */
/* the light at this time of the mission; 0 = off: draw the picture as the
 * game has it */
int light_begin(const Machine *m, int hour, int minute, int second);
void light_ray(const double *dir, double height, float *glow, float *haze);  /* world: x east, y north, z up */
float light_clear(const double *dir, double height);   /* 1 = no haze on the ground in that direction .. 0 */
const uint32_t *light_table(int slot, uint32_t c);     /* colour c as that kind: [haze * L_GLOW + glow] */
uint32_t light_cockpit(uint32_t c);
int light_sun(double *dir, uint32_t *c);               /* where the sun stands and its colour; 0 = it is down */
#endif
