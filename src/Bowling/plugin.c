#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "marker.h"
#include "targets.h"
#include "wide.h"
#include "stamina.h"
#include "bugs.h"
#include "sides.h"
#include "swing.h"
#include "swing_template.h"

#define module_self EG_Module
static volatile LONG initialized, status, target_status, wide_status, stamina_status, swing_status, swing_template_status, side_status;
static volatile LONG scatter_log_status;

static void log_line(const char *line) {
    if(!strncmp(line,"Config:",7) || !strncmp(line,"Config WideLimits",17)) return;
    EG_Log(EG_SETTINGS,"Bowling",line);
}

/* Diagnostic only: acceptance depends on mapped PE and routine signatures. */


static BM_Context context;
static WH_Context stamina_context;
static BF_Context fixes_context;

void EG_InitBowling(void) {
    float seconds=1.0f;
    WL_Settings wide;
    WCHAR path[32768];
    DWORD n;
    if (InterlockedCompareExchange(&initialized,1,0)) return;
    InterlockedExchange(&side_status,BS_Install((BYTE *)GetModuleHandleW(NULL),log_line)?1:-1);
    EG_BallMarkerLead(&seconds);
    n=GetModuleFileNameW(module_self,path,sizeof(path)/sizeof(path[0]));
    if (n && n<sizeof(path)/sizeof(path[0])) {
        while (n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
        if (n+sizeof(L"BowlingTargets.ini")/sizeof(WCHAR)<=sizeof(path)/sizeof(path[0])) {
            memcpy(path+n,L"BowlingTargets.ini",sizeof(L"BowlingTargets.ini"));
            InterlockedExchange(&target_status,BT_Apply((BYTE *)GetModuleHandleW(NULL),path,log_line));
        } else {
            log_line("TARGETS NOT APPLIED: config path too long.");
            InterlockedExchange(&target_status,-1);
        }
    } else {
        log_line("TARGETS NOT APPLIED: config path unavailable.");
        InterlockedExchange(&target_status,-1);
    }
    n=GetModuleFileNameW(module_self,path,sizeof(path)/sizeof(path[0]));
    if(n && n<sizeof(path)/sizeof(path[0])) {
        while(n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
        if(n+sizeof(L"GameplaySettings.ini")/sizeof(WCHAR)<=sizeof(path)/sizeof(path[0])) {
            memcpy(path+n,L"GameplaySettings.ini",sizeof(L"GameplaySettings.ini"));
            BOOL fix_stamina=WH_ReadSetting(path,log_line);
            BOOL stamina_ok=WH_Install(&stamina_context,(BYTE *)GetModuleHandleW(NULL),fix_stamina,log_line);
            InterlockedExchange(&stamina_status,stamina_ok?(fix_stamina?1:0):-1);
            BF_Settings fixes;
            BF_ReadSettings(path,&fixes,log_line);
            BF_Apply(&fixes_context,(BYTE *)GetModuleHandleW(NULL),&fixes,log_line);
            InterlockedExchange(&scatter_log_status,BF_InstallScatterObservation((BYTE *)GetModuleHandleW(NULL),log_line)?1:-1);
            BOOL swing_enabled=SW_ReadSetting(path,log_line);
            BOOL swing_ok=SW_Install((BYTE *)GetModuleHandleW(NULL),swing_enabled,log_line);
            InterlockedExchange(&swing_status,swing_ok?(swing_enabled?1:0):-1);
            BOOL template_enabled=ST_ReadSetting(path,log_line);
            BOOL template_ok=ST_Install((BYTE *)GetModuleHandleW(NULL),template_enabled,log_line);
            InterlockedExchange(&swing_template_status,template_ok?(template_enabled?1:0):-1);
            WL_ReadSettings(path,&wide,log_line);
            BYTE *image=(BYTE *)GetModuleHandleW(NULL);
            BOOL ok=WL_Apply(image,&wide,log_line);
            if(ok)ok=WL_InstallMovement(image,log_line);
            InterlockedExchange(&wide_status,ok?1:-1);
        } else {
            log_line("SWING LANDING NOT APPLIED: config path too long.");InterlockedExchange(&swing_status,-1);
            InterlockedExchange(&swing_template_status,-1);
            log_line("WIDE LIMITS NOT APPLIED: config path too long.");InterlockedExchange(&wide_status,-1);
        }
    } else {
        log_line("SWING LANDING NOT APPLIED: config path unavailable.");InterlockedExchange(&swing_status,-1);
        InterlockedExchange(&swing_template_status,-1);
        log_line("WIDE LIMITS NOT APPLIED: config path unavailable.");InterlockedExchange(&wide_status,-1);
    }
    if (!BM_Install(&context,(BYTE *)GetModuleHandleW(NULL),seconds,log_line)) {
        InterlockedExchange(&status,-1);
        return;
    }
    InterlockedExchange(&status,1);
}
LONG GetBowlingMarkerStatus(void) { return InterlockedCompareExchange(&status,0,0); }
LONG GetBowlingTargetsStatus(void) { return InterlockedCompareExchange(&target_status,0,0); }
LONG GetBowlingWideLimitsStatus(void) { return InterlockedCompareExchange(&wide_status,0,0); }
LONG GetBowlingStaminaStatus(void) { return InterlockedCompareExchange(&stamina_status,0,0); }
LONG GetBowlingMeterStatus(void) { return InterlockedCompareExchange(&fixes_context.status[BF_METER],0,0); }
LONG GetBowlingCpuSelectionStatus(void) { return InterlockedCompareExchange(&fixes_context.status[BF_CPU],0,0); }
LONG GetBowlingAccuracyScatterStatus(void) { return InterlockedCompareExchange(&fixes_context.status[BF_SCATTER],0,0); }
LONG GetBowlingScatterLogStatus(void) { return InterlockedCompareExchange(&scatter_log_status,0,0); }
LONG GetBowlingSidesStatus(void) { return InterlockedCompareExchange(&side_status,0,0); }
LONG GetBowlingSwingStatus(void) { return InterlockedCompareExchange(&swing_status,0,0); }
LONG GetBowlingSwingTemplateStatus(void) { return InterlockedCompareExchange(&swing_template_status,0,0); }
BOOL GetBowlingSwingObservation(SW_Observation *out,size_t size) { return SW_LastObservation(out,size); }

