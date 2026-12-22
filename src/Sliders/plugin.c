#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "settings.h"
#include "groups.h"
#include "routes.h"
#include "../Bowling/swing.h"
#include "../Bowling/sides.h"
static BYTE *base;
#define self EG_Module
static double sliders[SLIDER_COUNT];
static WCHAR config_path[MAX_PATH];
static BOOL config_loaded;
static volatile LONG initialized,status;
static void *native_state __attribute__((used));
static void *native_window_builder __attribute__((used));
typedef struct BatTimingWidths { float window, ideal; } BatTimingWidths;
static _Thread_local BatTimingWidths bat_timing_widths[2];
static BYTE *at(uint32_t va){return base+va-0x400000u;}
static uint32_t u32(const void *p){uint32_t v;memcpy(&v,p,4);return v;}
static void logline(const char *line) { EG_Log(EG_SLIDERS, "Sliders", line); }
static double factor(enum Slider s){return .5+.01*sliders[s];}
static double shot_factor(enum Slider s){return .75+.005*sliders[s];}
static double shot_force_offset(enum Slider s){return .25*sliders[s]-12.5;}
double EG_SloggerPowerFactor(void) {
    return config_loaded?shot_factor(SloggerPowerBoost):1.0;
}
double EG_InputPowerContactWeight(void) {
    return config_loaded?sliders[InputPowerContactInfluence]/100.0:0.45;
}
double EG_InputPowerBallSpeedFactor(void) {
    return config_loaded?sliders[InputPowerBallSpeedInfluence]/500.0:0.1;
}
static const double bowling_side_defaults[BS_CHANCE_COUNT]={50,50,100,100,0,0};
_Static_assert((int)SLIDER_COUNT-RightArmPaceRoundWicketChance==BS_CHANCE_COUNT,"bowling-side slider count");
BOOL EG_BowlingSideChance(BowlingSideChance group,double *chance) {
    if(!config_loaded || (unsigned)group>=BS_CHANCE_COUNT || !chance) return FALSE;
    *chance=sliders[RightArmPaceRoundWicketChance+group];
    return TRUE;
}

static int load_section(const WCHAR *section,enum Slider first,enum Slider last,BOOL required){
 /* Use an absolute path, independent of game working directory. */
 WCHAR wsection[8192];
 DWORD n=GetPrivateProfileSectionW(section,wsection,8192,config_path);
 if(!n && !required) return 1;
 if(!n||n>=8190){
    char message[128];snprintf(message,sizeof(message),"NOT APPLIED: missing, empty or oversized [%ls] section.",section);
    logline(message);return 0;
 }
 uint64_t seen=0;
 for(WCHAR *line=wsection;*line;line+=wcslen(line)+1){
  char text[512];if(!WideCharToMultiByte(CP_UTF8,0,line,-1,text,sizeof(text),NULL,NULL))return 0;
  char *equal=strchr(text,'=');if(!equal)return 0;*equal++=0;
  size_t len=strlen(text);while(len&&(text[len-1]==' '||text[len-1]=='\t'))text[--len]=0;
  /* Older [Batting] files may still contain the retired multiplier. */
  if(first==BallMarkerDisplayTime && !_stricmp(text,"ContactPowerBoost"))continue;
  enum Slider index;for(index=first;index<last;++index)if(!_stricmp(text,slider_names[index]))break;
  if(index==last || (seen&(UINT64_C(1)<<index))){logline("NOT APPLIED: unknown or duplicate slider.");return 0;}
  char *end;double x=strtod(equal,&end);while(*end==' '||*end=='\t')++end;
  if(end==equal||*end||!isfinite(x)||x<0||x>100){logline("NOT APPLIED: slider must be a number in [0,100].");return 0;}
  sliders[index]=x;seen|=UINT64_C(1)<<index;
 }
 if(required && seen!=(UINT64_C(1)<<last)-(UINT64_C(1)<<first)){logline("NOT APPLIED: all 22 physics sliders are required.");return 0;}
 return 1;
}
static int load(void) {
    for(unsigned i=0;i<SLIDER_COUNT;++i) sliders[i]=50.0;
    sliders[FullTossPowerBoost]=55.0;
    sliders[SloggerPowerBoost]=55.0;
    sliders[InputPowerContactInfluence]=45.0;
    memcpy(sliders+RightArmPaceRoundWicketChance,bowling_side_defaults,sizeof(bowling_side_defaults));
    return load_section(L"Physics",PitchFriction,BallMarkerDisplayTime,TRUE) &&
           load_section(L"Batting",BallMarkerDisplayTime,RightArmPaceRoundWicketChance,FALSE) &&
           load_section(L"BowlingSides",RightArmPaceRoundWicketChance,SLIDER_COUNT,FALSE);
}

void EG_ReadSliders(void) {
    DWORD n=GetModuleFileNameW(self,config_path,MAX_PATH);
    if(!n || n>=MAX_PATH) return;
    while(n && config_path[n-1]!=L'\\' && config_path[n-1]!=L'/') --n;
    if(!n || n+sizeof(L"GameplaySliders.ini")/sizeof(WCHAR)>MAX_PATH) return;
    wcscpy(config_path+n,L"GameplaySliders.ini");
    config_loaded=load();
}

BOOL EG_BallMarkerLead(float *seconds) {
    if(!config_loaded || !seconds) return FALSE;
    const double milliseconds=20.0*sliders[BallMarkerDisplayTime];
    *seconds=(float)(milliseconds/1000.0);
    char line[128];
    snprintf(line,sizeof(line),"BallMarkerDisplayTime sets the marker lead to %.9g ms.",milliseconds);
    logline(line);
    return TRUE;
}
static float read_float(const BYTE *p) {
    float value;
    memcpy(&value,p,sizeof(value));
    return value;
}

static void log_change(const char *context,enum Slider slider,const char *field,double before,double after) {
    if(before==after) return;
    char line[282];
    snprintf(line,sizeof(line),"%s slider=%s value=%.7g field=%s before=%.9g after=%.9g",
             context,slider_names[slider],sliders[slider],field,before,after);
    logline(line);
}

static void write_float(BYTE *p,float after,const char *context,enum Slider slider,const char *field) {
    float before=read_float(p);
    if(before==after) return;
    memcpy(p,&after,sizeof(after));
    log_change(context,slider,field,before,after);
}

static void scale_float(BYTE *p,double amount,const char *context,enum Slider slider,const char *field) {
    if(amount!=1.0)
        write_float(p,(float)(read_float(p)*amount),context,slider,field);
}

static void scale_spin(BYTE *p,const char *context,enum Slider slider,const char *field) {
    double amount=factor(slider);
    if(amount==1.0) return;
    int16_t before;
    memcpy(&before,p,sizeof(before));
    int16_t after=(int16_t)fmin(32767.0,fmax(-32768.0,round(before*amount)));
    memcpy(p,&after,sizeof(after));
    log_change(context,slider,field,before,after);
}

static void delivery_table(BYTE *table) {
    BYTE *first=(BYTE *)(uintptr_t)u32(table+4),*end=(BYTE *)(uintptr_t)u32(table+8);
    if(!first||end<first||(size_t)(end-first)%40||(size_t)(end-first)>36*6*40) {
        logline("Delivery table rejected: invalid extent.");
        return;
    }
    unsigned count=0;
    for(BYTE *row=first;row<end;row+=40) {
        unsigned type=u32(row);
        if(type>=36) continue;
        const char *name=(const char *)(uintptr_t)u32(at(0x7f0ab8)+type*4);
        BOOL pace=type>=12;
        char context[100];
        snprintf(context,sizeof(context),"delivery=%s pitch_id=%u",name,u32(row+28));
        double pitch_delta=.005*sliders[PitchBounce]-.25;
        double bouncer_delta=pace&&strstr(name,"BOUNCER")?.005*sliders[PaceBowlingBouncerLength]-.25:0.0;
        float hardness=read_float(row+20);
        if(bouncer_delta!=0.0) {
            /* Preserve the existing single float rounding for the stacked deltas. */
            double intermediate=hardness+pitch_delta;
            float after=(float)(hardness+(pitch_delta+bouncer_delta));
            memcpy(row+20,&after,sizeof(after));
            log_change(context,PitchBounce,"hardness",hardness,intermediate);
            log_change(context,PaceBowlingBouncerLength,"hardness",intermediate,after);
        } else if(pitch_delta!=0.0) {
            write_float(row+20,(float)(hardness+pitch_delta),context,PitchBounce,"hardness");
        }
        double friction_delta=.05*sliders[PitchFriction]-2.5;
        if(friction_delta!=0.0)
            write_float(row+24,(float)(read_float(row+24)+friction_delta),context,PitchFriction,"friction");

        if(pace) {
            scale_float(row+4,factor(PaceBowlingSpeedMin),context,PaceBowlingSpeedMin,"speed_min_mps");
            scale_float(row+8,factor(PaceBowlingSpeedMax),context,PaceBowlingSpeedMax,"speed_max_mps");
        } else if(type==5||type==11) {
            double flight=1.5-.01*sliders[SpinBowlingFlight];
            scale_float(row+4,flight,context,SpinBowlingFlight,"speed_min_mps");
            scale_float(row+8,flight,context,SpinBowlingFlight,"speed_max_mps");
        }
        enum Slider spin_slider=SLIDER_COUNT;
        if(pace&&(strstr(name,"OUTSWING")||strstr(name,"INSWING")||strstr(name,"REVERSE")))
            spin_slider=PaceBowlingSwing;
        else if(pace&&(strstr(name,"LEGCUTTER")||strstr(name,"OFFCUTTER")))
            spin_slider=PaceBowlingRevolutions;
        else if(type>=1&&type<=11&&type!=10)
            spin_slider=SpinBowlingRevolutions;
        if(spin_slider!=SLIDER_COUNT) {
            scale_spin(row+32,context,spin_slider,"side_spin_min");
            scale_spin(row+36,context,spin_slider,"side_spin_max");
        }
        ++count;
    }
    char line[128];
    snprintf(line,sizeof(line),"DELIVERIES APPLIED: %u rows, after native XML load.",count);
    logline(line);
}
static void *__attribute__((thiscall)) delivery_load(void *table,const char *path){
 typedef void *(__attribute__((thiscall))*Fn)(void *,const char *);
 void *result=((Fn)at(0x572e20))(table,path);delivery_table((BYTE *)table);return result;
}
static void difficulty_limits(BYTE *records) {
    const double position_delta=.004*sliders[MaxPositionAdjustment]-.2;
    const double trajectory_delta=.005*sliders[MaxTrajectoryAdjustment]-.25;
    if(position_delta==0.0 && trajectory_delta==0.0) return;
    for(unsigned i=0;i<20;++i) {
        BYTE *record=records+i*0xf8;
        float window=read_float(record+0x30);
        if(!isfinite(window) || window<=0.0f) continue;
        char context[64];snprintf(context,sizeof(context),"difficulty_record=%u",i);
        float pos=read_float(record+0x38),trajectory=read_float(record+0x3c);
        if(position_delta!=0.0 && isfinite(pos))
            write_float(record+0x38,(float)fmax(0.0,pos+position_delta),context,MaxPositionAdjustment,"MaxPosAdjust");
        if(trajectory_delta!=0.0 && isfinite(trajectory))
            write_float(record+0x3c,(float)fmax(0.0,trajectory+trajectory_delta),context,MaxTrajectoryAdjustment,"MaxTrajAdjust");
    }
}
static int __cdecl field_load(void *table,const char *name,void *resource){
 typedef int (__cdecl *Fn)(void *,const char *,void *);
 /* This call follows the fresh load of all 20 difficulty records. */
 difficulty_limits(at(0x9c6e40));
 int result=((Fn)at(0x55e9c0))(table,name,resource);
 if((unsigned char)result) {
    double hardness=.005*sliders[FieldBounce]-.25;
    double friction=.0005*sliders[FieldFriction]-.025;
    for(unsigned i=0;i<5;++i) {
        BYTE *row=(BYTE *)table+24*i;
        char context[50];
        snprintf(context,sizeof(context),"field_condition=%u",i);
        if(hardness!=0.0) write_float(row+8,(float)(read_float(row+8)+hardness),context,FieldBounce,"Hardness");
        if(friction!=0.0) write_float(row+12,(float)(read_float(row+12)+friction),context,FieldFriction,"VelocityReduce");
    }
    logline("FIELD APPLIED: five field conditions, after native CFG load.");
 }
 return result;
}

static float adjusted_timing_ideal(float ideal,float window,int advance) {
    enum Slider slider=advance?AdvanceShotTimingDifficulty:ShotTimingDifficulty;
    double multiplier=factor(slider);
    if(multiplier==1.0 || !isfinite(ideal) || !isfinite(window) ||
       ideal<=0.0f || window<=0.0f) return ideal;
    return (float)fmin(ideal*multiplier,window*.999);
}

BOOL EG_ReadBatTimingWidths(int table,int advance,double shot_scale,double *window,double *ideal) {
    if((unsigned)table>=2 || !isfinite(shot_scale) || shot_scale<=0.0) return FALSE;
    const BatTimingWidths input=bat_timing_widths[table];
    if(!isfinite(input.window) || input.window<=0.0f ||
       !isfinite(input.ideal) || input.ideal<=0.0f) return FALSE;
    *window=input.window;
    *ideal=adjusted_timing_ideal((float)(input.ideal*shot_scale),input.window,advance);
    /* A collapsed mistimed interval cannot be used for interpolation. */
    if(*ideal>=*window) *ideal=*window*.999;
    return TRUE;
}

/* Save the game's builder inputs before the slider mutates Ideal. Human and
   CPU tables carry their own native difficulty, Skill and context results. */
__attribute__((used,noinline)) static void timing_width(float *ideal,float window,int advance,const void *table) {
    if(EG_SpeedScaledTiming) {
        const BatTimingWidths input={window,*ideal};
        if(table==at(0x9c6d48)) bat_timing_widths[0]=input;
        if(table==at(0x9c6d9c)) bat_timing_widths[1]=input;
    }
    const float before=*ideal;
    *ideal=adjusted_timing_ideal(before,window,advance);
    log_change(advance?"advance_window":"ordinary_window",
               advance?AdvanceShotTimingDifficulty:ShotTimingDifficulty,"BatWindowIdealSize",before,*ideal);
}

/* The two native call sites have identical stack layout. Entry ESP+16 is
   the Ideal argument to 54EDD0. ESP+48 holds 54EF90's advance flag. */
__attribute__((naked)) static void timing_bridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\t"
        "pushl 40(%ebx)\n\tpushl 84(%ebx)\n\tpushl 48(%ebx)\n\tleal 52(%ebx),%eax\n\tpushl %eax\n\t"
        "call _timing_width\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "jmp *_native_window_builder\n\t");
}

__attribute__((used,noinline)) static void final_velocity(float *velocity,BYTE *actor) {
    unsigned link=u32(actor+0xc1c);
    unsigned first=(unsigned)(uintptr_t)at(0x9c8db0);
    unsigned resource=83;
    if(link>=first && (link-first)%0x138==0) resource=(link-first)/0x138;
    BOOL lofted=u32(actor+0x2e0)!=0;
    const SV_Route *route=resource<83?SV_RouteForResource(resource,lofted):NULL;
    double global_add=shot_force_offset(ShotForce), group_add=0.0;
    const char *group="none";
    enum Slider group_slider=SLIDER_COUNT;
    if(route) {
        for(size_t i=0;i<sizeof(groups)/sizeof(groups[0]);++i) {
            if(strcmp(groups[i].name,route->section)) continue;
            group_slider=groups[i].slider;
            group_add=shot_force_offset(group_slider);
            group=slider_names[group_slider];
            break;
        }
    }
    uint32_t zone=u32(actor+0x2d8);
    enum Slider timing_slider=zone==3?IdealInputPowerBoost:PoorInputPowerPenalty;
    double input_factor=zone==3?shot_factor(IdealInputPowerBoost):
        (zone>=1 && zone<=5?1.25-.005*sliders[PoorInputPowerPenalty]:1.0);
    double loft_factor=lofted?shot_factor(LoftedShotPowerBoost):1.0;
    unsigned bounces;
    double full_toss_factor=sliders[FullTossPowerBoost]!=50.0 &&
        SW_LiveDeliveryBounces(&bounces) && bounces==0?shot_factor(FullTossPowerBoost):1.0;
    double before_squared=0.0;
    for(unsigned i=0;i<3;++i) {
        double component=velocity[i];
        if(!isfinite(component)) return;
        before_squared+=component*component;
    }
    double speed_before=sqrt(before_squared);
    double speed_before_force=speed_before*input_factor*loft_factor*full_toss_factor;
    double combined_add=global_add+group_add;
    /* A stationary ball has no outgoing direction to scale. */
    double target_speed=speed_before>0.0?fmax(0.0,speed_before_force+combined_add):0.0;
    double scale=speed_before>0.0?target_speed/speed_before:1.0;
    double after_squared=0.0;
    float scaled[3];
    for(unsigned i=0;i<3;++i) {
        double result=velocity[i]*scale;
        if(!isfinite(result) || fabs(result)>FLT_MAX) return;
        scaled[i]=(float)result;
        after_squared+=(double)scaled[i]*scaled[i];
    }
    if(scale!=1.0) memcpy(velocity,scaled,sizeof(scaled));
    double speed_after=sqrt(after_squared);
    if(speed_before>0.0 && (global_add!=0.0 || group_add!=0.0 || input_factor!=1.0 ||
       loft_factor!=1.0 || full_toss_factor!=1.0)) {
        char context[125];
        snprintf(context,sizeof(context),"shot=%s",route?route->section:"native/unmapped");
        const enum Slider applied[]={timing_slider,LoftedShotPowerBoost,FullTossPowerBoost};
        const double amounts[]={input_factor,loft_factor,full_toss_factor};
        double intermediate=speed_before;
        for(unsigned i=0;i<sizeof(applied)/sizeof(applied[0]);++i) {
            if(amounts[i]==1.0) continue;
            double result=intermediate*amounts[i];
            log_change(context,applied[i],"speed_mps",intermediate,result);
            intermediate=result;
        }
        log_change(context,ShotForce,"unclamped_speed_mps",speed_before_force,speed_before_force+global_add);
        if(group_slider!=SLIDER_COUNT)
            log_change(context,group_slider,"unclamped_speed_mps",speed_before_force+global_add,speed_before_force+combined_add);
    }
    char line[384];
    snprintf(line,sizeof(line),
             "SHOT FORCE section=%s group=%s global_add_mps=%.7g group_add_mps=%.7g combined_add_mps=%.7g "
             "speed_before_force_mps=%.7g speed_after_mps=%.7g",
             route?route->section:"native/unmapped",group,global_add,group_add,combined_add,
             speed_before_force,speed_after);
    EG_Log(EG_STROKE,"Sliders",line);
}
/* At 0x55839B the caller has pushed both arguments for 0x5964A0.
   At bridge entry ESP+4 is contact position and ESP+8 is outgoing velocity.
   PUSHFD/PUSHAD move those to saved frame +40/+44. Scale only velocity
   after spin preparation, before the accessor returns to the ball setter. */
__attribute__((naked)) static void velocity_bridge(void){
 __asm__ volatile("pushfl\n\tpushal\n\tmovl %esp,%ebx\n\tsubl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\tfxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\tpushl 4(%ebx)\n\tmovl 44(%ebx),%eax\n\tpushl %eax\n\tcall _final_velocity\n\taddl $16,%esp\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tjmp *_native_state\n\t");
}
LONG GetSlidersStatus(void) {return status;}
void EG_InitSliders(void){
 if(InterlockedCompareExchange(&initialized,1,0))return;
 if(!config_loaded)return;
 for(unsigned i=0;i<SLIDER_COUNT;++i) {
     char line[120];
     snprintf(line,sizeof(line),"SLIDER %s=%.7g",slider_names[i],sliders[i]);
     logline(line);
 }
 base=(BYTE *)GetModuleHandleW(NULL);
 IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)base;
 IMAGE_NT_HEADERS32 *pe=(IMAGE_NT_HEADERS32 *)(base+dos->e_lfanew);
 if(dos->e_magic!=IMAGE_DOS_SIGNATURE||pe->Signature!=IMAGE_NT_SIGNATURE||pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||pe->OptionalHeader.ImageBase!=0x400000||pe->OptionalHeader.SizeOfImage<6606446u){logline("NOT APPLIED: incompatible PE layout.");return;}
 const struct {
     uint32_t va;
     size_t length;
     BYTE opcode;
     const void *target;
     BYTE expected[10];
 } sites[]={
     {0x56c500,5,0xe8,delivery_load,{0xe8,0x1b,0x69,0,0}},
     {0x55f3cd,5,0xe8,field_load,{0xe8,0xee,0xf5,0xff,0xff}},
     {0x55839b,5,0xe8,velocity_bridge,{0xe8,0xc0,0xcf,0x03,0x00}},
     {0x54f083,5,0xe8,timing_bridge,{0xe8,0x48,0xfd,0xff,0xff}},
     {0x54f09d,5,0xe8,timing_bridge,{0xe8,0x2e,0xfd,0xff,0xff}}
 };
 DWORD old[sizeof(sites)/sizeof(sites[0])],unused;
 unsigned count=(EG_SpeedScaledTiming || sliders[ShotTimingDifficulty]!=50.0 || sliders[AdvanceShotTimingDifficulty]!=50.0)?
     sizeof(sites)/sizeof(sites[0]):3;
 for(unsigned i=0;i<count;++i) {
     if(memcmp(at(sites[i].va),sites[i].expected,sites[i].length)) {
         logline("NOT APPLIED: live hook signature conflict.");
         return;
     }
 }
 for(unsigned i=0;i<count;++i) {
     if(!VirtualProtect(at(sites[i].va),sites[i].length,PAGE_EXECUTE_READWRITE,&old[i])) {
         for(unsigned j=i;j-- > 0;) VirtualProtect(at(sites[j].va),sites[j].length,old[j],&unused);
         logline("NOT APPLIED: memory protection failure.");
         return;
     }
 }
 native_state=at(0x595360);
 native_window_builder=at(0x54edd0);
 for(unsigned i=0;i<count;++i) {
     BYTE *destination=at(sites[i].va);
     BYTE code[10];
     memset(code,0x90,sites[i].length);
     code[0]=sites[i].opcode;
     uint32_t relative=(uint32_t)(uintptr_t)sites[i].target-(uint32_t)(uintptr_t)(destination+5);
     memcpy(code+1,&relative,4);
     memcpy(destination,code,sites[i].length);
     FlushInstructionCache(GetCurrentProcess(),destination,sites[i].length);
 }
 for(unsigned i=count;i-- > 0;) VirtualProtect(at(sites[i].va),sites[i].length,old[i],&unused);
 status=1;
 logline("APPLIED: 22 physics sliders and 11 batting sliders. Restart after editing GameplaySliders.ini.");
}

