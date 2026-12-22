#ifndef CRICKET07_STROKE_VARIATION_H
#define CRICKET07_STROKE_VARIATION_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SV_Values {
    double power;
    double yaw;
    double pitch;
} SV_Values;

typedef struct SV_PowerInputs {
    double minimum,maximum,fraction;
} SV_PowerInputs;

/* Config indices: VeryEarly=0, Early=1, Ideal=2, Late=3, VeryLate=4.
 * minimum/maximum[2] are unused. Minimum is the random fraction 0 endpoint;
 * maximum is the random fraction 1 endpoint, not a numerical ordering.
 * ideal[0]=Early boundary, ideal[1]=centre, ideal[2]=Late boundary. */
typedef struct SV_Anchors {
    SV_Values minimum[5];
    SV_Values maximum[5];
    SV_Values ideal[3];
} SV_Anchors;

/* Validate the 33 used values. Unused minimum/maximum[2] are ignored.
 * All used numbers finite, power >=0, pitch within [-90,90]. */
int SV_ValidAnchors(const SV_Anchors *anchors);

/* Final native ascending boundaries stay in native ID1..5 order; config index
 * is 4-nativeZone. All parameters are independent within the selected zone.
 * Mistimed pitch/power share unit_random; yaw uses a separate yaw_random,
 * independent of timing position inside the zone. Ideal pitch/power linearly
 * join Late boundary -> centre -> Early; yaw randomly samples the selected half
 * boundary along the normalized native axis. Only yaw follows shortest arcs,
 * wrapped to [-180,180), with a +180 tie. No adjacent-zone blending occurs.
 * Automatic selection uses ascending half-open intervals. Failure leaves
 * out untouched. Both mistimed random inputs must be finite and in [0,1]. */
int SV_Interpolate(double timing, const double boundaries[6],
                   const SV_Anchors *anchors, double unit_random,
                   double yaw_random, SV_Values *out);

/* Native getter zone 0..4 resolves exact shared-boundary ownership. Either
 * adjacent zone may own the common endpoint. Timing must be in the selected
 * CLOSED interval, except outer zones may accept beyond their outer edge.
 * With timing enabled, mistimed pitch and the power input share progress
 * from the far edge toward Ideal. Otherwise they share unit_random. */
int SV_InterpolateZone(double timing, const double boundaries[6],
                       const SV_Anchors *anchors, int native_zone_index,
                       double unit_random, double yaw_random, int time_mistimed_power,
                       SV_Values *out, SV_PowerInputs *power);

/* Returns NAN if the bat contact parameter is unavailable. */
double SV_ContactScore(double contact_parameter);
/* Missing contact score uses the full power input. Missing release speed adds zero. */
double SV_InputPower(const SV_PowerInputs *power,double contact_score,
                     double contact_weight,double release_speed,double release_speed_factor);

#ifdef __cplusplus
}
#endif

#endif
