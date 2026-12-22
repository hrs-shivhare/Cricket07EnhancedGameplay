#include "marker.h"
#include "reference.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

_Static_assert(sizeof(void *) == 4, "Cricket07 requires x86");
static BM_Context *active;
static uint32_t u32(const void *p) { uint32_t v; memcpy(&v,p,4); return v; }
static BYTE *pointer(const void *p) { return (BYTE *)(uintptr_t)u32(p); }
static void say(BM_Log log,const char *s) { if (log) log(s); }

BOOL BM_Readable(const void *p,size_t size) {
    uintptr_t at=(uintptr_t)p,end;
    if (!p || !size || size>UINTPTR_MAX-at) return FALSE;
    end=at+size;
    while (at<end) {
        MEMORY_BASIC_INFORMATION m;
        DWORD protection;
        uintptr_t next;
        if (!VirtualQuery((void *)at,&m,sizeof(m)) || m.State!=MEM_COMMIT ||
            (m.Protect&(PAGE_NOACCESS|PAGE_GUARD))) return FALSE;
        protection=m.Protect&0xffu;
        if (protection!=PAGE_READONLY && protection!=PAGE_READWRITE &&
            protection!=PAGE_WRITECOPY && protection!=PAGE_EXECUTE_READ &&
            protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY) return FALSE;
        next=(uintptr_t)m.BaseAddress+m.RegionSize;
        if (next<=at) return FALSE;
        at=next;
    }
    return TRUE;
}

static BOOL section(BYTE *base,IMAGE_NT_HEADERS32 *pe,uint32_t rva,size_t size,DWORD flags) {
    IMAGE_SECTION_HEADER *s=IMAGE_FIRST_SECTION(pe);
    uint64_t end=(uint64_t)rva+size;
    if (!size || end>pe->OptionalHeader.SizeOfImage) return FALSE;
    for (unsigned i=0;i<pe->FileHeader.NumberOfSections;++i) {
        uint64_t length=s[i].Misc.VirtualSize;
        if (length<s[i].SizeOfRawData) length=s[i].SizeOfRawData;
        if (rva>=s[i].VirtualAddress && end<=(uint64_t)s[i].VirtualAddress+length &&
            (s[i].Characteristics&flags)==flags && BM_Readable(base+rva,size)) {
            if (flags&IMAGE_SCN_MEM_EXECUTE) {
                uintptr_t at=(uintptr_t)(base+rva),limit=at+size;
                while (at<limit) {
                    MEMORY_BASIC_INFORMATION m;
                    DWORD protection;
                    if (!VirtualQuery((void *)at,&m,sizeof(m))) return FALSE;
                    protection=m.Protect&0xffu;
                    if (protection!=PAGE_EXECUTE_READ && protection!=PAGE_EXECUTE_READWRITE &&
                        protection!=PAGE_EXECUTE_WRITECOPY) return FALSE;
                    at=(uintptr_t)m.BaseAddress+m.RegionSize;
                }
            }
            return TRUE;
        }
    }
    return FALSE;
}

BOOL BM_ImageRange(BYTE *base,uint32_t rva,size_t length,DWORD flags) {
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS32 *pe=(IMAGE_NT_HEADERS32 *)(base+dos->e_lfanew);
    return section(base,pe,rva,length,flags);
}

BOOL BM_Validate(BYTE *base,size_t *size,BM_Log log) {
    IMAGE_DOS_HEADER *dos;
    IMAGE_NT_HEADERS32 *pe;
    size_t end;
    char line[240];
    if (size) *size=0;
    if (!base || !BM_Readable(base,sizeof(*dos))) goto bad;
    dos=(IMAGE_DOS_HEADER *)base;
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<(LONG)sizeof(*dos) ||
        dos->e_lfanew>0x100000 || (uintptr_t)base>UINTPTR_MAX-(size_t)dos->e_lfanew) goto bad;
    pe=(IMAGE_NT_HEADERS32 *)(base+dos->e_lfanew);
    if (!BM_Readable(pe,sizeof(*pe)) || pe->Signature!=IMAGE_NT_SIGNATURE ||
        pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
        pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        pe->OptionalHeader.ImageBase!=0x400000u ||
        pe->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32) ||
        !pe->FileHeader.NumberOfSections || pe->FileHeader.NumberOfSections>96 ||
        pe->OptionalHeader.SizeOfImage>UINTPTR_MAX-(uintptr_t)base) goto bad;
    end=(size_t)dos->e_lfanew+4+sizeof(IMAGE_FILE_HEADER)+pe->FileHeader.SizeOfOptionalHeader+
        (size_t)pe->FileHeader.NumberOfSections*sizeof(IMAGE_SECTION_HEADER);
    if (end>pe->OptionalHeader.SizeOfHeaders || pe->OptionalHeader.SizeOfHeaders>pe->OptionalHeader.SizeOfImage ||
        !BM_Readable(base,end)) goto bad;
    if (!section(base,pe,BM_MATCH_RVA,0x2120eu,IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE) ||
        !section(base,pe,BM_WORLD_RVA,4,IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE)) goto bad;
    for (unsigned i=0;i<sizeof(bm_signatures)/sizeof(bm_signatures[0]);++i) {
        const BM_Signature *s=&bm_signatures[i];
        if (!section(base,pe,s->rva,s->size,IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ)) goto bad;
        if (memcmp(base+s->rva,s->bytes,s->size)) {
            snprintf(line,sizeof(line),"NOT APPLIED: incompatible '%s' at RVA0x%08lx (modified instructions or overlapping hook).",
                     s->name,(unsigned long)s->rva);
            say(log,line); return FALSE;
        }
    }
    if (size) *size=pe->OptionalHeader.SizeOfImage;
    return TRUE;
bad:
    say(log,"NOT APPLIED: unsupported/unreadable PE32 x86 image, storage sections or required code layout.");
    return FALSE;
}

/* Return -1 for an unknown layout, 0 for no device, 1 for a human device.
 * Mirrors 5A6BF0/5A6C10 without calling game functions or writing game data. */
static int device(const BYTE *controller,unsigned offset) {
    BYTE slot=controller[offset];
    BYTE *wrapper;
    if (slot==0xff) return 0;
    if (slot>1 || !BM_Readable(controller+0x44+4*slot,4)) return -1;
    wrapper=pointer(controller+0x44+4*slot);
    if (!wrapper) return 0;
    if (!BM_Readable(wrapper,8)) return -1;
    return u32(wrapper+4)!=0;
}

BOOL BM_ShouldHide(const BM_Context *ctx,const BYTE *marker) {
    BYTE *world,*controller,*bowler,*match;
    int first,second,cpu;
    float countdown;
    if (!ctx || !ctx->image || !marker || !isfinite(ctx->lead_seconds) || ctx->lead_seconds<0 ||
        ctx->image_size<BM_MATCH_RVA+0x2120eu || !BM_Readable(marker,9) || !marker[8]) return FALSE;
    if (!BM_Readable(ctx->image+BM_WORLD_RVA,4)) return FALSE;
    world=pointer(ctx->image+BM_WORLD_RVA);
    if (!BM_Readable(world,0x273cu)) return FALSE;
    controller=pointer(world+0x2738);
    if (!BM_Readable(controller,0x7cu)) return FALSE;
    bowler=pointer(controller+0x78);
    if (!BM_Readable(bowler,0x3c5u) || marker!=bowler+BM_MARKER_OFFSET) return FALSE;
    match=ctx->image+BM_MATCH_RVA;
    if (!BM_Readable(match,0x2120eu)) return FALSE;
    cpu=u32(match+0x211f4)!=0 || match[0x2120d]==0xff;
    if (!cpu) {
        first=device(controller,5); second=device(controller,4);
        if (first<0 || second<0) return FALSE;
        cpu=!first || !second;
    }
    if (!cpu) return FALSE;
    /* The real release path sets state6 and countdown0. Replays, setup and
       subsequent marker lifetime always follow the original renderer. */
    if (u32(bowler+0x300)<2 || u32(bowler+0x300)>5) return FALSE;
    memcpy(&countdown,bowler+0x2d8,sizeof(countdown));
    return isfinite(countdown) && countdown>ctx->lead_seconds;
}

void BM_THISCALL BM_DrawHook(BYTE *marker) {
    BM_Context *ctx=active;
    if (ctx && !BM_ShouldHide(ctx,marker)) ctx->original(marker);
}

static void jump(BYTE *out,const BYTE *instruction,const void *target) {
    uint32_t displacement=(uint32_t)((uintptr_t)target-(uintptr_t)(instruction+5));
    out[0]=0xe9; memcpy(out+1,&displacement,4);
}

BOOL BM_Install(BM_Context *ctx,BYTE *base,float seconds,BM_Log log) {
    BYTE patch[BM_PATCH_SIZE],*entry,*trampoline;
    DWORD protection,ignored;
    size_t size;
    if (!ctx || active || !isfinite(seconds) || seconds<0 || seconds>10 ||
        !BM_Validate(base,&size,log)) return FALSE;
    entry=base+BM_DRAW_RVA;
    trampoline=VirtualAlloc(NULL,BM_PATCH_SIZE+5,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!trampoline) { say(log,"NOT APPLIED: trampoline allocation failed."); return FALSE; }
    memcpy(trampoline,entry,BM_PATCH_SIZE); /* whole prologue; no relative instructions */
    jump(trampoline+BM_PATCH_SIZE,trampoline+BM_PATCH_SIZE,entry+BM_PATCH_SIZE);
    if (!VirtualProtect(trampoline,BM_PATCH_SIZE+5,PAGE_EXECUTE_READ,&ignored) ||
        !FlushInstructionCache(GetCurrentProcess(),trampoline,BM_PATCH_SIZE+5)) goto free_trampoline;
    if (!VirtualProtect(entry,BM_PATCH_SIZE,PAGE_EXECUTE_READWRITE,&protection)) goto free_trampoline;
    if (memcmp(entry,bm_draw,BM_PATCH_SIZE)) {
        VirtualProtect(entry,BM_PATCH_SIZE,protection,&ignored);
        goto free_trampoline;
    }
    ctx->image=base; ctx->image_size=size; ctx->lead_seconds=seconds;
    ctx->original=(BM_Draw)trampoline; ctx->trampoline=trampoline;
    active=ctx; /* Ultimate ASI Loader initialization, before interactive play. */
    memset(patch,0x90,sizeof(patch)); jump(patch,entry,(void *)&BM_DrawHook);
    memcpy(entry,patch,sizeof(patch));
    if (!FlushInstructionCache(GetCurrentProcess(),entry,sizeof(patch)) ||
        !VirtualProtect(entry,sizeof(patch),protection,&ignored)) {
        memcpy(entry,bm_draw,BM_PATCH_SIZE);
        FlushInstructionCache(GetCurrentProcess(),entry,BM_PATCH_SIZE);
        VirtualProtect(entry,BM_PATCH_SIZE,protection,&ignored);
        active=NULL; memset(ctx,0,sizeof(*ctx));
        goto free_trampoline;
    }
    say(log,"APPLIED: drawing-only gate at RVA0x0017E9A0; game data, selection states and countdown are never written.");
    return TRUE;
free_trampoline:
    VirtualFree(trampoline,0,MEM_RELEASE);
    say(log,"NOT APPLIED: renderer signature changed or memory protection/finalization failed; original entry retained.");
    return FALSE;
}
