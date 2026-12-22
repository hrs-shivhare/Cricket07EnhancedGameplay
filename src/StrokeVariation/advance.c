#include "advance.h"

#include <math.h>
#include <string.h>

static const double cpu_ideal_seconds=(double)0.1f;

static int sv_advance_countdown_class(double countdown, double ideal)
{
    if (countdown > (double)0.5f) return 0;
    if (countdown > (double)0.2f) return 5;
    if (countdown > ideal) return 4;
    return 3;
}

static int sv_advance_downgrade(int source)
{
    return source == 3 ? 2 : source == 2 ? 1 : source;
}

static int sv_advance_clamp_class(int value)
{
    return value == 0 ? 5 : value == 6 ? 1 : value;
}

static int sv_advance_table(const SV_NativeZone records[7], double coordinate,
                            double edges[6], double *normalized)
{
    const SV_NativeZone *by_id[7] = {0};
    int i, direction;
    if (!SV_ReadWindows(records, coordinate, edges, normalized)) return 0;
    for (i = 0; i < 7; ++i) {
        const SV_NativeZone *zone = &records[i];
        if (!isfinite(zone->low) || !isfinite(zone->high) ||
            !(zone->high > zone->low)) return 0;
        by_id[zone->id] = zone;
    }
    direction = by_id[1]->low < by_id[5]->low ? 1 : -1;
    if (direction > 0)
        return by_id[6]->high == by_id[1]->low &&
               by_id[0]->low == by_id[5]->high;
    return by_id[0]->high == by_id[5]->low &&
           by_id[6]->low == by_id[1]->high;
}

int SV_AdvanceCpuCapture(double countdown,const SV_NativeZone records[7],
                         double coordinate,SV_AdvanceCpuTiming *out)
{
    SV_AdvanceCpuTiming result;
    double edges[6], normalized;
    int i;
    if (!out || !isfinite(countdown) ||
        !sv_advance_table(records, coordinate, edges, &normalized)) return 0;
    result.countdown = countdown;
    if (countdown > 0.0) {
        result.source_class = sv_advance_countdown_class(countdown,cpu_ideal_seconds);
        result.base_class = result.source_class;
        if (result.source_class == 0) result.fraction = 1.0;
        else if (result.source_class == 3)
            result.fraction = countdown / cpu_ideal_seconds;
        else if (result.source_class == 4)
            result.fraction = (countdown - cpu_ideal_seconds) /
                              ((double)0.2f - cpu_ideal_seconds);
        else
            result.fraction = (countdown - (double)0.2f) /
                              ((double)0.5f - (double)0.2f);
    } else {
        result.source_class = -1;
        for (i = 0; i < 7; ++i) {
            if (coordinate >= records[i].low && coordinate < records[i].high) {
                result.source_class = records[i].id;
                break;
            }
        }
        if (result.source_class < 0) return 0;
        result.base_class = sv_advance_downgrade(result.source_class);
        if (result.source_class == 0) result.fraction = 1.0;
        else if (result.source_class == 6) result.fraction = 0.0;
        else {
            int zone = result.source_class - 1;
            result.fraction = (normalized - edges[zone]) /
                              (edges[zone + 1] - edges[zone]);
        }
    }
    if (!isfinite(result.fraction) || result.fraction < 0.0 ||
        result.fraction > 1.0) return 0;
    *out = result;
    return 1;
}

int SV_AdvanceCpuResolve(const SV_AdvanceCpuTiming *sample,int final_class,
                         double boundaries[6],double *timing)
{
    double fraction;
    int i, base;
    if (!sample || !boundaries || !timing || final_class < 1 ||
        final_class > 5 || !isfinite(sample->countdown) ||
        !isfinite(sample->fraction) || sample->fraction < 0.0 ||
        sample->fraction > 1.0 || sample->source_class < 0 ||
        sample->source_class > 6) return 0;
    if (sample->countdown > 0.0) {
        if (sample->source_class != sv_advance_countdown_class(
                sample->countdown,cpu_ideal_seconds) ||
            sample->base_class != sample->source_class) return 0;
    } else if (sample->base_class != sv_advance_downgrade(
                   sample->source_class)) return 0;

    base = sv_advance_clamp_class(sample->base_class);
    fraction = sample->fraction;
    if (final_class == 3 && sample->source_class == 3) {
        /* In particular, spatial Ideal -> fallback Late -> promoted Ideal. */
    } else if (final_class == 3 && sample->source_class == 4) fraction = 1.0;
    else if (final_class == 3 && sample->source_class == 2) fraction = 0.0;
    else if (final_class != base) fraction = final_class > base ? 0.0 : 1.0;
    for (i = 0; i < 6; ++i) boundaries[i] = (double)i;
    *timing = (double)(final_class - 1) + fraction;
    return 1;
}

static int capture_spatial(SV_AdvanceSpatial *result,double timing,SV_AdvanceSpatial *out)
{
    for(unsigned i=1;i<6;++i)
        if(!isfinite(result->bounds[i]) || !(result->bounds[i]>result->bounds[i-1])) return 0;
    result->timing=timing;
    if(timing<result->bounds[0]) {
        result->zone=6;
    } else {
        result->zone=1;
        while(result->zone<5 && timing>result->bounds[result->zone]) ++result->zone;
    }
    *out=*result;
    return 1;
}

int SV_AdvanceSpatialCapture(double timing,double ideal_width,SV_AdvanceSpatial *out)
{
    if(!out || !isfinite(timing) ||
       !isfinite(ideal_width) || ideal_width<=0.0) return 0;

    double half=ideal_width*0.5;
    SV_AdvanceSpatial result={0};
    result.bounds[0]=SV_ADVANCE_LATE_LIMIT;
    result.bounds[2]=SV_ADVANCE_CENTRE-half;
    result.bounds[3]=SV_ADVANCE_CENTRE+half;
    result.bounds[5]=SV_ADVANCE_EARLY_LIMIT;
    result.bounds[1]=(result.bounds[0]+result.bounds[2])*0.5;
    result.bounds[4]=(result.bounds[3]+result.bounds[5])*0.5;
    return capture_spatial(&result,timing,out);
}

int SV_SpeedScaledCapture(double timing,double speed,double window,double ideal_width,
                          int is_advance,SV_AdvanceSpatial *out)
{
    if(!out || !isfinite(timing) || !isfinite(speed) || !isfinite(window) ||
       !isfinite(ideal_width) || speed==0.0 ||
       ideal_width<=0.0 || ideal_width>=window) return 0;

    speed=fabs(speed);
    const double scale=speed/32.0;
    window*=scale;
    ideal_width*=scale;
    const double offset=is_advance?0.15*speed:0.0;
    const double centre=offset+10.06*(scale-1.0);
    SV_AdvanceSpatial result={0};
    result.bounds[0]=centre-window*0.5;
    result.bounds[1]=centre-(window+ideal_width)*0.25;
    result.bounds[2]=centre-ideal_width*0.5;
    result.bounds[3]=centre+ideal_width*0.5;
    result.bounds[4]=centre+(window+ideal_width)*0.25;
    result.bounds[5]=centre+window*0.5;
    return capture_spatial(&result,timing,out);
}

double SV_CpuTargetZ(const SV_AdvanceSpatial *window,int zone,double fraction)
{
    double low=window->bounds[zone-1], high=window->bounds[zone];
    return low+(high-low)*fraction;
}

int SV_AdvanceSpatialResolve(const SV_AdvanceSpatial *sample,int final_class,
                             double boundaries[6],double *timing)
{
    if(!sample || !boundaries || !timing || sample->zone<1 || sample->zone>5 ||
       final_class<1 || final_class>5) return 0;
    memcpy(boundaries,sample->bounds,sizeof(sample->bounds));
    /* Native Spin Expert can promote Late and Early. Retain the nearest
     * Ideal endpoint when the selected position is outside the Ideal range. */
    *timing=fmax(boundaries[final_class-1],
                 fmin(sample->timing,boundaries[final_class]));
    return 1;
}
