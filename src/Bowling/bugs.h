#ifndef C07_BOWLING_BUGS_H
#define C07_BOWLING_BUGS_H
#include "marker.h"
enum { BF_METER, BF_CPU, BF_SCATTER, BF_COUNT };
typedef struct BF_Settings { BOOL enabled[BF_COUNT]; } BF_Settings;
typedef struct BF_Context { LONG status[BF_COUNT]; } BF_Context;
void BF_ReadSettings(const WCHAR *,BF_Settings *,BM_Log);
BOOL BF_Validate(BYTE *,unsigned,BM_Log);
void BF_Apply(BF_Context *,BYTE *,const BF_Settings *,BM_Log);
void BF_SubtractFixed(BYTE *,int);
void BF_SubtractBridge(void);
typedef struct BF_ScatterSample { float marker_size, distance; } BF_ScatterSample;
BOOL BF_InstallScatterObservation(BYTE *,BM_Log);
void BF_RecordScatter(const BYTE *,float);
BOOL BF_TakeScatter(const BYTE *,BF_ScatterSample *);
void BF_ScatterBridge(void);
#endif
