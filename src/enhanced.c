#include "enhanced.h"
#include "StrokeVariation/compatibility.h"
#include "StrokeVariation/ball_length.h"
#include "StrokeVariation/body_contact.h"
#include "StrokeVariation/hook.h"
#include "NightTest/night_test.h"
#include <stdio.h>
#include <wchar.h>
#include <stdint.h>

HMODULE EG_Module;
BOOL EG_BowlingEnabled, EG_FieldingEnabled;
BOOL EG_SpeedScaledTiming;
BOOL EG_TimeMistimedPower;
BOOL EG_UseContactForMistimedPower;
static volatile LONG initialized;

void EG_InitBowling(void);
void EG_InitPlan(void);
void EG_InitCPU(void);
void EG_InitFreeHit(void);
void EG_InitLineup(void);
void EG_InitLineupScreens(void);
void EG_InitSliders(void);
void EG_ReadSliders(void);
void EG_InitStroke(void);
LONG GetBowlingPlanStatus(void);
LONG GetCpuVsCpuStatus(void);
LONG GetFreeHitStatus(void);
LONG GetLineupStatus(void);
LONG GetLineupScreensStatus(void);
LONG GetSlidersStatus(void);
LONG GetStrokeVariationStatus(void);
LONG GetBowlingMarkerStatus(void);
LONG GetBowlingTargetsStatus(void);
LONG GetBowlingWideLimitsStatus(void);
LONG GetBowlingStaminaStatus(void);
LONG GetBowlingMeterStatus(void);
LONG GetBowlingCpuSelectionStatus(void);
LONG GetBowlingAccuracyScatterStatus(void);
LONG GetBowlingScatterLogStatus(void);
LONG GetBowlingSidesStatus(void);
LONG GetBowlingSwingStatus(void);
LONG GetBowlingSwingTemplateStatus(void);

static BOOL sibling(const WCHAR *file,WCHAR path[MAX_PATH]) {
    DWORD n=GetModuleFileNameW(EG_Module,path,MAX_PATH);
    if(!n || n>=MAX_PATH) return FALSE;
    while(n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
    if(!n || n+wcslen(file)>=MAX_PATH) return FALSE;
    wcscpy(path+n,file);
    return TRUE;
}

static const WCHAR *const log_names[]={
    L"EnhancedGameplay.log",L"GameplaySettings.log",L"BowlingRotations.log",
    L"FieldingRotations.log",L"Lineups.log",L"GameplaySliders.log",L"StrokeVariation.log",
    L"BowlingDeliveries.log"
};

static void reset_logs(void) {
    for(unsigned i=0;i<sizeof(log_names)/sizeof(log_names[0]);++i) {
        WCHAR path[MAX_PATH];
        if(!sibling(log_names[i],path)) continue;
        HANDLE file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                                NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(file!=INVALID_HANDLE_VALUE) CloseHandle(file);
    }
}

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    WCHAR path[MAX_PATH];
    SYSTEMTIME t;
    char line[4096];
    DWORD written;
    if(!sibling(log_names[channel],path)) return;
    HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,
                            OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) return;
    GetLocalTime(&t);
    int length=snprintf(line,sizeof(line),"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%s] %.3900s\r\n",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,source,message);
    if(length>0 && (size_t)length<sizeof(line)) WriteFile(file,line,(DWORD)length,&written,NULL);
    CloseHandle(file);
}

static int toggle(const WCHAR *path,const WCHAR *key,BOOL default_on) {
    WCHAR value[16];
    GetPrivateProfileStringW(L"Gameplay",key,default_on?L"1":L"0",value,16,path);
    if(!wcscmp(value,L"1")) return 1;
    if(!wcscmp(value,L"0")) return 0;
    char line[160];
    snprintf(line,sizeof(line),"Invalid setting %ls. Use 0 or 1.",key);
    EG_Log(EG_SETTINGS,"EnhancedGameplay",line);
    return -1;
}

static BOOL report(const char *name,BOOL enabled,BOOL success) {
    EG_Log(EG_MAIN,name,enabled?(success?"APPLIED":"NOT APPLIED. See module log."):"Disabled by configuration.");
    return !enabled || success;
}

void InitializeASI(void) {
    WCHAR exe[MAX_PATH],settings[MAX_PATH];
    char hash[65],error[256]={0},line[384];
    HMODULE pinned;
    if(InterlockedCompareExchange(&initialized,1,0)) return;
    reset_logs();
    EG_Log(EG_MAIN,"EnhancedGameplay","Cricket07EnhancedGameplay 2.4.20 initializing.");
    DWORD length=GetModuleFileNameW(NULL,exe,MAX_PATH);
    BYTE *image=(BYTE *)GetModuleHandleW(NULL);
    if(!length || length>=MAX_PATH || (uintptr_t)image!=0x400000u ||
       !SV_CheckImageLayout(image,error,sizeof(error))) {
        EG_Log(EG_MAIN,"EnhancedGameplay","NOT APPLIED. Unsupported executable path or loaded PE layout.");
        return;
    }
    int identity=SV_HashExecutableFile(exe,hash);
    if(identity<0) EG_Log(EG_MAIN,"EnhancedGameplay","Executable SHA-256 unavailable. Checking on-disk routines.");
    else {
        snprintf(line,sizeof(line),"Executable SHA-256 %s: %s",identity?"matches reference":"differs from reference (warning)",hash);
        EG_Log(EG_MAIN,"EnhancedGameplay",line);
    }
    if(!SV_CheckNativeRoutinesFile(exe,error,sizeof(error))) {
        snprintf(line,sizeof(line),"NOT APPLIED. On-disk routine check failed: %s",error);
        EG_Log(EG_MAIN,"EnhancedGameplay",line);
        return;
    }
    snprintf(line,sizeof(line),"%u on-disk routine ranges match. Module installers verify live hook sites.",(unsigned)SV_RoutineRegionCount());
    EG_Log(EG_MAIN,"EnhancedGameplay",line);

    if(!sibling(L"GameplaySettings.ini",settings) || GetFileAttributesW(settings)==INVALID_FILE_ATTRIBUTES) {
        EG_Log(EG_MAIN,"EnhancedGameplay","NOT APPLIED. GameplaySettings.ini unavailable.");
        return;
    }
    int bowling=toggle(settings,L"EnableDynamicBowlingRotations",TRUE);
    int fielding=toggle(settings,L"EnableDynamicFieldingRoatitions",TRUE);
    int cpu=toggle(settings,L"EnableCPUvsCPU",TRUE);
    int freeHit=toggle(settings,L"EnableFreeHit",TRUE);
    int lineup=toggle(settings,L"EnableLineupsFix",TRUE);
    int bothLineups=toggle(settings,L"EnableBothTeamLineups",TRUE);
    int speedTiming=toggle(settings,L"EnableSpeedScaledTiming",FALSE);
    int timeMistimedPower=toggle(settings,L"UseTimingForPoorInputPower",FALSE);
    int contactMistimedPower=toggle(settings,L"UseContactParameterForPoorInputPower",FALSE);
    int noSecondaryBody=toggle(settings,L"DisableSecondaryBatterBodyCollision",FALSE);
    int noEdgeRewrite=toggle(settings,L"DisablePostEdgeVelocityRewrite",FALSE);
    int noSweepToHook=toggle(settings,L"DisableSweepToHookSubstitution",TRUE);
    int nightTests=toggle(settings,L"EnableNightTestMatches",FALSE);
    if(bowling<0 || fielding<0 || cpu<0 || freeHit<0 || lineup<0 || bothLineups<0 ||
       speedTiming<0 || timeMistimedPower<0 || contactMistimedPower<0 ||
       noSecondaryBody<0 || noEdgeRewrite<0 || noSweepToHook<0 || nightTests<0) {
        EG_Log(EG_MAIN,"EnhancedGameplay","NOT APPLIED. Invalid gameplay toggle.");
        return;
    }
    EG_BowlingEnabled=bowling;
    EG_FieldingEnabled=fielding;
    EG_SpeedScaledTiming=speedTiming;
    EG_TimeMistimedPower=timeMistimedPower;
    EG_UseContactForMistimedPower=contactMistimedPower;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                           (LPCWSTR)(uintptr_t)&InitializeASI,&pinned)) {
        EG_Log(EG_MAIN,"EnhancedGameplay","NOT APPLIED. Unable to pin ASI for process lifetime.");
        return;
    }

    // Lineup checks its native routine bodies before any of our other hooks run.
    if(lineup) EG_InitLineup();
    if(bothLineups) EG_InitLineupScreens();
    if(freeHit) EG_InitFreeHit();
    if(cpu) EG_InitCPU();
    BOOL ballLength=EG_InstallBallLength(image,settings);
    BOOL secondaryBody= !noSecondaryBody || EG_DisableSecondaryBatterBodyCollision(image);
    BOOL edgeRewrite= !noEdgeRewrite || EG_DisablePostEdgeVelocityRewrite(image);
    BOOL sweepToHook= !noSweepToHook || SV_DisableSweepToHookSubstitution(image);
    if(noSweepToHook) EG_Log(EG_SETTINGS,"SweepToHookSubstitution",sweepToHook?
        "APPLIED. Keep the selected sweep instead of substituting a hook.":
        "NOT APPLIED. Native instruction signature or code-page protection check failed.");
    BOOL nightTestStatus= !nightTests || EG_InstallNightTests(image);
    EG_ReadSliders();
    EG_InitBowling();
    EG_InitStroke();
    BOOL humanShots=SV_EnableHumanShotCandidates(image);
    EG_Log(EG_STROKE,"StrokeVariation",humanShots?
        "Human candidates enabled: LEG_GLANCE_CPU_01 uses [LEG_GLANCE], ON_DRIVE_PUNCHED_01 uses [ON_DRIVE_PUNCHED].":
        "Human candidates NOT APPLIED: native descriptor entries differ or cannot be updated.");
    EG_InitSliders();
    if(bowling || fielding) EG_InitPlan();

    BOOL complete=report("Lineup",lineup,GetLineupStatus()==1);
    complete &= report("LineupScreens",bothLineups,GetLineupScreensStatus()==1);
    complete &= report("FreeHit",freeHit,GetFreeHitStatus()==1);
    complete &= report("CpuVsCpu",cpu,GetCpuVsCpuStatus()==1);
    complete &= report("BallLength",TRUE,ballLength);
    complete &= report("SecondaryBatterBodyCollision",noSecondaryBody,secondaryBody);
    complete &= report("PostEdgeVelocityRewrite",noEdgeRewrite,edgeRewrite);
    complete &= report("SweepToHookSubstitution",noSweepToHook,sweepToHook);
    complete &= report("NightTests",nightTests,nightTestStatus);
    complete &= report("Bowling",TRUE,GetBowlingMarkerStatus()==1 &&
        GetBowlingTargetsStatus()>=0 && GetBowlingWideLimitsStatus()==1 &&
        GetBowlingStaminaStatus()>=0 && GetBowlingMeterStatus()>=0 &&
        GetBowlingCpuSelectionStatus()>=0 &&
        GetBowlingAccuracyScatterStatus()>=0 && GetBowlingScatterLogStatus()==1 &&
        GetBowlingSwingStatus()>=0 && GetBowlingSwingTemplateStatus()>=0);
    complete &= report("BowlingSides",TRUE,GetBowlingSidesStatus()==1);
    complete &= report("StrokeVariation",TRUE,GetStrokeVariationStatus()==1);
    complete &= report("HumanShotCandidates",TRUE,humanShots);
    complete &= report("Sliders",TRUE,GetSlidersStatus()==1);
    complete &= report("BowlingRotations",bowling,GetBowlingPlanStatus()==1);
    complete &= report("FieldingRotations",fielding,GetBowlingPlanStatus()==1);
    EG_Log(EG_MAIN,"EnhancedGameplay",complete?"READY. All requested modules applied.":"PARTIAL STARTUP. A requested module did not apply.");
}

BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID reserved) {
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH) {
        EG_Module=instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
