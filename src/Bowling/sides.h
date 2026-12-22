#ifndef C07_BOWLING_SIDES_H
#define C07_BOWLING_SIDES_H
#include "marker.h"

typedef enum BowlingSideChance {
    BS_RIGHT_PACE, BS_LEFT_PACE, BS_OFF_SPIN, BS_SLOW_LEFT_ARM,
    BS_LEG_SPIN, BS_CHINAMAN, BS_CHANCE_COUNT
} BowlingSideChance;

BOOL EG_BowlingSideChance(BowlingSideChance group,double *chance);
BOOL BS_Install(BYTE *image,BM_Log log);
BOOL BS_InstallHooks(BYTE *image,BM_Log log);
void BM_THISCALL BS_PrepareAnimation(BYTE *bowler);
int BM_THISCALL BS_FinishSelection(BYTE *bowler);
int __cdecl BS_OpenInnings(BYTE *match);

#endif
