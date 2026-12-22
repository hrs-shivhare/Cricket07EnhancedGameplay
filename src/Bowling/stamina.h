#ifndef C07_BOWLING_STAMINA_H
#define C07_BOWLING_STAMINA_H
#include "marker.h"
#define WH_ADD_RVA 0x168660u
#define WH_BETWEEN_RVA 0x1685a0u
#define WH_PATCH_SIZE 5u
/* Full original bodies contain only internal relative branches and an absolute
 * reference to the native25 cap; they can be copied without relative fixups. */
typedef struct WH_Context {
    BYTE *image;
    BYTE *native_add;
    BYTE *native_between;
} WH_Context;
BOOL WH_ReadSetting(const WCHAR *, BM_Log);
BOOL WH_Validate(BYTE *, BM_Log);
BOOL WH_Install(WH_Context *, BYTE *, BOOL, BM_Log);
void WH_AddBridge(void);
void WH_BetweenBridge(void);
void WH_AddFixed(BYTE *, int);
void WH_BetweenFixed(BYTE *);
#endif
