#ifndef CRICKET07_STROKE_NATIVE_WINDOWS_H
#define CRICKET07_STROKE_NATIVE_WINDOWS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SV_NativeZone {
    int32_t id;
    float low;
    float high;
} SV_NativeZone;

/* Read the game's final seven-record table without rebuilding its widths.
 * IDs 1..5 are native Start/Early/Ideal/Late/End. The plugin maps them to
 * VeryLate/Late/Ideal/Early/VeryEarly. Physical memory order and world
 * coordinate direction need not follow that order. IDs 0 and 6
 * are misses: their endpoints are ignored. All seven IDs must be unique.
 *
 * On success, boundaries and timing share an increasing native-zone
 * coordinate. Each hittable interval must have finite endpoints, positive
 * width and exactly touch its neighbour, as native construction does.
 * Returns 0 without touching either output on invalid input.
 * This module does not read process memory or depend on the Windows API. */
int SV_ReadWindows(const SV_NativeZone records[7], double coordinate,
                   double boundaries[6], double *timing);

#ifdef __cplusplus
}
#endif

#endif
