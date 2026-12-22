#ifndef C07_SWING_TEMPLATE_H
#define C07_SWING_TEMPLATE_H
#include "marker.h"
BOOL ST_ReadSetting(const WCHAR *,BM_Log);
BOOL ST_Install(BYTE *,BOOL,BM_Log);
void ST_Force(BYTE *);
void ST_Bridge(void);
#endif
