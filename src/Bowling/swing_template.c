#include "swing_template.h"
#include "targets_reference.h"
#include "movement_reference.h"
#include <string.h>
#include <wchar.h>
#include <wctype.h>

static BYTE *template_image;
void *st_continue;
static const BYTE displaced[]={0x8b,0x96,0x34,0x03,0,0};
static void say(BM_Log log,const char *text) { if(log)log(text); }
BOOL ST_ReadSetting(const WCHAR *path,BM_Log log) {
    WCHAR text[128],*first,*last;BOOL enabled=TRUE;
    if(path&&*path) {
        DWORD n=BM_ReadToggle(path,L"Fixes",L"ForceCpuSwingT0",text,128);
        first=text;while(iswspace(*first))++first;
        last=first+wcslen(first);while(last>first&&iswspace(last[-1]))--last;
        if(n>=127||last-first!=1||(*first!=L'0'&&*first!=L'1'))
            say(log,"WARNING: invalid ForceCpuSwingT0; using1. Accepted values:0 or1; restart after editing.");
        else enabled=*first==L'1';
    }
    say(log,enabled?"Config: ForceCpuSwingT0=1.":"Config: ForceCpuSwingT0=0.");return enabled;
}

/* Called immediately before the sampler reads its chosen template. */
void ST_Force(BYTE *bowler) {
    uint32_t id;BYTE *backend;
    typedef BYTE *(*GetBackend)(void);
    if(!BM_Readable(bowler,0x338))return;
    memcpy(&id,bowler+0x2e8,4);
    if(id!=13&&id!=14&&id!=21&&id!=22&&id!=29&&id!=30)return;
    backend=((GetBackend)(template_image+0xbad0u))();
    if(!BM_Readable(backend,0x1b6)||!backend[0x1b5])return;
    uint32_t zero=0;memcpy(bowler+0x334,&zero,4);
}

/* ESI is the native bowler, AL retains the striker-hand lookup argument.
 * Preserve all machine state, then reproduce MOV EDX,[ESI+334] exactly. */
__attribute__((naked)) void ST_Bridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 4(%ebx)\n\tcall _ST_Force\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "movl 0x334(%esi),%edx\n\tjmp *_st_continue\n\t");
}

BOOL ST_Install(BYTE *image,BOOL enabled,BM_Log log) {
    const uint32_t site=0x16b883u;size_t size;DWORD old,ignored;
    BYTE patch[6]={0xe9,0,0,0,0,0x90};uint32_t delta;
    if(!enabled) { say(log,"SWING T0 DISABLED: native template choices retained.");return TRUE; }
    if(template_image||!BM_Validate(image,&size,log)||
       !BM_ImageRange(image,0x16b810u,sizeof(bt_sample),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       !BM_ImageRange(image,0xbad0u,sizeof(wm_backend),IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)||
       memcmp(image+0x16b810u,bt_sample,sizeof(bt_sample))||memcmp(image+0xbad0u,wm_backend,sizeof(wm_backend))||
       memcmp(image+site,displaced,sizeof(displaced))) {
        say(log,"SWING T0 NOT APPLIED: incompatible sampler/backend code or overlapping modification.");return FALSE;
    }
    (void)size;
    if(!VirtualProtect(image+site,6,PAGE_EXECUTE_READWRITE,&old))goto failed;
    if(memcmp(image+site,displaced,6)) { VirtualProtect(image+site,6,old,&ignored);goto failed; }
    delta=(uint32_t)((uintptr_t)&ST_Bridge-(uintptr_t)(image+site+5));memcpy(patch+1,&delta,4);
    template_image=image;st_continue=image+site+6;memcpy(image+site,patch,6);
    if(!FlushInstructionCache(GetCurrentProcess(),image+site,6)||!VirtualProtect(image+site,6,old,&ignored)) {
        if(VirtualProtect(image+site,6,PAGE_EXECUTE_READWRITE,&ignored)) {
            memcpy(image+site,displaced,6);FlushInstructionCache(GetCurrentProcess(),image+site,6);
            VirtualProtect(image+site,6,old,&ignored);template_image=NULL;
        } else say(log,"WARNING: swing T0 rollback could not acquire protection; restart required; static bridge retained.");
        goto failed;
    }
    say(log,"SWING T0 APPLIED: CPU inswing/outswing IDs13/14/21/22/29/30 use T0; native record selection, sampling, Accuracy and RNG draw count retained; no yorker compression.");return TRUE;
failed:
    say(log,"SWING T0 NOT APPLIED: sampler changed or memory-protection/cache finalization failed.");return FALSE;
}
