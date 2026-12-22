#ifndef C07_WIDE_LIMITS_H
#define C07_WIDE_LIMITS_H
#include "marker.h"
#define WL_RVA 0x1d37c0u
#define WL_MOVEMENT_CALL_RVA (WL_RVA+0x1dbu)
enum { WL_LIMITED_OFF, WL_LIMITED_LEG, WL_TEST_OFF, WL_TEST_LEG, WL_COUNT };
typedef struct WL_Settings { float metres[WL_COUNT]; } WL_Settings;
void WL_ReadSettings(const WCHAR *, WL_Settings *, BM_Log);
BOOL WL_Validate(BYTE *, BM_Log);
BOOL WL_Apply(BYTE *, const WL_Settings *, BM_Log);
BOOL WL_InstallMovement(BYTE *, BM_Log);
BOOL WL_ShouldForgiveOffside(BYTE *, const float *);
void WL_OffsideBridge(void);
#endif
