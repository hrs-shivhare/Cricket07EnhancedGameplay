#include "variation.h"

#include <math.h>
#include <stddef.h>

static int sv_valid_values(const SV_Values *v)
{
    return isfinite(v->power) && v->power >= 0.0 &&
           isfinite(v->yaw) && isfinite(v->pitch) && fabs(v->pitch) <= 90.0;
}

int SV_ValidAnchors(const SV_Anchors *anchors)
{
    int i;
    if (!anchors) return 0;
    for (i = 0; i < 5; ++i)
        if (i != 2 && (!sv_valid_values(&anchors->minimum[i]) ||
                       !sv_valid_values(&anchors->maximum[i]))) return 0;
    for (i = 0; i < 3; ++i)
        if (!sv_valid_values(&anchors->ideal[i])) return 0;
    return 1;
}

static double sv_lerp(double a, double b, double u)
{
    if (u <= 0.0) return a;
    if (u >= 1.0) return b;
    return (1.0 - u) * a + u * b;
}

static double sv_wrap_degrees(double value)
{
    double wrapped = fmod(value, 360.0);
    if (wrapped < -180.0) wrapped += 360.0;
    if (wrapped >= 180.0) wrapped -= 360.0;
    return wrapped == 0.0 ? 0.0 : wrapped;
}

static double sv_unit(double u)
{
    return fmax(0.0,fmin(1.0,u));
}

double SV_ContactScore(double contact_parameter)
{
    return isfinite(contact_parameter)?fmax(0.0,1.0-3.0*fabs(contact_parameter-0.66)):NAN;
}

double SV_InputPower(const SV_PowerInputs *power,double contact_score,
                     double contact_weight,double release_speed,double release_speed_factor)
{
    double fraction=power->fraction;
    if (isfinite(contact_score) && contact_weight>0.0)
        fraction=(1.0-contact_weight)*fraction+contact_weight*contact_score;
    double result=power->minimum+(power->maximum-power->minimum)*fraction;
    if (isfinite(release_speed) && release_speed>0.0)
        result+=release_speed_factor*(release_speed-32.0);
    return result;
}

static SV_Values sv_linear(const SV_Values *a, const SV_Values *b,
                           double u, double yaw_u)
{
    SV_Values result;
    double start = sv_wrap_degrees(a->yaw);
    double delta = sv_wrap_degrees(sv_wrap_degrees(b->yaw) - start);
    if (delta == -180.0) delta = 180.0;
    result.power = sv_lerp(a->power, b->power, u);
    result.pitch = sv_lerp(a->pitch, b->pitch, u);
    if (yaw_u <= 0.0) result.yaw = start;
    else if (yaw_u >= 1.0) result.yaw = sv_wrap_degrees(b->yaw);
    else result.yaw = sv_wrap_degrees(start + yaw_u * delta);
    return result;
}

static int sv_interpolate(double timing, const double boundaries[6],
                          const SV_Anchors *anchors, int selected_zone,
                          double unit_random, double yaw_random, int time_mistimed_power,
                          SV_Values *out, SV_PowerInputs *power)
{
    double centres[5];
    double u;
    SV_Values result;
    SV_PowerInputs inputs;
    int i, zone = selected_zone;
    if (!boundaries || !out || !isfinite(timing) ||
        !SV_ValidAnchors(anchors)) return 0;
    for (i = 0; i < 6; ++i)
        if (!isfinite(boundaries[i]) ||
            (i && !(boundaries[i] > boundaries[i - 1]))) return 0;
    for (i = 0; i < 5; ++i) {
        double width = boundaries[i + 1] - boundaries[i];
        if (!isfinite(width) || !(width > 0.0)) return 0;
        centres[i] = boundaries[i] * 0.5 + boundaries[i + 1] * 0.5;
        if (!(centres[i] > boundaries[i] &&
              centres[i] < boundaries[i + 1])) return 0;
    }
    if (zone < 0) {
        for (zone = 0; zone < 4; ++zone)
            if (timing < boundaries[zone + 1]) break;
    } else if ((zone > 0 && timing < boundaries[zone]) ||
               (zone < 4 && timing > boundaries[zone + 1])) return 0;

    if (zone == 2) {
        if (!isfinite(yaw_random) || yaw_random < 0.0 || yaw_random > 1.0) return 0;
        if (timing <= centres[2]) {
            u = (timing - boundaries[2]) / (centres[2] - boundaries[2]);
            result = sv_linear(&anchors->ideal[2], &anchors->ideal[1], u, yaw_random);
            inputs=(SV_PowerInputs){anchors->ideal[2].power,anchors->ideal[1].power,u};
        } else {
            u = (timing - centres[2]) / (boundaries[3] - centres[2]);
            result = sv_linear(&anchors->ideal[1], &anchors->ideal[0], u, yaw_random);
            inputs=(SV_PowerInputs){anchors->ideal[0].power,anchors->ideal[1].power,1.0-u};
        }
    } else {
        int config_index = 4 - zone;
        if (!isfinite(unit_random) || unit_random < 0.0 ||
            unit_random > 1.0 || !isfinite(yaw_random) ||
            yaw_random < 0.0 || yaw_random > 1.0) return 0;
        u = unit_random;
        if (time_mistimed_power) {
            double fraction=(timing-boundaries[zone])/(boundaries[zone+1]-boundaries[zone]);
            u=sv_unit(zone<2?fraction:1.0-fraction);
        }
        result = sv_linear(&anchors->minimum[config_index],
                           &anchors->maximum[config_index], u, yaw_random);
        inputs=(SV_PowerInputs){anchors->minimum[config_index].power,
                                anchors->maximum[config_index].power,u};
    }
    if (!sv_valid_values(&result)) return 0;
    *out = result;
    if (power) *power=inputs;
    return 1;
}

int SV_Interpolate(double timing, const double boundaries[6],
                   const SV_Anchors *anchors, double unit_random,
                   double yaw_random, SV_Values *out)
{
    return sv_interpolate(timing,boundaries,anchors,-1,unit_random,yaw_random,0,out,NULL);
}

int SV_InterpolateZone(double timing, const double boundaries[6],
                       const SV_Anchors *anchors, int native_zone_index,
                       double unit_random, double yaw_random, int time_mistimed_power,
                       SV_Values *out, SV_PowerInputs *power)
{
    if (native_zone_index < 0 || native_zone_index > 4) return 0;
    return sv_interpolate(timing,boundaries,anchors,native_zone_index,unit_random,yaw_random,
                          time_mistimed_power,out,power);
}

