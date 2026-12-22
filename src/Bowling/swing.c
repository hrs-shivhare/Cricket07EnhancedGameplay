#include "swing.h"
#include "bugs.h"
#include "movement_reference.h"
#include "../enhanced.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include <wctype.h>
typedef struct SW_Reference { uint32_t rva;const BYTE *bytes;size_t size; } SW_Reference;
#include "swing_reference.h"

typedef BYTE *(*SW_Callback)(BYTE *,void *);
typedef BYTE *(*SW_Forecast)(BYTE *,const BYTE *,SW_Callback,void *);
typedef void (BM_THISCALL *SW_Destroy)(BYTE *);
typedef void (*SW_Step)(BYTE *,float);
typedef long double (*SW_Time)(BYTE *,float);
typedef int (*SW_Solve)(const float *,const float *,float,float *);
typedef void (BM_THISCALL *SW_SetVelocity)(BYTE *,const float *);
typedef unsigned char (*SW_Setup)(BYTE *,short,float,const float *,float);
typedef uint32_t (BM_THISCALL *SW_NativeRelease)(BYTE *,const float *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
typedef BYTE *(__cdecl *SW_Getter)(void);
static BYTE *active_image;
static BOOL shift_enabled;
static SW_Observation observation;
static volatile LONG observation_lock,serial;
static SRWLOCK release_speed_lock=SRWLOCK_INIT;
static const BYTE *release_bowler;
static const BYTE *release_ball;
static double selected_release_speed,actual_release_speed;
static void say(BM_Log log,const char *line) { if(log)log(line); }
static uint32_t u32(const BYTE *p) { uint32_t v;memcpy(&v,p,4);return v; }
static float f32(const BYTE *p) { float v;memcpy(&v,p,4);return v; }
static BYTE *pointer(const BYTE *p) { return(BYTE *)(uintptr_t)u32(p); }

BOOL SW_Eligible(unsigned id) { return id==10||id==13||id==14||id==21||id==22||id==29||id==30; }
BOOL SW_ReadSetting(const WCHAR *path,BM_Log log) {
    WCHAR text[128],*first,*last;BOOL enabled=TRUE;DWORD n;
    if(!path||!*path)goto done;
    n=BM_ReadToggle(path,L"Gameplay",L"EnableSwingLandingShift",text,128);
    first=text;while(iswspace(*first))++first;last=first+wcslen(first);while(last>first&&iswspace(last[-1]))--last;
    if(n>=127||last-first!=1||(*first!=L'0'&&*first!=L'1')) {
        say(log,"WARNING: invalid EnableSwingLandingShift; using1. Accepted values:0 or1; restart after editing.");goto done;
    }
    enabled=*first==L'1';
done:
    say(log,enabled?"Config: EnableSwingLandingShift=1 (native20ms peak separation; shift follows late swing; marker retained).":
                    "Config: EnableSwingLandingShift=0 (native release retained).");return enabled;
}
BOOL SW_Validate(BYTE *image,BM_Log log) {
    size_t size;
    if(!BM_Validate(image,&size,log))goto failed;
    if(!BM_ImageRange(image,0xbad0u,sizeof(wm_backend),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       memcmp(image+0xbad0u,wm_backend,sizeof(wm_backend))||
       !BM_ImageRange(image,0x3f0ab8u,36*sizeof(uint32_t),IMAGE_SCN_MEM_READ))goto failed;
    for(unsigned i=0;i<sizeof(sw_references)/sizeof(sw_references[0]);++i) {
        const SW_Reference *r=&sw_references[i];
        if(!BM_ImageRange(image,r->rva,r->size,IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||memcmp(image+r->rva,r->bytes,r->size))goto failed;
    }
    (void)size;return TRUE;
failed:
    say(log,"SWING LANDING NOT APPLIED: incompatible native release/prediction/flight code or overlapping modification.");return FALSE;
}

typedef struct SW_Pair {
    BYTE *image,*on;
    float peak;
    unsigned samples;
    BOOL ok;
} SW_Pair;
static BOOL finite_position(const BYTE *ball) {
    for(unsigned j=0;j<3;++j)if(!isfinite(f32(ball+0x2c0+j*4))||!isfinite(f32(ball+0x2d8+j*4)))return FALSE;
    return TRUE;
}
static BYTE *pair_inner(BYTE *off,void *opaque) {
    SW_Pair *p=opaque;
    SW_Time time_to_floor=(SW_Time)(p->image+0x1435f0u);
    SW_Step step=(SW_Step)(p->image+0x147970u);
    float elapsed=0,duration=f32(p->on+0xe8);
    off[0xe0]=0;
    for(unsigned i=0;i<1024;++i) {
        if(!finite_position(p->on)||!finite_position(off)||u32(p->on+0xd4)!=1||u32(off+0xd4)!=1)return off;
        long double a=time_to_floor(p->on,.02f),b=time_to_floor(off,.02f);
        if(!isfinite(a)||!isfinite(b)||a<0||b<0)return off;
        if(a<=.00001L||b<=.00001L) { p->ok=p->samples>0;return off; }
        float dt=.02f;
        if(a<=(long double)dt)dt=nextafterf((float)a,0.0f);
        if(b<=(long double)dt)dt=nextafterf((float)b,0.0f);
        if(!(dt>0)||!isfinite(dt))return off;
        /* Round down the final float, so native remaining<dt never enters
         * pitch response. Both objects use precisely the same step. */
        step(p->on,dt);step(off,dt);elapsed+=dt;++p->samples;
        float difference=f32(p->on+0x2c0)-f32(off+0x2c0);
        if(!isfinite(difference))return off;
        if(fabsf(difference)>fabsf(p->peak))p->peak=difference;
        if(elapsed>duration+.5f)return off;
    }
    return off;
}
static BYTE *pair_outer(BYTE *on,void *opaque) {
    SW_Pair *p=opaque;
    BYTE output[SW_BALL_SIZE] __attribute__((aligned(16)));
    p->on=on;memset(output,0,sizeof(output));
    ((SW_Forecast)(p->image+0x148a60u))(output,on,pair_inner,p);
    ((SW_Destroy)(p->image+0x142470u))(output);
    return on;
}
BOOL SW_MeasurePeak(BYTE *image,const BYTE *ball,float *peak,unsigned *samples) {
    BYTE output[SW_BALL_SIZE] __attribute__((aligned(16)));
    SW_Pair pair={image,NULL,0,0,FALSE};
    if(!image||!peak||!samples||!BM_Readable(ball,SW_BALL_SIZE)||!ball[0xe0]||u32(ball+0xd4)!=1||
       !isfinite(f32(ball+0xe8))||f32(ball+0xe8)<=0||f32(ball+0xe8)>10||!finite_position(ball))return FALSE;
    memset(output,0,sizeof(output));
    ((SW_Forecast)(image+0x148a60u))(output,ball,pair_outer,&pair);
    ((SW_Destroy)(image+0x142470u))(output);
    if(!pair.ok)return FALSE;
    *peak=pair.peak;*samples=pair.samples;return TRUE;
}

static BYTE *real_ball(BYTE *image) {
    BYTE *world=pointer(image+BM_WORLD_RVA),*wrapper,*ball;
    if(!BM_Readable(world,0x28f8))return NULL;
    wrapper=pointer(world+0x28f4);if(!BM_Readable(wrapper,0xe0))return NULL;
    ball=pointer(wrapper+0xdc);return BM_Readable(ball,SW_BALL_SIZE)?ball:NULL;
}
static void publish(const SW_Observation *value) {
    if(InterlockedCompareExchange(&observation_lock,1,0))return;
    observation=*value;observation.serial=(uint32_t)InterlockedIncrement(&serial);
    InterlockedExchange(&observation_lock,0);
}
BOOL SW_LastObservation(SW_Observation *out,size_t size) {
    if(!out||size<sizeof(*out)||InterlockedCompareExchange(&observation_lock,1,0))return FALSE;
    *out=observation;InterlockedExchange(&observation_lock,0);return out->serial!=0;
}

BOOL SW_SelectedReleaseSpeed(const BYTE *bowler,double *speed) {
    if(!bowler || !speed) return FALSE;
    AcquireSRWLockShared(&release_speed_lock);
    BOOL found=release_bowler==bowler && selected_release_speed>0.0;
    if(found) *speed=selected_release_speed;
    ReleaseSRWLockShared(&release_speed_lock);
    return found;
}

static const BYTE *live_delivery_ball(void) {
    BYTE *image=active_image;
    if(!image) return NULL;
    BYTE *delivery=((SW_Getter)(image+0x195360u))();
    if(!BM_Readable(delivery,0x10)) return NULL;
    /* Native batting sets phase 4 before entering the outgoing velocity hook. */
    unsigned phase=u32(delivery+0xc);
    if(phase!=2 && phase!=4) return NULL;
    return real_ball(image);
}

BOOL SW_LiveDeliveryBounces(unsigned *bounces) {
    const BYTE *ball=live_delivery_ball();
    if(!ball || !bounces) return FALSE;
    *bounces=u32(ball+0x2f0);
    return TRUE;
}

BOOL SW_ActualReleaseSpeed(double *speed) {
    const BYTE *ball=live_delivery_ball();
    if(!ball || !speed) return FALSE;
    BYTE *image=active_image;
    BYTE *actors=((SW_Getter)(image+0x1a4ac0u))();
    if(!BM_Readable(actors,0x7c)) return FALSE;
    const BYTE *bowler=pointer(actors+0x78);
    AcquireSRWLockShared(&release_speed_lock);
    BOOL found=bowler && ball && release_bowler==bowler &&
               release_ball==ball && actual_release_speed>0.0;
    if(found) *speed=actual_release_speed;
    ReleaseSRWLockShared(&release_speed_lock);
    return found;
}

/* Runs once, after the original release setup. The measurement is defined on
 * that original unshifted native flight. No aiming/marker coordinates change. */
static void adjust(BYTE *image,BYTE *bowler,float target[3]) {
    BYTE *ball;
    SW_Observation note={0};
    float peak,old_velocity[3],new_velocity[3],goal[3],old_swing[11];unsigned samples;
    if(!BM_Readable(bowler,0x2ec)||!BM_Readable(target,12))return;
    note.delivery=u32(bowler+0x2e8);if(!SW_Eligible(note.delivery))return;
    memcpy(note.original_target,target,12);memcpy(note.shifted_target,target,12);
    ball=real_ball(image);if(!ball||!ball[0xe0]||u32(ball+0xd4)!=1||f32(ball+0xec)!=0)return;
    float strength=f32(ball+0xe4),direction_x=f32(ball+0xf0),direction_z=f32(ball+0xf8);
    if(!isfinite(strength)||!isfinite(direction_x)||!isfinite(direction_z)||strength*direction_x==0)return;
    if(!SW_MeasurePeak(image,ball,&peak,&samples)) { publish(&note);return; }
    note.signed_peak=peak;note.samples=samples;note.duration=f32(ball+0xe8);
    note.shift_x=copysignf(fabsf(peak),-strength*direction_x);
    if(!isfinite(note.shift_x)||note.shift_x==0) { publish(&note);return; }
    memcpy(old_velocity,ball+0x2d8,12);memcpy(goal,target,12);
    for(unsigned i=0;i<3;++i)if(!isfinite(goal[i])||!isfinite(old_velocity[i])) { publish(&note);return; }
    float speed=sqrtf(old_velocity[0]*old_velocity[0]+old_velocity[1]*old_velocity[1]+old_velocity[2]*old_velocity[2]);
    note.speed=speed;goal[0]+=note.shift_x;
    if(!isfinite(goal[0])||!isfinite(speed)||speed<=.0001f||speed>=100) { publish(&note);return; }
    if(((SW_Solve)(image+0x142060u))(goal,(const float *)(ball+0x2c0),speed,new_velocity)) { publish(&note);return; }
    for(unsigned i=0;i<3;++i)if(!isfinite(new_velocity[i])) { publish(&note);return; }
    float orientation=direction_x*(-old_velocity[2])+direction_z*old_velocity[0];
    if(!isfinite(orientation)||orientation==0) { publish(&note);return; }
    memcpy(old_swing,ball+0xe0,sizeof(old_swing));
    float correction=f32(ball+0x108);
    ((SW_SetVelocity)(image+0x141f90u))(ball,new_velocity);
    /* The common setup accepts the saved orientation through mode1/2. It
     * recomputes direction and flight duration using the new launch vector;
     * strength and whether native late correction is enabled are retained. */
    unsigned char ok=((SW_Setup)(image+0x1467f0u))(ball,orientation<0?1:2,strength,correction>0?goal:NULL,correction);
    if(!ok) {
        memcpy(ball+0x2d8,old_velocity,12);memcpy(ball+0xe0,old_swing,sizeof(old_swing));publish(&note);return;
    }
    memcpy(target,goal,12);
    memcpy(note.shifted_target,goal,12);note.applied=1;publish(&note);
}

static void log_delivery(BYTE *image,BYTE *bowler,const float target[3],
                         const BYTE *ball,double speed,const BF_ScatterSample *scatter) {
    if(!BM_Readable(bowler,0x2ec)) return;
    BYTE *backend=((SW_Getter)(image+0xbad0u))();
    if(!ball || !BM_Readable(backend,0x1c3)) return;
    int end=(int8_t)backend[0x1c2];
    if(end!=1 && end!=-1) return;

    unsigned id=u32(bowler+0x2e8);
    const char *name="UNKNOWN";
    if(id<36) {
        const char *candidate=(const char *)pointer(image+0x3f0ab8u+4*id);
        if(BM_Readable(candidate,40) && memchr(candidate,0,40)) name=candidate;
    }
    double angular_speed=f32(ball+0x10);
    /* Native 0x56CB90 maps top to the angular X axis and side to Z.
       Undo the bowling-end sign so the same delivery reads consistently. */
    double sidespin=f32(ball+0xc)*angular_speed*end;
    double topspin=f32(ball+0x4)*angular_speed*end;
    char details[88],line[384];
    if(scatter)
        snprintf(details,sizeof(details),"marker_size=%.9g scatter_distance=%.9g",
                 scatter->marker_size,scatter->distance);
    else
        snprintf(details,sizeof(details),"marker_size=unavailable scatter_distance=unavailable");
    snprintf(line,sizeof(line),
             "DELIVERY name=%s id=%u target_line=%.6f target_length_from_stumps=%.6f "
             "sidespin=%.7g topspin=%.7g speed=%.7g %s",
             name,id,target[0]*end,10.06-target[2]*end,sidespin,topspin,speed,details);
    EG_Log(EG_DELIVERIES,"Bowling",line);
}

uint32_t BM_THISCALL SW_Release(BYTE *bowler,const float *target,uint32_t speed,uint32_t top,uint32_t side,uint32_t swing,uint32_t hardness,uint32_t friction,uint32_t flags) {
    BYTE *image=active_image;
    uint32_t result=((SW_NativeRelease)(image+0x16cb90u))(bowler,target,speed,top,side,swing,hardness,friction,flags);
    BYTE fx[512] __attribute__((aligned(16)));
    uint16_t control;
    __asm__ volatile("fxsave %0":"=m"(fx));memcpy(&control,fx,2);
    __asm__ volatile("fninit\n\tfldcw %0"::"m"(control));
    float final_target[3];
    BOOL have_target=result && BM_Readable(target,sizeof(final_target));
    if(have_target) {
        memcpy(final_target,target,sizeof(final_target));
        if(shift_enabled) adjust(image,bowler,final_target);
    }
    const BOOL power_uses_release_speed=EG_InputPowerBallSpeedFactor()>0.0;
    const BYTE *ball=have_target || (result && power_uses_release_speed)?real_ball(image):NULL;
    double actual_speed=0.0;
    if(ball) {
        double vx=f32(ball+0x2d8),vy=f32(ball+0x2dc),vz=f32(ball+0x2e0);
        actual_speed=sqrt(vx*vx+vy*vy+vz*vz);
    }
    if(EG_SpeedScaledTiming || power_uses_release_speed) {
        double selected_speed=fabs((double)f32((const BYTE *)&speed));
        AcquireSRWLockExclusive(&release_speed_lock);
        release_bowler=bowler;
        release_ball=ball;
        selected_release_speed=result && isfinite(selected_speed)?selected_speed:0.0;
        actual_release_speed=isfinite(actual_speed)?actual_speed:0.0;
        ReleaseSRWLockExclusive(&release_speed_lock);
    }
    BF_ScatterSample scatter;
    BOOL have_scatter=BF_TakeScatter(bowler,&scatter);
    if(have_target) log_delivery(image,bowler,final_target,ball,actual_speed,have_scatter?&scatter:NULL);
    __asm__ volatile("fxrstor %0"::"m"(fx));
    return result;
}

BOOL SW_Install(BYTE *image,BOOL enabled,BM_Log log) {
    BYTE patch[5];DWORD old,ignored;uint32_t delta;
    if(active_image||!SW_Validate(image,log))return FALSE;
    if(!VirtualProtect(image+SW_RELEASE_RVA,5,PAGE_EXECUTE_READWRITE,&old))goto failed;
    if(memcmp(image+SW_RELEASE_RVA,sw_release_call,5)) { VirtualProtect(image+SW_RELEASE_RVA,5,old,&ignored);goto failed; }
    patch[0]=0xe8;delta=(uint32_t)((uintptr_t)&SW_Release-(uintptr_t)(image+SW_RELEASE_RVA+5));memcpy(patch+1,&delta,4);
    shift_enabled=enabled;
    active_image=image;memcpy(image+SW_RELEASE_RVA,patch,5);
    if(!FlushInstructionCache(GetCurrentProcess(),image+SW_RELEASE_RVA,5)||!VirtualProtect(image+SW_RELEASE_RVA,5,old,&ignored)) {
        if(VirtualProtect(image+SW_RELEASE_RVA,5,PAGE_EXECUTE_READWRITE,&ignored)) {
            memcpy(image+SW_RELEASE_RVA,sw_release_call,5);FlushInstructionCache(GetCurrentProcess(),image+SW_RELEASE_RVA,5);
            VirtualProtect(image+SW_RELEASE_RVA,5,old,&ignored);active_image=NULL;
        }
        goto failed;
    }
    say(log,"DELIVERY LOG APPLIED: release target, spin and speed.");
    say(log,enabled?
        "SWING LANDING APPLIED: inswing/outswing/Zooter; lateral target shifts with late swing.":
        "SWING LANDING NOT APPLIED: disabled in GameplaySettings.ini.");
    return TRUE;
failed:
    say(log,"SWING LANDING NOT APPLIED: release CALL changed or memory-protection/cache finalization failed.");return FALSE;
}
