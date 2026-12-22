#include "native_windows.h"

#include <math.h>

int SV_ReadWindows(const SV_NativeZone records[7], double coordinate,
                   double boundaries[6], double *timing)
{
    const SV_NativeZone *by_id[7] = {0};
    double edges[6];
    double centres[2];
    double direction;
    double transformed;
    int i;

    if (!records || !boundaries || !timing || !isfinite(coordinate))
        return 0;
    for (i = 0; i < 7; ++i) {
        int id = records[i].id;
        if (id < 0 || id > 6 || by_id[id]) return 0;
        by_id[id] = &records[i];
    }
    for (i = 1; i <= 5; ++i) {
        if (!by_id[i] || !isfinite(by_id[i]->low) ||
            !isfinite(by_id[i]->high) ||
            !(by_id[i]->high > by_id[i]->low))
            return 0;
    }

    centres[0] = (double)by_id[1]->low * 0.5
               + (double)by_id[1]->high * 0.5;
    centres[1] = (double)by_id[5]->low * 0.5
               + (double)by_id[5]->high * 0.5;
    if (centres[0] == centres[1]) return 0;
    direction = centres[1] > centres[0] ? 1.0 : -1.0;

    for (i = 1; i <= 5; ++i) {
        double low = direction > 0.0
                   ? (double)by_id[i]->low : -(double)by_id[i]->high;
        double high = direction > 0.0
                    ? (double)by_id[i]->high : -(double)by_id[i]->low;
        if (i == 1) edges[0] = low;
        else if (low != edges[i - 1]) return 0;
        if (!(high > low)) return 0;
        edges[i] = high;
    }
    transformed = coordinate * direction;
    if (!isfinite(transformed)) return 0;

    for (i = 0; i < 6; ++i) boundaries[i] = edges[i];
    *timing = transformed;
    return 1;
}
