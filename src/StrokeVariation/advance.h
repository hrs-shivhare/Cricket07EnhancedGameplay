#ifndef CRICKET07_STROKE_ADVANCE_H
#define CRICKET07_STROKE_ADVANCE_H

#include "native_windows.h"

#define SV_ADVANCE_CENTRE 4.2
#define SV_ADVANCE_LATE_LIMIT (-2.8)
#define SV_ADVANCE_EARLY_LIMIT 11.2

#ifdef __cplusplus
extern "C" {
#endif

/* CPU retains the stock countdown/class mapping and its chosen animation. */
typedef struct SV_AdvanceCpuTiming {
    double countdown;
    int source_class;
    int base_class;
    double fraction;
} SV_AdvanceCpuTiming;

int SV_AdvanceCpuCapture(double countdown,const SV_NativeZone records[7],
                         double coordinate,SV_AdvanceCpuTiming *out);
int SV_AdvanceCpuResolve(const SV_AdvanceCpuTiming *sample,int final_class,
                         double boundaries[6],double *timing);

typedef struct SV_AdvanceSpatial {
    double bounds[6]; /* Native order, increasing from VeryLate to VeryEarly. */
    double timing;
    int zone;         /* 1..5 for contact zones, 6 for a miss. */
} SV_AdvanceSpatial;

/* Timing decreases as the ball approaches the striker, at either end.
 * Timing beyond the early endpoint remains VeryEarly and pins to the HUD end. */
int SV_AdvanceSpatialCapture(double timing,double ideal_width,SV_AdvanceSpatial *out);
/* Uses end-normalized Z, selected speed in m/s and the adjusted window sizes. */
int SV_SpeedScaledCapture(double timing,double speed,double window,double ideal_width,
                          int is_advance,SV_AdvanceSpatial *out);
double SV_CpuTargetZ(const SV_AdvanceSpatial *window,int zone,double fraction);
int SV_AdvanceSpatialResolve(const SV_AdvanceSpatial *sample,int final_class,
                             double boundaries[6],double *timing);

#ifdef __cplusplus
}
#endif

#endif
