#ifndef C07_SWING_LANDING_H
#define C07_SWING_LANDING_H
#include "marker.h"
#define SW_RELEASE_RVA 0x16d208u
#define SW_BALL_SIZE 0x310u
typedef struct SW_Observation {
    uint32_t serial,delivery,applied,samples;
    float original_target[3],shifted_target[3];
    float signed_peak,shift_x,duration,speed;
} SW_Observation;
BOOL SW_ReadSetting(const WCHAR *,BM_Log);
BOOL SW_Validate(BYTE *,BM_Log);
BOOL SW_Install(BYTE *,BOOL,BM_Log);
BOOL SW_Eligible(unsigned);
BOOL SW_MeasurePeak(BYTE *,const BYTE *,float *,unsigned *);
BOOL SW_LastObservation(SW_Observation *,size_t);
BOOL SW_SelectedReleaseSpeed(const BYTE *bowler,double *speed);
BOOL SW_ActualReleaseSpeed(double *speed);
BOOL SW_LiveDeliveryBounces(unsigned *bounces);
uint32_t BM_THISCALL SW_Release(BYTE *,const float *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
#endif
