#include "feedback.h"

#include <math.h>
#include <stdint.h>

static int band_geometry(double low,double high,float *left,float *width)
{
    if(!isfinite(low) || !isfinite(high) || low<0.0 || high>1.0 || !(low<high))
        return 0;
    const float start=(float)(low*100.0),end=(float)(high*100.0);
    if(!(start<end)) return 0;
    *left=start+25.0f;
    *width=end-start;
    return 1;
}

static void set_band(uint8_t *band,float left,float width)
{
    *(float *)(band+0x08)=left;
    if(*(float *)(band+0x10)!=width) {
        *(float *)(band+0x10)=width;
        band[0x1c]=1;
    }
}

int SV_ApplyAdvanceFeedback(void *marker, void *idealBand, void *label)
{
    double p, low, high;
    float left,width;
    int finalClass;
    uint8_t *mark = (uint8_t *)marker;
    uint8_t *band = (uint8_t *)idealBand;

    if(!mark || !band || !label) return 0;
    if(!SV_GetAdvanceFeedback(&p,&low,&high,&finalClass)) {
        if(SV_GetTimingPreview(&low,&high) && band_geometry(low,high,&left,&width))
            set_band(band,left,width);
        return 0;
    }
    if(!isfinite(p) || p<0.0 || p>1.0 || finalClass<1 || finalClass>6 ||
       !band_geometry(low,high,&left,&width))
        return 0;

    /* Complete text assignment before geometry changes, so a failed bounded
     * copy retains the original native feedback path without partial edits. */
    int label_id=finalClass==6?0:0x4a1-finalClass;
    if (!SV_SetAdvanceFeedbackLabel(label,label_id))
        return 0;

    *(float *)(mark + 0x08) = (float)(p*100.0)+17.0f;
    set_band(band,left,width);
    /* Original stable.english IDs 49C..4A0 are Very Early, Early, Ideal,
     * Late, Very Late. Native classes run in the opposite direction. */
    return finalClass==6?0x4a0:label_id;
}
