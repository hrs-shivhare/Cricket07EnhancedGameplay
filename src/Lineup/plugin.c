#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "selection.h"
#include "hook.h"
#include "compatibility.h"

#define THISCALL __attribute__((thiscall))
typedef void *( __cdecl *GetModeFn)(void);
typedef BYTE *( __cdecl *LookupFn)(uint32_t);
typedef int ( __cdecl *IntegerFn)(void);
typedef void (THISCALL *StageFn)(void *, int, uint32_t, uint16_t *);
typedef void (THISCALL *OriginalFn)(void *);
typedef uint16_t ( __cdecl *CaptainFn)(const uint16_t *, const void *);
typedef void (THISCALL *FinalizeFn)(void *, int);


static BYTE *image_base;
static void *original_entry;
static volatile LONG initialized, status, selecting;
static uint16_t read16(const void *p) { uint16_t v; memcpy(&v,p,2); return v; }
static uint32_t read32(const void *p) { uint32_t v; memcpy(&v,p,4); return v; }
static void write16(void *p,uint16_t v) { memcpy(p,&v,2); }
static void *address(uint32_t va) { return image_base + (va - 0x400000u); }

static void log_line(const char *line) { EG_Log(EG_LINEUPS, "Lineup", line); }





static size_t read_squad(uint32_t team_id,C07Player *players) {
    BYTE *team=((LookupFn)address(0x4e04b0))(team_id);
    int n=((IntegerFn)address(0x4e0550))();
    size_t count=0;
    if (!team || n<11 || n>C07_MAX_PLAYERS) return 0;
    for (int i=0;i<n;++i) {
        uint16_t id=read16(team+i*2);
        BYTE *record;
        C07Player p;
        if (!id) continue;
        record=((LookupFn)address(0x4d8f10))(id);
        if (!record) return 0;
        p.id=id;
        p.role=record[0x15f]&15;
        p.skill=(BYTE)((read32(record+0x6c)>>6)&63);
        p.accuracy=(BYTE)((read32(record+0x74)>>12)&63);
        p.primary_field=(BYTE)((read32(record+0x84)>>10)&15);
        p.secondary_field=(BYTE)((read32(record+0x84)>>14)&15);
        p.legacy_keeper=(BYTE)(read32(record+0x8c)&63);
        players[count++]=p;
    }
    return count;
}

static void log_selection(int side,uint32_t team,int pitch,int is_test,
                          const C07Selection *s) {
    char line[2304];
    int used=snprintf(line,sizeof(line),"SELECTED side=%d team=%lu pitch=%d format=%s keeper=%u XI:",
                      side,(unsigned long)team,pitch,is_test?"Test":"limited",s->keeper);
    for (int i=0;i<11 && used>0 && (size_t)used<sizeof(line)-100;++i) {
        BYTE *p=((LookupFn)address(0x4d8f10))(s->xi[i]);
        unsigned raw=(read32(p+0x6c)>>6)&63;
        unsigned skill=*(image_base+0x3985f9u+2*(raw>62?62:raw));
        used+=snprintf(line+used,sizeof(line)-(size_t)used," %d=%u(%.55s,B%u)",
                       i+1,s->xi[i],(const char *)p+4,skill);
    }
    line[sizeof(line)-1]=0;
    log_line(line);
}

static void THISCALL selection_hook(void *object) {
    BYTE *self=(BYTE *)object, *g;
    int side, pitch, is_test;
    uint32_t team_id;
    C07Player players[C07_MAX_PLAYERS];
    C07Selection result;
    uint16_t pool[C07_MAX_PLAYERS+1]={0};
    size_t count;
    if (InterlockedCompareExchange(&selecting,1,0)) {
        ((OriginalFn)original_entry)(object);
        return;
    }
    side=(int)read32(self+0x34);
    team_id=read32(self+0x38);
    g=((GetModeFn)address(0x40bad0))();
    if (!g || side<0 || side>1 || read32(self+0x30)!=(uint32_t)(uintptr_t)(g+0xfc))
        goto original;
    count=read_squad(team_id,players);
    pitch=((IntegerFn)address(0x487c10))();
    is_test=((IntegerFn)address(0x487c30))()==-1;
    if (!c07_select(players,count,pitch,is_test,&result)) goto original;

    /* Selection is complete before touching live state. The former native
       role-selection passes and their ID filters are no longer invoked. */
    memcpy(g+0xfc+side*22,result.xi,sizeof(result.xi));
    memcpy(g+0x12c+side*12,result.bowling,sizeof(result.bowling));
    write16(g+0x128+side*2,result.keeper);
    memset(g+0x168+side*18,0,18);
    for (size_t i=0;i<result.bench_count && i<9;++i)
        write16(g+0x168+side*18+i*2,result.bench[i]);
    g[0x18c+side]=(BYTE)(result.bench_count?result.bench_count-1:0);
    memcpy(pool,result.bowling,sizeof(result.bowling));
    ((StageFn)address(0x413400))(self,side,team_id,pool);
    {
        BYTE *team=((LookupFn)address(0x4e04b0))(team_id);
        uint16_t captain=((CaptainFn)address(0x4da740))(
            (const uint16_t *)(g+0xfc+side*22),team);
        write16(g+0x198+side*2,captain);
    }
    ((FinalizeFn)address(0x414950))(g+0xe0,side);
    log_selection(side,team_id,pitch,is_test,&result);
    InterlockedExchange(&selecting,0);
    return;
original:
    log_line("FALLBACK: invalid/unexpected selector or roster; using original builder for this request.");
    ((OriginalFn)original_entry)(object);
    InterlockedExchange(&selecting,0);
}

void EG_InitLineup(void) {
    char reason[256],line[300];
    HMODULE pinned;
    if (InterlockedCompareExchange(&initialized,1,0)) return;
    image_base=(BYTE *)GetModuleHandleW(NULL);
    if ((uintptr_t)image_base!=0x400000u) {
        status=-1;
        log_line("NOT APPLIED: required fixed-address layout is not loaded at base 0x400000.");
        return;
    }
    if(!C07CheckImage(image_base,reason,sizeof(reason))) {
        status=-1;
        snprintf(line,sizeof(line),"NOT APPLIED: compatibility check failed: %s.",reason);
        EG_Log(EG_MAIN,"Lineup",line);
        return;
    }
    EG_Log(EG_MAIN,"Lineup",reason);
    /* A process-lifetime detour must never outlive its DLL. */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCWSTR)(uintptr_t)&selection_hook,&pinned) ||
        !C07InstallHook(image_base,(const void *)&selection_hook,&original_entry)) {
        status=-2;
        log_line("NOT APPLIED: conflicting entry bytes or hook installation failure.");
        return;
    }
    status=1;
    log_line("APPLIED: automatic lineup builder at VA 0x417330 (RVA 0x17330).");
    log_line("Rules: limited ALL/ASP Accuracy first; applicable Test BAT/ALL Skill flex before bowling; missing OBW join BWL/ALL; keeper competes for opener. Test batting positions 3 and 4 are swapped after ordering.");
}

LONG GetLineupStatus(void) { return InterlockedCompareExchange(&status,0,0); }

