#include "stamina.h"
#include "stamina_reference.h"
#include <string.h>
#include <wchar.h>
#include <wctype.h>

void *wh_native_add;
void *wh_native_between;
static WH_Context *active;
static void say(BM_Log log,const char *line) { if(log)log(line); }

BOOL WH_ReadSetting(const WCHAR *path,BM_Log log) {
    WCHAR text[128],*first,*last;
    DWORD n;
    BOOL enabled=TRUE;
    if(!path||!*path)goto done;
    n=BM_ReadToggle(path,L"Fixes",L"FixWorkhorseStamina",text,128);
    if(n>=127)goto invalid;
    first=text;while(iswspace(*first))++first;
    last=first+wcslen(first);while(last>first&&iswspace(last[-1]))--last;
    if(last-first!=1||(*first!=L'0'&&*first!=L'1'))goto invalid;
    enabled=*first==L'1';
done:
    say(log,enabled?"Config: FixWorkhorseStamina=1 (Work Horse recovery cap30; other bowlers native25).":
                    "Config: FixWorkhorseStamina=0 (native stamina recovery unchanged).");
    return enabled;
invalid:
    say(log,"WARNING: invalid FixWorkhorseStamina; using1. Accepted values:0 or1; restart after editing.");
    goto done;
}

BOOL WH_Validate(BYTE *image,BM_Log log) {
    size_t size;
    int ordinary,workhorse;
    if(!BM_Validate(image,&size,log)) {
        say(log,"WORKHORSE NOT APPLIED: incompatible base image or required layout.");return FALSE;
    }
    if(size<WH_ADD_RVA+sizeof(wh_add_reference)||
       !BM_ImageRange(image,WH_ADD_RVA,sizeof(wh_add_reference),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       !BM_ImageRange(image,WH_BETWEEN_RVA,sizeof(wh_between_reference),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       !BM_ImageRange(image,0x3f05e8u,8,IMAGE_SCN_MEM_READ)||
       memcmp(image+WH_ADD_RVA,wh_add_reference,sizeof(wh_add_reference))||
       memcmp(image+WH_BETWEEN_RVA,wh_between_reference,sizeof(wh_between_reference))) {
        say(log,"WORKHORSE NOT APPLIED: incompatible recovery functions or overlapping modification.");return FALSE;
    }
    memcpy(&ordinary,image+0x3f05e8u,4);memcpy(&workhorse,image+0x3f05ecu,4);
    if(ordinary!=25||workhorse!=30) {
        say(log,"WORKHORSE NOT APPLIED: native stamina initialization/cap constants differ from25/30.");return FALSE;
    }
    return TRUE;
}

/* cdecl tail targets. Only DWORD+80 bits18..22 are written. No floating-point
 * calculation, RNG, logging, allocation or change to stamina depletion. */
void WH_AddFixed(BYTE *player,int increment) {
    uint32_t raw,energy,next;
    memcpy(&raw,player+0x80,4);energy=(raw>>18)&31u;
    next=energy+(uint32_t)increment;
    /* Match native signed comparison/unsigned bitfield arithmetic for the
       existing helper's increment argument, with the cap changed only to30. */
    if((int32_t)next>30)next=30;
    raw=(raw&~0x7c0000u)|((next<<18)&0x7c0000u);
    memcpy(player+0x80,&raw,4);
}

void WH_BetweenFixed(BYTE *player) {
    uint32_t raw,energy;
    memcpy(&raw,player+0x80,4);energy=((raw>>18)&31u)+2u;
    if(energy>30)energy=30;
    raw=(raw&~0x7c0000u)|((energy<<18)&0x7c0000u);
    memcpy(player+0x80,&raw,4);
}

static BYTE *native_copy(const BYTE *bytes,size_t length) {
    DWORD old;
    BYTE *copy=VirtualAlloc(NULL,length,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!copy)return NULL;
    memcpy(copy,bytes,length);
    if(!VirtualProtect(copy,length,PAGE_EXECUTE_READ,&old)||
       !FlushInstructionCache(GetCurrentProcess(),copy,length)) {
        VirtualFree(copy,0,MEM_RELEASE);return NULL;
    }
    return copy;
}

static void jump(BYTE *entry,void (*target)(void)) {
    uint32_t relative=(uint32_t)((uintptr_t)target-(uintptr_t)(entry+5));
    entry[0]=0xe9;memcpy(entry+1,&relative,4);
}

BOOL WH_Install(WH_Context *context,BYTE *image,BOOL enabled,BM_Log log) {
    DWORD old,ignored;
    BOOL writable=FALSE;
    BYTE *first;
    size_t span=WH_ADD_RVA-WH_BETWEEN_RVA+WH_PATCH_SIZE;
    if(!enabled) { say(log,"WORKHORSE DISABLED: recovery functions left native.");return TRUE; }
    if(!context||active||!WH_Validate(image,log))return FALSE;
    first=image+WH_BETWEEN_RVA;
    memset(context,0,sizeof(*context));
    context->native_add=native_copy(wh_add_reference,sizeof(wh_add_reference));
    context->native_between=native_copy(wh_between_reference,sizeof(wh_between_reference));
    if(!context->native_add||!context->native_between)goto failed;
    if(!VirtualProtect(first,span,PAGE_EXECUTE_READWRITE,&old))goto failed;
    writable=TRUE;
    if(memcmp(image+WH_ADD_RVA,wh_add_reference,sizeof(wh_add_reference))||
       memcmp(image+WH_BETWEEN_RVA,wh_between_reference,sizeof(wh_between_reference))) {
        VirtualProtect(first,span,old,&ignored);writable=FALSE;goto failed;
    }
    wh_native_add=context->native_add;wh_native_between=context->native_between;
    jump(image+WH_ADD_RVA,WH_AddBridge);jump(image+WH_BETWEEN_RVA,WH_BetweenBridge);
    if(!FlushInstructionCache(GetCurrentProcess(),first,span)||
       !VirtualProtect(first,span,old,&ignored)) {
        /* The one protected interval covers both entries on the same page.
           Roll back both before freeing their native copies. */
        if(VirtualProtect(first,span,PAGE_EXECUTE_READWRITE,&ignored)) {
            memcpy(image+WH_ADD_RVA,wh_add_reference,WH_PATCH_SIZE);
            memcpy(image+WH_BETWEEN_RVA,wh_between_reference,WH_PATCH_SIZE);
            FlushInstructionCache(GetCurrentProcess(),first,span);
            VirtualProtect(first,span,old,&ignored);
        } else {
            /* Keep jump targets alive if protection cannot be reacquired. */
            context->image=image;active=context;
            say(log,"WARNING: WORKHORSE hooks retained; final memory-protection restoration failed.");return TRUE;
        }
        writable=FALSE;goto failed;
    }
    context->image=image;active=context;
    say(log,"WORKHORSE APPLIED: both recovery helpers cap Work Horse at30; non-Workhorse executes original native routines (cap25); speed/fatigue formula unchanged.");
    return TRUE;
failed:
    if(writable)VirtualProtect(first,span,old,&ignored);
    if(context->native_add)VirtualFree(context->native_add,0,MEM_RELEASE);
    if(context->native_between)VirtualFree(context->native_between,0,MEM_RELEASE);
    memset(context,0,sizeof(*context));wh_native_add=NULL;wh_native_between=NULL;
    say(log,"WORKHORSE NOT APPLIED: native-copy allocation, entry recheck or memory protection failed; native recovery retained.");
    return FALSE;
}
