#include "wide.h"
#include "wide_reference.h"
#include "targets.h"
#include "movement_reference.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const WCHAR *keys[WL_COUNT] = {L"LimitedOversOffside",L"LimitedOversLegside",L"TestOffside",L"TestLegside"};
static const char *key_names[WL_COUNT] = {"LimitedOversOffside","LimitedOversLegside","TestOffside","TestLegside"};
static const float defaults[WL_COUNT] = {0.75f,0.25f,1.10f,0.80f};
static void say(BM_Log log,const char *text) { if(log)log(text); }
static BYTE *movement_image;
void *wl_movement_forward;

void WL_ReadSettings(const WCHAR *path,WL_Settings *out,BM_Log log) {
    WCHAR value[128];
    char line[220];
    if(!out)return;
    for(unsigned i=0;i<WL_COUNT;++i) {
        DWORD n=0;
        out->metres[i]=defaults[i];
        if(path&&*path) n=GetPrivateProfileStringW(L"WideLimits",keys[i],L"",value,128,path);
        if(!n)continue;
        float v;
        if(n>=127||!BT_ParseCoordinate(value,&v)||v<0) {
            snprintf(line,sizeof(line),"WARNING: invalid WideLimits.%s; using native %.2fm (finite nonnegative metres required).",key_names[i],(double)defaults[i]);
            say(log,line);
        } else out->metres[i]=v;
    }
    snprintf(line,sizeof(line),"Config WideLimits (metres): LimitedOversOffside=%.6g, LimitedOversLegside=%.6g, TestOffside=%.6g, TestLegside=%.6g.",
             (double)out->metres[0],(double)out->metres[1],(double)out->metres[2],(double)out->metres[3]);
    say(log,line);
}

static BOOL operand(unsigned offset) {
    for(unsigned i=0;i<WL_COUNT;++i)
        if(offset>=wl_operand_offsets[i]&&offset<wl_operand_offsets[i]+4)return TRUE;
    return FALSE;
}

BOOL WL_Validate(BYTE *base,BM_Log log) {
    size_t size;
    if(!BM_Validate(base,&size,log))return FALSE;
    if(size<WL_RVA+sizeof(wl_reference)||
       !BM_ImageRange(base,WL_RVA,sizeof(wl_reference),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)) {
        say(log,"WIDE LIMITS NOT APPLIED: lateral predicate is outside compatible executable storage.");return FALSE;
    }
    for(unsigned i=0;i<sizeof(wl_reference);++i) {
        if(!operand(i)&&base[WL_RVA+i]!=wl_reference[i]) {
            say(log,"WIDE LIMITS NOT APPLIED: incompatible lateral predicate instructions or overlapping modification.");return FALSE;
        }
    }
    for(unsigned i=0;i<WL_COUNT;++i) {
        float v;memcpy(&v,base+WL_RVA+wl_operand_offsets[i],4);
        if(!isfinite(v)||v<0) { say(log,"WIDE LIMITS NOT APPLIED: existing limit operands are incompatible.");return FALSE; }
    }
    return TRUE;
}

BOOL WL_Apply(BYTE *base,const WL_Settings *settings,BM_Log log) {
    BYTE before[sizeof(wl_reference)];
    DWORD old,ignored;
    unsigned changed=0;
    char line[220];
    if(!settings)return FALSE;
    for(unsigned i=0;i<WL_COUNT;++i)if(!isfinite(settings->metres[i])||settings->metres[i]<0)return FALSE;
    if(!WL_Validate(base,log))return FALSE;
    memcpy(before,base+WL_RVA,sizeof(before));
    for(unsigned i=0;i<WL_COUNT;++i)
        if(memcmp(before+wl_operand_offsets[i],&settings->metres[i],4))++changed;
    if(changed) {
        if(!VirtualProtect(base+WL_RVA,sizeof(before),PAGE_EXECUTE_READWRITE,&old))goto failed;
        if(memcmp(base+WL_RVA,before,sizeof(before))) {
            VirtualProtect(base+WL_RVA,sizeof(before),old,&ignored);goto failed;
        }
        /* Startup only: replace four immediate floats, never branch/call opcodes. */
        for(unsigned i=0;i<WL_COUNT;++i)memcpy(base+WL_RVA+wl_operand_offsets[i],&settings->metres[i],4);
        if(!FlushInstructionCache(GetCurrentProcess(),base+WL_RVA,sizeof(before))||
           !VirtualProtect(base+WL_RVA,sizeof(before),old,&ignored)) {
            for(unsigned i=0;i<WL_COUNT;++i)memcpy(base+WL_RVA+wl_operand_offsets[i],before+wl_operand_offsets[i],4);
            FlushInstructionCache(GetCurrentProcess(),base+WL_RVA,sizeof(before));
            VirtualProtect(base+WL_RVA,sizeof(before),old,&ignored);goto failed;
        }
    }
    snprintf(line,sizeof(line),"WIDE LIMITS APPLIED: %u/4 operands changed; judging plane, handedness/end mapping, movement exemption and high-ball rules retained.",changed);
    say(log,line);return TRUE;
failed:
    say(log,"WIDE LIMITS NOT APPLIED: protection/finalization failed or predicate changed during initialization; original limits retained.");
    return FALSE;
}

/* Only reached from the lateral predicate's final call to publish a wide.
 * Native limits, guards and native movement forgiveness have already run. */
BOOL WL_ShouldForgiveOffside(BYTE *striker,const float *position) {
    typedef BYTE *(*GetBackend)(void);
    typedef float *(BM_THISCALL *GetPosition)(BYTE *,float *);
    BYTE *base=movement_image,*backend;
    float actor_position[3],ball_x,striker_off,ball_off,off_limit,boundary;
    int8_t end;
    int16_t overs;
    int sign;
    if(!base||!BM_Readable(striker,0x2cdu)||!BM_Readable(position,12)||striker[0x2cc]>1)return FALSE;
    memcpy(&ball_x,position,4);
    if(!isfinite(ball_x))return FALSE;
    backend=((GetBackend)(base+0xbad0u))();
    if(!BM_Readable(backend,0x1c3u))return FALSE;
    end=(int8_t)backend[0x1c2];
    if(end!=1&&end!=-1)return FALSE;
    ((GetPosition)(base+0x2c500u))(striker,actor_position);
    if(!isfinite(actor_position[0]))return FALSE;
    sign=(striker[0x2cc]? -1:1)*end;
    striker_off=(float)sign*actor_position[0];
    ball_off=(float)sign*ball_x;
    if(!(striker_off>0))return FALSE;
    memcpy(&overs,base+BM_MATCH_RVA+0x58c4,2);
    /* Read the actual patched native operand so the configured match-format
       off-side limit is also the limit used by this exception. */
    memcpy(&off_limit,base+WL_RVA+wl_operand_offsets[overs==-1?WL_TEST_OFF:WL_LIMITED_OFF],4);
    if(!isfinite(off_limit)||off_limit<0||!(ball_off>off_limit))return FALSE;
    boundary=(striker_off+0.22f)+off_limit;
    return isfinite(boundary)&&ball_off<boundary;
}

BOOL WL_InstallMovement(BYTE *base,BM_Log log) {
    BYTE *entry,patch[5];
    DWORD old,ignored;
    uint32_t displacement;
    const BYTE *expected=wl_reference+(WL_MOVEMENT_CALL_RVA-WL_RVA);
    if(movement_image) { say(log,"OFFSIDE MOVEMENT NOT APPLIED: already installed.");return FALSE; }
    if(!WL_Validate(base,log))return FALSE;
    if(!BM_ImageRange(base,0x2c500u,sizeof(wm_position),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       !BM_ImageRange(base,0xbad0u,sizeof(wm_backend),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       memcmp(base+0x2c500u,wm_position,sizeof(wm_position))||memcmp(base+0xbad0u,wm_backend,sizeof(wm_backend))) {
        say(log,"OFFSIDE MOVEMENT NOT APPLIED: incompatible striker-position or backend getter.");return FALSE;
    }
    entry=base+WL_MOVEMENT_CALL_RVA;
    if(!VirtualProtect(entry,5,PAGE_EXECUTE_READWRITE,&old))goto failed;
    if(memcmp(entry,expected,5)) { VirtualProtect(entry,5,old,&ignored);goto failed; }
    displacement=(uint32_t)((uintptr_t)&WL_OffsideBridge-(uintptr_t)(entry+5));
    patch[0]=0xe8;memcpy(patch+1,&displacement,4);
    wl_movement_forward=base+0x1d2b60u;movement_image=base;
    memcpy(entry,patch,5);
    if(!FlushInstructionCache(GetCurrentProcess(),entry,5)||!VirtualProtect(entry,5,old,&ignored)) {
        memcpy(entry,expected,5);FlushInstructionCache(GetCurrentProcess(),entry,5);
        VirtualProtect(entry,5,old,&ignored);movement_image=NULL;wl_movement_forward=NULL;goto failed;
    }
    say(log,"OFFSIDE MOVEMENT APPLIED: strikerOff>0 and offLimit<ballOff<strikerOff+0.22+offLimit; both hands/ends; lateral call only.");
    return TRUE;
failed:
    say(log,"OFFSIDE MOVEMENT NOT APPLIED: lateral call changed or memory protection/finalization failed; original call retained.");
    return FALSE;
}
