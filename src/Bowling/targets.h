#ifndef C07_BOWLING_TARGETS_H
#define C07_BOWLING_TARGETS_H
#include "marker.h"
#define BT_TABLE_RVA 0x3f0610u
#define BT_RECORDS 16u
#define BT_SLOTS 4u
#define BT_STRIDE 68u
#define BT_TABLE_SIZE (BT_RECORDS * BT_STRIDE)
BOOL BT_ParseCoordinate(const WCHAR *, float *);
BOOL BT_ParseDistance(const WCHAR *, float *);
BOOL BT_Validate(BYTE *, BM_Log);
/* Returns 1 when enabled/applied, 0 when disabled/missing, -1 on rejection. */
int BT_Apply(BYTE *, const WCHAR *, BM_Log);
#endif
