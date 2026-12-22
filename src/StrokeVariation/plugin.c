#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <wincrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "config.h"
#include "routes.h"
#include "native_windows.h"
#include "hook.h"
#include "advance.h"
#include "feedback.h"
#include "compatibility.h"
#include "../Bowling/swing.h"

#define THISCALL __attribute__((thiscall))
typedef BYTE *(__cdecl *GetStateFn)(void);
typedef float *(THISCALL *GetRowFn)(void *,int,int);
typedef int (__cdecl *ClassifyFn)(float,float,int);
typedef long double (THISCALL *SelectedSpeedFn)(void *,float);
typedef void (THISCALL *GenerateShotFn)(void *,float *,int);
typedef long double (THISCALL *ProjectContactFn)(void *,float *,const float *,const float *,const float *);

#define module_self EG_Module
static BYTE *image_base;
static SV_Config config;
static volatile LONG initialized,status,invalid_count;
static volatile LONG random_state,cpu_timing_random_state,contact_random_state;
static _Thread_local float private_row[6];
static _Thread_local struct {
    const BYTE *actor;
    const float *point;
} live_contact;
typedef struct AdvanceSaved {
    BYTE *actor,*descriptor,*player;
    uint32_t coordinate_bits;
    int valid,table,is_advance,speed_scaled,cpu_aim;
    LONG sequence;
    SV_AdvanceSpatial spatial;
    SV_AdvanceCpuTiming cpu;
} AdvanceSaved;
static SRWLOCK advance_lock=SRWLOCK_INIT;
static AdvanceSaved advance_saved;
static volatile LONG advance_count;
static _Thread_local struct {
    BYTE *actor,*descriptor;
    double fraction;
    int zone,selecting;
} cpu_swing;
static BYTE *address(uint32_t va) {return image_base+(va-0x400000u);}
static uint32_t read32(const void *p) {uint32_t v;memcpy(&v,p,4);return v;}
static float read_float(const void *p) {float v;memcpy(&v,p,4);return v;}
static int sibling(const WCHAR *name,WCHAR *path,size_t cap) {
    DWORD n=GetModuleFileNameW(module_self,path,(DWORD)cap);size_t k;
    if(!n || n>=cap) return 0;
    while(n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
    k=wcslen(name);if(n+k>=cap) return 0;
    memcpy(path+n,name,(k+1)*sizeof(WCHAR));return 1;
}
static void log_line(const char *line) { EG_Log(EG_STROKE, "StrokeVariation", line); }
static int readable(const void *p,size_t n) {
    uintptr_t pos=(uintptr_t)p,end=pos+n;MEMORY_BASIC_INFORMATION m;
    if(!pos || end<pos) return 0;
    while(pos<end) {
        uintptr_t next;
        if(!VirtualQuery((void *)pos,&m,sizeof(m)) || m.State!=MEM_COMMIT ||
           (m.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return 0;
        next=(uintptr_t)m.BaseAddress+m.RegionSize;
        if(next<=pos) return 0;
        pos=next;
    }
    return 1;
}

__attribute__((used,noinline)) void __cdecl SV_GenerateContact(const BYTE *actor,const float *point,
                                                             float *velocity,int preview) {
    const BYTE *previous_actor=live_contact.actor;
    const float *previous_point=live_contact.point;
    live_contact.actor=actor;
    live_contact.point=point;
    ((GenerateShotFn)address(0x5566f0))((void *)actor,velocity,preview);
    live_contact.actor=previous_actor;
    live_contact.point=previous_point;
}

/* Use the same pure closest-point routine and the same segment as the
   native contact handler, once the row generator has selected edge/bat-pad. */
static double projected_contact(BYTE *actor) {
    if (!readable(live_contact.point,3*sizeof(float))) return NAN;
    unsigned offset=actor[0xc8c]&8?0xbcc:(actor[0xc8c]&4?0xbe4:0xbb4);
    const float *start=(const float *)(actor+offset);
    float projected[3];
    return (float)((ProjectContactFn)address(0x554770))(actor,projected,live_contact.point,start,start+3);
}

/* Native text assignment interns/copies its input synchronously (70BB70 ->
   70B730). Never pass a long label to the HUD's eight-byte sprintf local,
   and never uppercase the shared localization-table string in place. */
int SV_SetAdvanceFeedbackLabel(void *label,int localized_id) {
    typedef void *(__cdecl *LocaleFn)(void);
    typedef const char *(THISCALL *TextFn)(void *,int);
    typedef char *(__cdecl *UpperFn)(char *);
    typedef void *(THISCALL *AssignFn)(void *,const char *);
    char copy[256];const char *text;void *locale;size_t length;
    if(!readable(label,0x80)) return 0;
    if(localized_id==0) {
        ((AssignFn)address(0x70bb70))((BYTE *)label+0x7c,"MISS");
        return 1;
    }
    if(localized_id<0x49c || localized_id>0x4a0) return 0;
    locale=((LocaleFn)address(0x6e3660))();
    if(!locale) return 0;
    text=((TextFn)address(0x6e3610))(locale,localized_id);
    for(length=0;length<sizeof(copy);++length) {
        if(!readable(text?text+length:NULL,1)) return 0;
        copy[length]=text[length];
        if(!copy[length]) break;
    }
    /* Reject an unterminated/oversized translation, never truncate it. */
    if(length==sizeof(copy)) return 0;
    ((UpperFn)address(0x76f74a))(copy);
    ((AssignFn)address(0x70bb70))((BYTE *)label+0x7c,copy);
    return 1;
}

/* Independent stream: never reseed per shot or consume the game's own RNG.
   Mapping uses 24 bits, so both endpoints of the configured interval exist. */
static double random_unit(volatile LONG *state) {
    LONG previous,next,observed;
    do {
        uint32_t x;
        previous=InterlockedCompareExchange(state,0,0);x=(uint32_t)previous;
        if(!x) x=0x6d2b79f5u;
        x^=x<<13;x^=x>>17;x^=x<<5;next=(LONG)x;
        observed=InterlockedCompareExchange(state,next,previous);
    } while(observed!=previous);
    return (double)((uint32_t)next>>8)/16777215.0;
}

static double power_contact_score(int zone,double contact,double *weight,const char **source) {
    if(*weight<=0.0) {
        *source="disabled";
        return 0.0;
    }
    if(zone!=2 && !EG_UseContactForMistimedPower) {
        *source="random";
        return random_unit(&contact_random_state);
    }
    if(isfinite(contact)) {
        *source="contact_parameter";
        return SV_ContactScore(contact);
    }
    *weight=0.0;
    *source="unavailable";
    return 0.0;
}

static void skipped(const char *why) {
    if(InterlockedIncrement(&invalid_count)<=8) {
        char line[200];snprintf(line,sizeof(line),"NATIVE FALLBACK: %s",why);log_line(line);
    }
}

static int load_timing(BYTE *actor,AdvanceSaved *out) {
    AdvanceSaved saved;
    if(!actor || !out || !readable(actor,0xcc0)) return 0;
    AcquireSRWLockShared(&advance_lock);saved=advance_saved;ReleaseSRWLockShared(&advance_lock);
    if(!saved.valid || saved.actor!=actor ||
       saved.descriptor!=(BYTE *)(uintptr_t)read32(actor+0xc70) ||
       saved.player!=(BYTE *)(uintptr_t)read32(actor+0x2b4) ||
       saved.coordinate_bits!=read32(actor+0x33c) ||
       !readable(saved.descriptor,36) ||
       saved.is_advance!=!!(read32(saved.descriptor+0x1c)&0x800)) return 0;
    *out=saved;return 1;
}

static BYTE *read_pointer(const BYTE *p) {return (BYTE *)(uintptr_t)read32(p);}

static int speed_for_delivery(double *speed,const char **source) {
    BYTE *delivery=((GetStateFn)address(0x595360))();
    BYTE *actors=((GetStateFn)address(0x5a4ac0))();
    if(!readable(delivery,0x10) || !readable(actors,0x7c)) return 0;
    BYTE *bowler=read_pointer(actors+0x78);
    uint32_t phase=read32(delivery+0xc);
    if(phase==2) {
        *source="release";
        return SW_SelectedReleaseSpeed(bowler,speed);
    }
    if(phase!=1 || !readable(bowler,0x2f0) ||
       !readable(read_pointer(bowler+0x2d4),0xd0) ||
       !readable(read_pointer(bowler+0x2ec),12)) return 0;
    float effort=read_float(bowler+0x2e4);
    if(!isfinite(effort)) return 0;
    /* This is the game speed selector used immediately before release.
       Use the live delivery and effort for a pre-release swing. */
    *speed=fabs((double)(float)((SelectedSpeedFn)address(0x56c1b0))(bowler,effort));
    *source="planned";
    return isfinite(*speed) && *speed>0.0;
}

typedef struct ScaledTiming {
    SV_AdvanceSpatial spatial;
    double speed,window,width;
    const char *source;
} ScaledTiming;

static int capture_scaled_timing(double coordinate,int is_advance,double shot_scale,ScaledTiming *sample) {
    const BYTE *state=((GetStateFn)address(0x40bad0))();
    if(!readable(state,0x1c3)) return 0;
    const int end=(int8_t)state[0x1c2];
    if(end!=1 && end!=-1) return 0;
    if(!speed_for_delivery(&sample->speed,&sample->source)) return 0;
    const int table=state[0x1b4]!=0;
    if(!EG_ReadBatTimingWidths(table,is_advance,shot_scale,&sample->window,&sample->width)) return 0;
    return SV_SpeedScaledCapture(-coordinate*end,sample->speed,sample->window,sample->width,
                                 is_advance,&sample->spatial);
}

static void format_scaled_timing(char *log,size_t capacity,const ScaledTiming *sample) {
    const double *b=sample->spatial.bounds;
    snprintf(log,capacity,
        "mode=speed_scaled timing=%.9g speed_mps=%.9g source=%s input_window=%.9g input_ideal_size=%.9g window=%.9g ideal_size=%.9g centre=%.9g bounds=[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g] class=%d",
        sample->spatial.timing,sample->speed,sample->source,sample->window,sample->width,b[5]-b[0],b[3]-b[2],(b[2]+b[3])*0.5,
        b[0],b[1],b[2],b[3],b[4],b[5],sample->spatial.zone);
}

static int speed_scaled_sample(double coordinate,int is_advance,double shot_scale,
                               AdvanceSaved *saved,char *log,size_t capacity) {
    ScaledTiming sample;
    if(!capture_scaled_timing(coordinate,is_advance,shot_scale,&sample)) {
        skipped("speed-scaled timing unavailable for this delivery");
        return 0;
    }
    saved->speed_scaled=1;
    saved->spatial=sample.spatial;
    format_scaled_timing(log,capacity,&sample);
    return 1;
}

static void clear_timing(void) {
    AcquireSRWLockExclusive(&advance_lock);advance_saved.valid=0;ReleaseSRWLockExclusive(&advance_lock);
}

static void save_timing(BYTE *actor,BYTE *descriptor,int table,int is_advance,
                        AdvanceSaved *saved,const char *details) {
    saved->actor=actor;saved->descriptor=descriptor;saved->player=read_pointer(actor+0x2b4);
    saved->table=table;saved->is_advance=is_advance;
    saved->coordinate_bits=read32(actor+0x33c);saved->valid=1;
    saved->sequence=InterlockedIncrement(&advance_count);
    AcquireSRWLockExclusive(&advance_lock);advance_saved=*saved;ReleaseSRWLockExclusive(&advance_lock);
    char entry[640];snprintf(entry,sizeof(entry),"%s_SELECTION id=%ld table=%d %s",
                            is_advance?"ADVANCE":"TIMING",saved->sequence,table,details);
    log_line(entry);
}

__attribute__((used,noinline)) void __cdecl SV_ResetCpuSwing(void *actor) {
    if(cpu_swing.actor==actor) memset(&cpu_swing,0,sizeof(cpu_swing));
}

static int cpu_batting(void) {
    BYTE *state=((GetStateFn)address(0x40bad0))();
    return readable(state,0x1b5) && state[0x1b4]!=0;
}

/* Compare against the same normalized ball Z before and after release. */
static int cpu_swing_sample(BYTE *actor,int is_advance,ScaledTiming *sample,double *target) {
    if(!capture_scaled_timing(read_float(actor+0x33c),is_advance,1.0,sample)) return -1;
    *target=SV_CpuTargetZ(&sample->spatial,cpu_swing.zone,cpu_swing.fraction);
    return sample->spatial.timing<=*target;
}

/* Native state 4 selects a descriptor when its current and target classes
   match. Class 7 keeps the state waiting without invoking the leave fallback. */
__attribute__((used,noinline)) int __cdecl SV_CpuEntryTiming(BYTE *actor,int native_class) {
    BYTE *descriptor=read_pointer(actor+0xc70);
    if(!cpu_batting()) {
        /* Use the speed-scaled class for the native preselection gate too.
           Reclassify using the final descriptor before committing the shot. */
        ScaledTiming sample;
        if(descriptor || !capture_scaled_timing(read_float(actor+0x33c),!!(actor[0x2dc]&0x18),1.0,&sample))
            return native_class;
        return sample.spatial.zone==6?1:sample.spatial.zone;
    }
    if(descriptor) {
        return cpu_swing.actor==actor && cpu_swing.descriptor==descriptor?7:native_class;
    }
    const int zone=(int)read32(actor+0x2d4);
    if(zone<1 || zone>5) return native_class;
    if(cpu_swing.actor!=actor) {
        memset(&cpu_swing,0,sizeof(cpu_swing));
        cpu_swing.actor=actor;
        const double rng=random_unit(&cpu_timing_random_state);
        /* Targets use the interior of the interval, including both Ideal halves. */
        cpu_swing.fraction=(rng*16777215.0+0.5)/16777216.0;
    }
    cpu_swing.zone=zone;
    cpu_swing.descriptor=NULL;
    ScaledTiming sample;
    double target;
    const int ready=cpu_swing_sample(actor,!!(actor[0x2dc]&0x18),&sample,&target);
    cpu_swing.selecting=ready>0;
    return ready<0?native_class:ready?zone:7;
}

/* Check the chosen descriptor, since the selector can fall back to a shot
   with different footwork. Hold that descriptor while waiting for its Z. */
__attribute__((used,noinline)) int __cdecl SV_CpuHoldSwing(BYTE *actor) {
    if(cpu_swing.actor!=actor || (!cpu_swing.selecting && !cpu_swing.descriptor) || !cpu_batting()) return 0;
    cpu_swing.selecting=0;
    BYTE *descriptor=read_pointer(actor+0xc70);
    if(!readable(descriptor,36)) {cpu_swing.descriptor=NULL;return 0;}
    int is_advance=!!(read32(descriptor+0x1c)&0x800);
    ScaledTiming sample;
    double target;
    int ready=cpu_swing_sample(actor,is_advance,&sample,&target);
    cpu_swing.descriptor=ready==0?descriptor:NULL;
    if(ready<=0) return ready==0;

    AdvanceSaved saved={0};
    saved.spatial=sample.spatial;
    /* A frame can cross the lower edge. Keep the native target class and
       let the existing row resolver clip its interpolation to that zone. */
    saved.spatial.zone=cpu_swing.zone;
    saved.speed_scaled=saved.cpu_aim=1;
    const int sampled_class=sample.spatial.zone;
    sample.spatial.zone=cpu_swing.zone;
    char timing[448],line[560];
    format_scaled_timing(timing,sizeof(timing),&sample);
    snprintf(line,sizeof(line),"%s cpu_target_z=%.9g cpu_target_fraction=%.9g sampled_class=%d",
             timing,target,cpu_swing.fraction,sampled_class);
    save_timing(actor,descriptor,1,is_advance,&saved,line);
    return 0;
}

/* The ordinary selector computed its full width multiplier earlier in the
   same frame. Its advance rebuild used 1.0, so apply that multiplier here. */
__attribute__((used,noinline)) int __cdecl SV_SelectAdvance(float countdown,float coordinate,int table,void *object,float ordinary_scale) {
    BYTE *actor=object,*descriptor,*player;
    AdvanceSaved saved={0};SV_NativeZone records[7];
    ClassifyFn original=(ClassifyFn)address(0x54f1d0);
    if(table==1 && EG_SpeedScaledTiming && load_timing(actor,&saved) && saved.cpu_aim)
        return saved.spatial.zone;
    clear_timing();
    if(!actor || table<0 || table>1 || !readable(actor,0xcc0)) return original(countdown,coordinate,table);
    descriptor=(BYTE *)(uintptr_t)read32(actor+0xc70);
    player=(BYTE *)(uintptr_t)read32(actor+0x2b4);
    if(!readable(descriptor,36) || !(read32(descriptor+0x1c)&0x800) ||
       !player) return original(countdown,coordinate,table);
    int selected;
    char line[448];
    if(EG_SpeedScaledTiming && speed_scaled_sample(coordinate,1,table?1.0:ordinary_scale,&saved,line,sizeof(line))) {
        save_timing(actor,descriptor,table,1,&saved,line);
        return saved.spatial.zone==6?1:saved.spatial.zone;
    }
    memcpy(records,address(0x9c6d48+table*0x54),sizeof(records));
    if(table) {
        selected=original(countdown,coordinate,table);
        if(!SV_AdvanceCpuCapture(countdown,records,coordinate,&saved.cpu) ||
           saved.cpu.base_class!=selected) return selected;
        snprintf(line,sizeof(line),
            "cpu countdown_ms=%.9g source_class=%d base_class=%d fraction=%.9g",
            1000.0*saved.cpu.countdown,saved.cpu.source_class,saved.cpu.base_class,saved.cpu.fraction);
    } else {
        double bounds[6],ignored;
        BYTE *state=((GetStateFn)address(0x40bad0))();
        if(!readable(state,0x1c3) ||
           !SV_ReadWindows(records,coordinate,bounds,&ignored))
            goto fallback;
        int end=(int8_t)state[0x1c2];
        if(end!=1 && end!=-1) goto fallback;
        double timing=-(double)coordinate*end;
        double ideal_width=(bounds[3]-bounds[2])*ordinary_scale;
        if(!SV_AdvanceSpatialCapture(timing,ideal_width,&saved.spatial))
            goto fallback;
        /* Preserve the Very Late animation setup for a mistimed swing.
           The actual bat contact call is blocked separately for zone 6. */
        selected=saved.spatial.zone==6?1:saved.spatial.zone;
        snprintf(line,sizeof(line),
            "timing=%.9g ideal_width=%.9g bounds=[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g] class=%d",
            timing,ideal_width,
            saved.spatial.bounds[0],saved.spatial.bounds[1],saved.spatial.bounds[2],
            saved.spatial.bounds[3],saved.spatial.bounds[4],saved.spatial.bounds[5],
            saved.spatial.zone);
    }
    save_timing(actor,descriptor,table,1,&saved,line);
    return selected;
fallback:
    skipped("invalid advance spatial selection snapshot");
    return original(countdown,coordinate,table);
}

/* After descriptor resolution and before the native animation and hit logic.
   CPU's native class assignment happens between the two selection hooks. */
__attribute__((used,noinline)) void __cdecl SV_SelectFinalTiming(void *object) {
    BYTE *actor=object;
    if(!readable(actor,0xcc0)) return;
    BYTE *descriptor=read_pointer(actor+0xc70);
    if(!readable(descriptor,36) || !read_pointer(actor+0x2b4)) return;
    AdvanceSaved saved={0};
    /* A scheduled CPU swing has already saved its window and native class. */
    if(load_timing(actor,&saved) && saved.cpu_aim) return;
    if(read32(descriptor+0x1c)&0x800) {
        if(!load_timing(actor,&saved) || !saved.table || !saved.speed_scaled) return;
    } else {
        clear_timing();
        BYTE *state=((GetStateFn)address(0x40bad0))();
        if(!readable(state,0x1c3)) return;
        int table=state[0x1b4]!=0;
        char line[448];
        if(!speed_scaled_sample(read_float(actor+0x33c),0,1.0,&saved,line,sizeof(line))) return;
        save_timing(actor,descriptor,table,0,&saved,line);
    }
    /* Keep a swing animation for a miss. The collision bridge rejects contact. */
    uint32_t selected=saved.spatial.zone==6?1:saved.spatial.zone;
    memcpy(actor+0x2d8,&selected,sizeof(selected));
}

static int resolve_timing(const AdvanceSaved *saved,int selected,double bounds[6],double *timing) {
    if(saved->table && !saved->speed_scaled)
        return SV_AdvanceCpuResolve(&saved->cpu,selected,bounds,timing);
    return SV_AdvanceSpatialResolve(&saved->spatial,selected,bounds,timing);
}

/* The regular bat collision caller already has a no-contact branch. */
__attribute__((used,noinline)) int __cdecl SV_IsAdvanceMiss(void *actor) {
    AdvanceSaved saved;
    return load_timing(actor,&saved) && saved.spatial.zone==6;
}

static void ideal_band_limits(const double bounds[6],double *low,double *high) {
    const double width=bounds[5]-bounds[0];
    *low=(bounds[5]-bounds[3])/width;
    *high=(bounds[5]-bounds[2])/width;
}

int SV_GetTimingPreview(double *low,double *high) {
    const BYTE *state=((GetStateFn)address(0x40bad0))();
    if(!readable(state,0x1b5)) return 0;
    const int table=state[0x1b4]!=0;
    SV_NativeZone records[7];
    double bounds[6],ignored;
    memcpy(records,address(0x9c6d48+table*0x54),sizeof(records));
    if(!SV_ReadWindows(records,0.0,bounds,&ignored)) return 0;
    /* A uniform speed scale or centre shift cancels in the normalized band. */
    ideal_band_limits(bounds,low,high);
    return 1;
}

/* Subtract from the early endpoint so the marker moves left to right. */
int SV_GetAdvanceFeedback(double *position,double *ideal_low,double *ideal_high,int *final_class) {
    BYTE *manager,*actor;AdvanceSaved saved;double bounds[6],timing;int selected;
    if(!position || !ideal_low || !ideal_high || !final_class) return 0;
    manager=((GetStateFn)address(0x55e290))();
    if(!readable(manager,0xbc)) return 0;
    actor=(BYTE *)(uintptr_t)read32(manager+0xb8);
    if(!load_timing(actor,&saved)) return 0;
    selected=(int)read32(actor+0x2d8);
    if(saved.spatial.zone==6) {
        memcpy(bounds,saved.spatial.bounds,sizeof(bounds));
        timing=bounds[0];
        selected=6;
    } else if(!resolve_timing(&saved,selected,bounds,&timing)) return 0;
    double width=bounds[5]-bounds[0];
    *position=(bounds[5]-timing)/width;
    ideal_band_limits(bounds,ideal_low,ideal_high);
    *final_class=selected;
    return 1;
}

/* Called only from the native row-access CALL, after edge/bat-pad substitution.
   Original XML storage remains untouched. EAX receives this private row. */
__attribute__((used,noinline)) float *__cdecl SV_OverrideRow(void *xml,int index,int loft,void *object) {
    BYTE *actor=object,*descriptor,*state;const char *name;const SV_Shot *shot;
    SV_NativeZone records[7];double boundaries[6],timing,zone_random,yaw_random;SV_Values v;
    SV_PowerInputs power;
    /* Native caller writes only DL before pushing EDX; upper bits are not a bool. */
    float *original;
    uint32_t resource,native_resource,va,linked_saf,saf_start,saf_offset;
    const SV_Route *route;int table,is_advance;AdvanceSaved saved;
    int saved_timing=0;
    loft=(unsigned char)loft;
    original=((GetRowFn)address(0x565a90))(xml,index,loft);
    if(!actor || index<0 || index>4 || !readable(actor,0xcc0) ||
       !readable(xml,0x120)) return original;
    /* Resolve the resource actually selected after edge/bat-pad replacement,
       rather than assuming the animation descriptor changed with it. */
    linked_saf=read32((BYTE *)xml+0x11c);
    saf_start=(uint32_t)(uintptr_t)address(0x9c8db0);
    if(linked_saf<saf_start || read32(actor+0xc1c)!=linked_saf) return original;
    saf_offset=linked_saf-saf_start;
    if(saf_offset>=83u*0x138u || saf_offset%0x138u) return original;
    resource=saf_offset/0x138u;
    if(read32(address(0x9cf2d8+resource*4))!=(uint32_t)(uintptr_t)xml) return original;
    descriptor=(BYTE *)(uintptr_t)read32(actor+0xc70);
    va=(uint32_t)((uintptr_t)descriptor-(uintptr_t)image_base);
    if(va<0x3ef7e0 || va>=0x3ef7e0+74*36 || (va-0x3ef7e0)%36) return original;
    name=(const char *)(uintptr_t)read32(descriptor+4);
    if(!readable(name,96) || !memchr(name,0,96)) return original;
    native_resource=read32(descriptor+8);
    if(native_resource>=83) return original;
    const int is_replacement=resource<6;
    if(is_replacement) {
        unsigned required_flag=resource==0?4u:8u;
        if(!(actor[0xc8c]&required_flag)) return original;
    } else if((actor[0xc8c]&0x0c) || native_resource!=resource) return original;
    route=SV_RouteForResource(resource,loft);
    shot=route?SV_FindShot(&config,route->section):NULL;
    if(!shot && resource>=6) {
        const SV_Shot *legacy=SV_FindShot(&config,name);
        /* A registered section belongs to its explicit resource AND mode.
           Never reuse its native-name alias in a conflicting mode/resource. */
        if(legacy && !SV_IsRouteSection(legacy->name)) shot=legacy;
    }
    if(!shot) return original;
    state=((GetStateFn)address(0x40bad0))();
    if(!readable(state,0x1c3)) return original;
    table=state[0x1b4]!=0;
    is_advance=(read32(descriptor+0x1c)&0x800)!=0;
    if(is_advance || EG_SpeedScaledTiming) {
        saved_timing=load_timing(actor,&saved) && saved.table==table;
        if(is_advance && !saved_timing) {
            skipped("missing or invalid saved advance timing");return original;
        }
    }
    if(saved_timing) {
        if(!resolve_timing(&saved,index+1,boundaries,&timing)) return original;
    } else {
        memcpy(records,address(0x9c6d48+table*0x54),sizeof(records));
        if(!SV_ReadWindows(records,read_float(actor+0x33c),boundaries,&timing)) {
            skipped("non-finite or collapsed final timing windows");return original;
        }
    }
    /* Preserve the draw order so yaw keeps its own draw in both modes. */
    zone_random=index==2?0.0:random_unit(&random_state);
    yaw_random=random_unit(&random_state);
    if(!SV_InterpolateZone(timing,boundaries,&shot->anchors,index,zone_random,yaw_random,
                           EG_TimeMistimedPower,&v,&power)) {
        skipped("non-finite, collapsed or inconsistent final timing windows/anchors");return original;
    }
    char power_details[400]="";
    if(live_contact.actor==actor) {
        double contact=projected_contact(actor);
        double contact_weight=is_replacement?0.0:EG_InputPowerContactWeight();
        const char *contact_source;
        double contact_score=power_contact_score(index,contact,&contact_weight,&contact_source);
        double release_speed_factor=EG_InputPowerBallSpeedFactor();
        double release_speed=NAN, measured;
        if(release_speed_factor>0.0 && SW_ActualReleaseSpeed(&measured)) release_speed=measured;
        v.power=fmax(0.0,SV_InputPower(&power,contact_score,contact_weight,release_speed,release_speed_factor));
        snprintf(power_details,sizeof(power_details),
                 " power_min=%.9g power_max=%.9g power_x=%.9g power_x_source=%s contact_parameter=%.9g contact_weight=%.7g contact_score=%.9g contact_score_source=%s release_speed_mps=%.7g release_speed_factor=%.7g",
                 power.minimum,power.maximum,power.fraction,index==2 || EG_TimeMistimedPower?"timing":"random",
                 contact,contact_weight,contact_score,contact_source,release_speed,release_speed_factor);
    }
    if(fabs(v.power)>FLT_MAX || fabs(v.yaw)>FLT_MAX || fabs(v.pitch)>FLT_MAX) {
        skipped("shot row outside finite float range");return original;
    }
    /* Independent per-zone yaw follows the shortest angular arc. Native
       end rotation and handedness mirroring remain in the original generator. */
    private_row[0]=(float)remainder(v.yaw,360.0);private_row[1]=0;
    private_row[2]=(float)v.pitch;private_row[3]=0;
    private_row[4]=private_row[5]=(float)v.power;
    {
        static const char *labels[]={"VeryLate","Late","Ideal","Early","VeryEarly"};
        char line[1024];snprintf(line,sizeof(line),
            "ROW shot=%s native_zone=%d zone=%s loft=%d table=%d timing=%.9g bounds=[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g] power=%.9g yaw=%.9g pitch=%.9g section=%s resource=%u zone_random=%.9g yaw_random=%.9g randomized=%d%s%s",
            name,index+1,labels[index],!!loft,table,timing,boundaries[0],boundaries[1],boundaries[2],boundaries[3],boundaries[4],boundaries[5],v.power,v.yaw,v.pitch,shot->name,resource,zone_random,yaw_random,index!=2,saved_timing && saved.speed_scaled?" mode=speed_scaled":"",power_details);
        log_line(line);
    }
    if(saved_timing) {
        char line[384];snprintf(line,sizeof(line),
            "%s_ROW selection_id=%ld base_class=%d final_class=%d effective_fraction=%.9g replacement=%d",
            is_advance?"ADVANCE":"TIMING",saved.sequence,
            saved.table && !saved.speed_scaled?saved.cpu.base_class:saved.spatial.zone,index+1,
            (timing-boundaries[index])/(boundaries[index+1]-boundaries[index]),is_replacement);
        log_line(line);
    }
    return private_row;
}
__attribute__((used,noinline)) void __cdecl SV_ApplySlogger(float *power,void *actor) {
    double factor=EG_SloggerPowerFactor(),value=(double)*power*factor;
    (void)actor;
    if(isfinite(value) && fabs(value)<=FLT_MAX) *power=(float)value;
    else skipped("Slogger result outside finite float range");
    {
        char line[160];snprintf(line,sizeof(line),"SLOGGER factor=%.9g resulting_power=%.9g",factor,(double)*power);log_line(line);
    }
}
void EG_InitStroke(void) {
    WCHAR directory[MAX_PATH];char error[256]={0},line[256];
    LARGE_INTEGER counter={0};
    if(InterlockedCompareExchange(&initialized,1,0)) return;
    image_base=(BYTE *)GetModuleHandleW(NULL);
    if(!sibling(L"",directory,MAX_PATH) ||
       !SV_LoadConfig(directory,&config,error,sizeof(error))) {
        status=-2;log_line("NOT APPLIED: configuration error.");
        if(*error) log_line(error);
        return;
    }
    /* Unknown names are configuration mistakes, not silently inactive shots. */
    for(size_t i=0;i<config.count;++i) {
        int found=SV_IsRouteSection(config.shots[i].name);
        for(int j=0;!found && j<74;++j) {
            BYTE *d=address(0x7ef7e0+j*36);const char *name=(const char *)(uintptr_t)read32(d+4);
            if(SV_FindShot(&config,name)==&config.shots[i]) {found=1;break;}
        }
        if(!found) {status=-2;snprintf(line,sizeof(line),"NOT APPLIED: unknown shot section %.95s.",config.shots[i].name);log_line(line);return;}
    }
    QueryPerformanceCounter(&counter);
    const uint32_t seed=(uint32_t)counter.LowPart^(uint32_t)counter.HighPart^GetCurrentProcessId();
    random_state=(LONG)(seed^0x9e3779b9u);
    cpu_timing_random_state=(LONG)(seed^0x85ebca6bu);
    contact_random_state=(LONG)(seed^0xc2b2ae35u);
    if(!SV_InstallHooks(image_base,EG_SpeedScaledTiming)) {status=-3;log_line("NOT APPLIED: hook signature conflict or protection failure.");return;}
    status=1;
    snprintf(line,sizeof(line),"APPLIED: %u shot sections in five zone INIs. Mistimed pitch and the power input share %s. Ideal power uses timing. Edges and bat-pads use zero contact weight.",
             (unsigned)config.count,EG_TimeMistimedPower?"timing":"one random draw");
    log_line(line);
    log_line(EG_UseContactForMistimedPower?"Mistimed power uses the measured contact score.":
             "Mistimed power uses an independent random contact score.");
    log_line("The native hard-difficulty mistime penalty and flat human contact bonus are disabled.");
    log_line("Shot rows and applied multipliers are logged for each contact.");
    log_line("HUD timing preview normalizes the Ideal band by the active window width.");
    if(EG_SpeedScaledTiming) {
        log_line("Speed-scaled timing uses ball Z before and after release, delivery speed and adjusted native widths. The HUD follows the calculated bounds.");
        log_line("CPU swings aim at a random point within the native target class in the speed-scaled window.");
    } else
        log_line("Spatial timing active. Human advances use the fixed range -2.8 to 11.2 m and a centred Ideal band.");
}
LONG GetStrokeVariationStatus(void) {return InterlockedCompareExchange(&status,0,0);}

