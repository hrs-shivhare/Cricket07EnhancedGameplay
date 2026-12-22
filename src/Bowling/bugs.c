#include "bugs.h"
#include "bugs_reference.h"
#include "sides.h"
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include <wctype.h>

static const WCHAR *keys[BF_COUNT]={
    L"FixBowlingMeterArithmetic",L"FixCpuDeliverySelection",L"FixBowlingAccuracyScatter"
};
static const char *names[BF_COUNT]={
    "FixBowlingMeterArithmetic","FixCpuDeliverySelection","FixBowlingAccuracyScatter"
};
static BYTE *meter_image;
void *bf_sub_continue;
void *bf_scatter_continue;
static const float quarter=0.25f;
static SRWLOCK scatter_lock=SRWLOCK_INIT;
static const BYTE *scatter_bowler;
static BF_ScatterSample scatter_sample;
static void say(BM_Log log,const char *line) { if(log)log(line); }

void BF_ReadSettings(const WCHAR *path,BF_Settings *out,BM_Log log) {
    WCHAR text[128];char line[200];
    if(!out)return;
    for(unsigned i=0;i<BF_COUNT;++i) {
        BOOL valid=TRUE;out->enabled[i]=TRUE;
        if(path&&*path) {
            DWORD n=BM_ReadToggle(path,L"Fixes",keys[i],text,128);
            WCHAR *first=text,*last;
            while(iswspace(*first))++first;
            last=first+wcslen(first);while(last>first&&iswspace(last[-1]))--last;
            valid=n<127&&last-first==1&&(*first==L'0'||*first==L'1');
            if(valid)out->enabled[i]=*first==L'1';
        }
        if(!valid) {
            snprintf(line,sizeof(line),"WARNING: invalid %s; using1. Accepted values:0 or1; restart after editing.",names[i]);say(log,line);
        }
    }
}

static BOOL matches(BYTE *image,uint32_t rva,const BYTE *bytes,size_t size,BOOL code) {
    return BM_ImageRange(image,rva,size,IMAGE_SCN_MEM_READ|(code?IMAGE_SCN_MEM_EXECUTE:0))&&!memcmp(image+rva,bytes,size);
}
#define MATCH(name,code) matches(image,BF_##name##_RVA,bf_##code,sizeof(bf_##code),TRUE)
BOOL BF_Validate(BYTE *image,unsigned feature,BM_Log log) {
    size_t size;
    BOOL ok=FALSE;
    if(feature>=BF_COUNT)return FALSE;
    if(!BM_Validate(image,&size,log))goto done;
    (void)size;
    if(feature==BF_METER) {
        ok=MATCH(METER_ADD,meter_add)&&MATCH(METER_SUB,meter_sub)&&MATCH(ENCODE,encode)&&MATCH(DECODE,decode)&&
           matches(image,BF_ENCODE_TABLE_RVA,bf_encode_table,sizeof(bf_encode_table),FALSE)&&
           matches(image,BF_DECODE_TABLE_RVA,bf_decode_table,sizeof(bf_decode_table),FALSE);
    } else if(feature==BF_CPU) ok=MATCH(ORDINARY,ordinary)&&MATCH(CHARGED,charged);
    else ok=MATCH(SCATTER,scatter);
done:
    if(!ok) { char line[200];snprintf(line,sizeof(line),"BOWLING FIX NOT APPLIED: %s has incompatible code/data or an overlapping modification.",names[feature]);say(log,line); }
    return ok;
}
#undef MATCH

/* This helper runs only inside the existing subtract routine. Its original
 * string/UI/event tail remains native; all non-meter bits remain unchanged. */
void BF_SubtractFixed(BYTE *bowler,int penalty) {
    BYTE *player;uint32_t pointer,raw;int64_t value;
    memcpy(&pointer,bowler+0x2d4,4);player=(BYTE *)(uintptr_t)pointer;
    memcpy(&raw,player+0x70,4);
    unsigned packed=(raw>>18)&63u;
    value=meter_image[BF_DECODE_TABLE_RVA+2u*(packed>62u?62u:packed)];
    value-=(int64_t)penalty;if(value<0)value=0;if(value>100)value=100;
    uint32_t encoded=meter_image[BF_ENCODE_TABLE_RVA+2u*(unsigned)value];
    raw=(raw&~0xfc0000u)|((encoded<<18)&0xfc0000u);memcpy(player+0x70,&raw,4);
}

typedef struct BF_Patch { uint32_t rva;unsigned size;BYTE original[28],replacement[28]; } BF_Patch;
typedef struct BF_Page { BYTE *address;DWORD protection; } BF_Page;

/* Startup-only, independent feature transaction. Capture each distinct code
 * page's own protection, including when several patches share that page. */
static BOOL commit(BYTE *image,BF_Patch *patch,unsigned count,const char *fix,BM_Log log) {
    SYSTEM_INFO system;BF_Page pages[8];unsigned page_count=0,opened=0;DWORD ignored;
    BOOL touched=FALSE;
    GetSystemInfo(&system);
    if(!system.dwPageSize||count>4)return FALSE;
    for(unsigned i=0;i<count;++i) {
        BYTE *at=(BYTE *)((uintptr_t)(image+patch[i].rva)&~((uintptr_t)system.dwPageSize-1));
        BYTE *last=(BYTE *)((uintptr_t)(image+patch[i].rva+patch[i].size-1)&~((uintptr_t)system.dwPageSize-1));
        for(;;at+=system.dwPageSize) {
            unsigned j;for(j=0;j<page_count;++j)if(pages[j].address==at)break;
            if(j==page_count) { if(page_count==8)return FALSE;pages[page_count++].address=at; }
            if(at==last)break;
        }
    }
    for(;opened<page_count;++opened)
        if(!VirtualProtect(pages[opened].address,system.dwPageSize,PAGE_EXECUTE_READWRITE,&pages[opened].protection))goto failed;
    for(unsigned i=0;i<count;++i)if(memcmp(image+patch[i].rva,patch[i].original,patch[i].size))goto failed;
    for(unsigned i=0;i<count;++i)memcpy(image+patch[i].rva,patch[i].replacement,patch[i].size);
    touched=TRUE;
    for(unsigned i=0;i<count;++i)if(!FlushInstructionCache(GetCurrentProcess(),image+patch[i].rva,patch[i].size))goto failed;
    for(unsigned i=0;i<page_count;++i)
        if(!VirtualProtect(pages[i].address,system.dwPageSize,pages[i].protection,&ignored))goto failed;
    return TRUE;
failed:
    if(touched) {
        BOOL writable=TRUE;
        for(unsigned i=0;i<page_count;++i)
            if(!VirtualProtect(pages[i].address,system.dwPageSize,PAGE_EXECUTE_READWRITE,&ignored))writable=FALSE;
        if(writable) {
            for(unsigned i=0;i<count;++i)memcpy(image+patch[i].rva,patch[i].original,patch[i].size);
            FlushInstructionCache(GetCurrentProcess(),NULL,0);
        } else say(log,"WARNING: bowling fix rollback could not acquire write protection; restart required; static hook targets retained.");
    }
    for(unsigned i=0;i<opened;++i)VirtualProtect(pages[i].address,system.dwPageSize,pages[i].protection,&ignored);
    char line[256];
    snprintf(line,sizeof(line),"BOWLING FIX NOT APPLIED: %s. Patch installation failed.",fix);
    say(log,line);
    return FALSE;
}

static void prepare(BF_Patch *p,BYTE *image,uint32_t rva,unsigned size) {
    p->rva=rva;p->size=size;memcpy(p->original,image+rva,size);memcpy(p->replacement,p->original,size);
}
static void jump(BYTE *at,uintptr_t from,uintptr_t to) {
    uint32_t delta=(uint32_t)(to-(from+5));at[0]=0xe9;memcpy(at+1,&delta,4);
}

void BF_RecordScatter(const BYTE *bowler,float distance) {
    const BYTE *state;
    float marker_size;
    memcpy(&state,bowler+0x2f8,sizeof(state));
    memcpy(&marker_size,state+0x5c,sizeof(marker_size));
    AcquireSRWLockExclusive(&scatter_lock);
    scatter_bowler=bowler;
    scatter_sample=(BF_ScatterSample){marker_size,distance};
    ReleaseSRWLockExclusive(&scatter_lock);
}

BOOL BF_TakeScatter(const BYTE *bowler,BF_ScatterSample *out) {
    AcquireSRWLockExclusive(&scatter_lock);
    BOOL found=scatter_bowler && scatter_bowler==bowler;
    if(found) {
        *out=scatter_sample;
        scatter_bowler=NULL;
    }
    ReleaseSRWLockExclusive(&scatter_lock);
    return found;
}

BOOL BF_InstallScatterObservation(BYTE *image,BM_Log log) {
    if(!BM_Validate(image,NULL,log) ||
       !matches(image,BF_SCATTER_SAMPLE_RVA-5,bf_scatter_sample,sizeof(bf_scatter_sample),TRUE)) {
        say(log,"DELIVERY SCATTER LOG NOT APPLIED: native draw signature mismatch.");
        return FALSE;
    }
    BF_Patch patch;
    prepare(&patch,image,BF_SCATTER_SAMPLE_RVA,9);
    memset(patch.replacement,0x90,patch.size);
    jump(patch.replacement,(uintptr_t)(image+patch.rva),(uintptr_t)&BF_ScatterBridge);
    bf_scatter_continue=image+patch.rva+patch.size;
    if(!commit(image,&patch,1,"BowlingScatterLog",log)) return FALSE;
    say(log,"DELIVERY SCATTER LOG APPLIED: marker size and sampled distance.");
    return TRUE;
}

BOOL BS_InstallHooks(BYTE *image,BM_Log log) {
    static const struct {
        uint32_t rva;
        BYTE original[5];
        const void *target;
    } sites[]={
        {0x170f9au,{0xe8,0xe1,0xfa,0xff,0xff},(const void *)BS_PrepareAnimation},
        {0x17108bu,{0xe8,0x20,0xb6,0xff,0xff},(const void *)BS_FinishSelection},
        {0x70c8cu,{0xe8,0xbf,0xe6,0xff,0xff},(const void *)BS_OpenInnings},
        {0x74753u,{0xe8,0xf8,0xab,0xff,0xff},(const void *)BS_OpenInnings}
    };
    BF_Patch patch[4];
    if(!BM_Validate(image,NULL,log) || !matches(image,BF_SIDE_RVA,bf_side,sizeof(bf_side),TRUE)) goto incompatible;
    for(unsigned i=0;i<sizeof(sites)/sizeof(sites[0]);++i) {
        uint32_t rva=sites[i].rva;
        if(!matches(image,rva,sites[i].original,sizeof(sites[i].original),TRUE)) goto incompatible;
        prepare(&patch[i],image,rva,sizeof(sites[i].original));
        jump(patch[i].replacement,(uintptr_t)(image+rva),(uintptr_t)sites[i].target);
        patch[i].replacement[0]=0xe8;
    }
    return commit(image,patch,sizeof(patch)/sizeof(patch[0]),"BowlingSides",log);
incompatible:
    say(log,"BOWLING FIX NOT APPLIED: BowlingSides has incompatible code or an overlapping modification.");
    return FALSE;
}

void BF_Apply(BF_Context *context,BYTE *image,const BF_Settings *settings,BM_Log log) {
    static const char *const descriptions[BF_COUNT]={
        "meter gains/penalties decode, clamp and encode once",
        "ordinary/charged normalized weighted draws use16-bit midpoints; RNG count unchanged",
        "delivery scatter distance is drawn from one-quarter to the full marker size"
    };
    if(!context||!settings)return;
    for(unsigned feature=0;feature<BF_COUNT;++feature) {
        BF_Patch patch[4];unsigned count=0;char line[240];
        InterlockedExchange(&context->status[feature],0);
        if(!settings->enabled[feature]) {
            snprintf(line,sizeof(line),"BOWLING FIX NOT APPLIED: %s (disabled in GameplaySettings.ini).",names[feature]);say(log,line);continue;
        }
        InterlockedExchange(&context->status[feature],-1);
        if(!BF_Validate(image,feature,log))continue;
        if(feature==BF_METER) {
            prepare(&patch[0],image,0x16ebbbu,1);patch[0].replacement[0]=0x51; /* encode decoded sum */
            prepare(&patch[1],image,0x16ebd8u,2);memset(patch[1].replacement,0x90,2); /* remove packed addition */
            prepare(&patch[2],image,0x16ec6eu,8);memset(patch[2].replacement,0x90,8);
            jump(patch[2].replacement,(uintptr_t)(image+patch[2].rva),(uintptr_t)&BF_SubtractBridge);
            meter_image=image;bf_sub_continue=image+0x16ecc4u;count=3;
        } else if(feature==BF_CPU) {
            /* The native16-bit fraction k/65535 maps to the open-interval
             * midpoint(k+.5)/65536. Both unavailable zero weights and exact
             * cumulative-boundary ties are avoided without another RNG draw. */
            const uint32_t low=0x37000000u,high=0x3f7fff80u;
            const uint32_t rvas[]={BF_ORDINARY_LOWER_RVA,BF_ORDINARY_UPPER_RVA,BF_CHARGED_LOWER_RVA,BF_CHARGED_UPPER_RVA};
            for(unsigned i=0;i<4;++i) { prepare(&patch[i],image,rvas[i],4);memcpy(patch[i].replacement,(i&1)?&high:&low,4); }
            count=4;
        } else {
            /* Consume the pushed delivery-state pointer as RET 4 did, and
             * return its marker size in ST(0) for the original sampler. */
            const BYTE use_marker_size[]={0x58,0xd9,0x40,0x5c,0x90}; /* pop eax; fld [eax+0x5c]; nop */
            prepare(&patch[0],image,BF_SCATTER_CALL_RVA,sizeof(use_marker_size));
            memcpy(patch[0].replacement,use_marker_size,sizeof(use_marker_size));
            const uint32_t lower_factor=(uint32_t)(uintptr_t)&quarter;
            prepare(&patch[1],image,BF_SCATTER_LOWER_OPERAND_RVA,sizeof(lower_factor));
            memcpy(patch[1].replacement,&lower_factor,sizeof(lower_factor));
            count=2;
        }
        if(!commit(image,patch,count,names[feature],log))continue;
        InterlockedExchange(&context->status[feature],1);
        snprintf(line,sizeof(line),"BOWLING FIX APPLIED: %s; %s.",names[feature],descriptions[feature]);say(log,line);
    }
}
