#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <stdint.h>
#include "gamedata_counts.h"

#define GD_NUM_SUBS   GD_NUM_SUBS_V      /* submarine types 0..38 */
#define GD_NUM_CREW   GD_NUM_CREW_V      /* crew ids 0..39 (0..31 in save.sub.crew.unlock, 32..39 in save.p3.sub.crew.unlock) */
#define GD_NUM_LEVELS GD_NUM_LEVELS_V    /* online ranks (XP table) */

#define GD_SUB_BASE   36                 /* types 0..35 live in *.unlock2 / *.owned, 36..38 in save.p3.* */
#define GD_SUB_LEGACY 23                 /* save.sub.unlock (v1.0 array) covers types 0..22 */
#define GD_P3_SUBS    3

extern const char *const GD_SUB_NAMES[GD_NUM_SUBS];
extern const char *const GD_CREW_NAMES[GD_NUM_CREW];
extern const int32_t GD_XP[GD_NUM_LEVELS];

#endif
