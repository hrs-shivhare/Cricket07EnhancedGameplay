#ifndef CRICKET07_ENHANCED_GAMEPLAY_H
#define CRICKET07_ENHANCED_GAMEPLAY_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef enum EG_Channel {
    EG_MAIN, EG_SETTINGS, EG_BOWLING, EG_FIELDING, EG_LINEUPS, EG_SLIDERS, EG_STROKE, EG_DELIVERIES
} EG_Channel;

extern HMODULE EG_Module;
extern BOOL EG_BowlingEnabled, EG_FieldingEnabled;
extern BOOL EG_SpeedScaledTiming;
extern BOOL EG_TimeMistimedPower;
extern BOOL EG_UseContactForMistimedPower;
BOOL EG_BallMarkerLead(float *seconds);
BOOL EG_ReadBatTimingWidths(int table,int advance,double shot_scale,double *window,double *ideal);
double EG_SloggerPowerFactor(void);
double EG_InputPowerContactWeight(void);
double EG_InputPowerBallSpeedFactor(void);
void EG_Log(EG_Channel channel, const char *source, const char *message);
#endif
