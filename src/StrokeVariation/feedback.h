#ifndef CRICKET07_STROKE_FEEDBACK_H
#define CRICKET07_STROKE_FEEDBACK_H

#ifdef __cplusplus
extern "C" {
#endif

/* Return the saved shot's normalized HUD coordinates [0,1] and final class. */
int SV_GetAdvanceFeedback(double *position, double *idealLow,
                          double *idealHigh, int *finalClass);

/* Even before a shot supplies a snapshot, the native timing table determines
 * the Ideal band's fraction of the preview bar. */
int SV_GetTimingPreview(double *idealLow,double *idealHigh);

/* Assign a full localized label through the native copying text setter,
 * using bounded plugin storage rather than the native eight-byte buffer. */
int SV_SetAdvanceFeedbackLabel(void *label, int localizedId);

/* Called at 0x004B361A, after native UI lookup and before native localized
 * label selection. marker is child 2, idealBand child 1, label child 6.
 * With no valid shot snapshot, update only the preview band and return zero
 * so the bridge resumes native marker and label handling. Otherwise return the
 * localized string ID for the exact saved native class after assigning its
 * full text safely. The bridge discards native ST(0) and resumes the native
 * epilogue at 0x004B36A3, without entering the small sprintf destination. */
int SV_ApplyAdvanceFeedback(void *marker, void *idealBand, void *label);

#ifdef __cplusplus
}
#endif

#endif
