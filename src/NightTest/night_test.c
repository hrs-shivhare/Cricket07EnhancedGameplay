#include "night_test.h"
#include "../enhanced.h"
#include <stdint.h>
#include <string.h>
#include <wchar.h>

typedef struct ClockSite {
    unsigned address, prefix_size;
    BYTE prefix[6];
    unsigned day_minutes, night_minutes;
} ClockSite;

#include "clock_sites.h"

typedef struct Patch {
    BYTE *address;
    unsigned size;
    BYTE original[8], replacement[8];
} Patch;

typedef struct Page {
    BYTE *address;
    DWORD original_protection;
} Page;

enum {
    IMAGE_BASE=0x400000, NATIVE_NIGHT=5, UNLIMITED=-1,
    MATCH_GROUND=0x930eb0, MATCH_OVERS=0x930eb4, MATCH_WEATHER=0x930ec0,
    GET_MATCH=0x4ec220, SET_WEATHER=0x487bb0,
    INIT_MATCH=0x48aa30, INIT_FIXTURE=0x487f20,
    SAVED_WEATHER_CALL=0x4d5267, UNLIMITED_DAY_ONLY_BRANCH=0x4efc77,
    CLOCK_PATCHES=sizeof(clock_sites)/sizeof(clock_sites[0])+8,
};

typedef void (__cdecl *Initialize)(BYTE *);
typedef void (__cdecl *SetWeather)(int);
typedef BYTE *(__cdecl *GetMatch)(void);

/* System RNG keeps the extra draw independent of the game's weather and match RNG. */
BOOLEAN WINAPI SystemFunction036(PVOID random_buffer,ULONG length);

static BYTE *game_image;
static Initialize native_match,native_fixture;
static Patch night_clock[CLOCK_PATCHES];
static unsigned night_clock_count;
static BOOL night_active;
static const char pink_ball[]="misc/textures/ballpink";
static const char first_break[30]=" End Of Innings - Tea Break";
static const char second_break[28]=" End Of Innings - Dinner";

static BYTE *site(unsigned address) {
    return game_image+(address-IMAGE_BASE);
}

static uint32_t read32(const BYTE *p) {
    uint32_t value;
    memcpy(&value,p,sizeof(value));
    return value;
}

/* Ground IDs with a night stadium archive in the installed venue catalog.
   Training is omitted from the match list. */
static BOOL night_stadium(unsigned ground) {
    static const uint64_t night_variants=
        (UINT64_C(0x3ffffff)<<2) |
        (UINT64_C(1)<<30) | (UINT64_C(1)<<31) | (UINT64_C(1)<<34) |
        (UINT64_C(1)<<37) | (UINT64_C(1)<<40) | (UINT64_C(1)<<43) |
        (UINT64_C(1)<<46) | (UINT64_C(1)<<49) | (UINT64_C(1)<<50) |
        (UINT64_C(1)<<53) | (UINT64_C(1)<<54);
    return ground<64 && ((night_variants>>ground)&1u);
}

static void make_patch(Patch *patch,unsigned address,const void *original,
                       const void *replacement,unsigned size) {
    patch->address=site(address);
    patch->size=size;
    memcpy(patch->original,original,size);
    memcpy(patch->replacement,replacement,size);
}

static void add_immediate(unsigned address,uint32_t day,uint32_t night,unsigned size) {
    make_patch(&night_clock[night_clock_count++],address,&day,&night,size);
}

/* Called at initialization or a match load. Validate the complete set before
   switching any page, so the two timing schedules cannot be mixed. */
static BOOL apply(Patch *patches,unsigned count,BOOL forward) {
    Page pages[CLOCK_PATCHES];
    SYSTEM_INFO system;
    DWORD ignored;
    unsigned page_count=0,opened=0;
    GetSystemInfo(&system);
    for(unsigned i=0;i<count;++i) {
        Patch *p=&patches[i];
        const BYTE *expected=forward?p->original:p->replacement;
        uintptr_t a=(uintptr_t)p->address;
        if(memcmp(p->address,expected,p->size) ||
           a%system.dwPageSize+p->size>system.dwPageSize) return FALSE;
        BYTE *page=(BYTE *)(a-a%system.dwPageSize);
        unsigned k=0;
        while(k<page_count && pages[k].address!=page) ++k;
        if(k==page_count) pages[page_count++].address=page;
    }
    for(;opened<page_count;++opened) {
        Page *page=&pages[opened];
        if(!VirtualProtect(page->address,system.dwPageSize,PAGE_EXECUTE_READWRITE,
                          &page->original_protection)) break;
    }
    BOOL success=opened==page_count;
    if(success) {
        for(unsigned i=0;i<count;++i) {
            Patch *p=&patches[i];
            memcpy(p->address,forward?p->replacement:p->original,p->size);
        }
        if(!FlushInstructionCache(GetCurrentProcess(),NULL,0)) {
            for(unsigned i=0;i<count;++i) {
                Patch *p=&patches[i];
                memcpy(p->address,forward?p->original:p->replacement,p->size);
            }
            FlushInstructionCache(GetCurrentProcess(),NULL,0);
            success=FALSE;
        }
    }
    for(unsigned i=0;i<opened;++i) {
        if(!VirtualProtect(pages[i].address,system.dwPageSize,pages[i].original_protection,&ignored))
            EG_Log(EG_SETTINGS,"NightTests","Could not restore a code page's original protection.");
    }
    return success;
}

static BOOL set_schedule(BOOL night) {
    if(night==night_active) return TRUE;
    if(!apply(night_clock,night_clock_count,night)) {
        EG_Log(EG_SETTINGS,"NightTests","Could not switch schedules. A native instruction is incompatible.");
        return FALSE;
    }
    night_active=night;
    if(night)
        EG_Log(EG_SETTINGS,"NightTests","Night Test active. Sessions 15:00–17:00, 17:20–19:20, 20:00–22:00. Pink ball.");
    return TRUE;
}

static void __cdecl load_fixture(BYTE *fixture) {
    unsigned flags=fixture?read32(fixture+0x14):0;
    BOOL eligible=fixture && !(flags&1u) && (signed char)fixture[0xe]==UNLIMITED &&
                  night_stadium((flags>>13)&0x7fu);
    native_fixture(fixture);
    BYTE draw;
    if(eligible && (read32(fixture+0x14)&1u) && SystemFunction036(&draw,sizeof(draw)) && (draw&3u)==0)
        ((SetWeather)site(SET_WEATHER))(NATIVE_NIGHT);
}

static void __cdecl initialize_match(BYTE *match) {
    BOOL night=(int32_t)read32(site(MATCH_OVERS))==UNLIMITED &&
               read32(site(MATCH_WEATHER))==NATIVE_NIGHT && night_stadium(read32(site(MATCH_GROUND)));
    if(!set_schedule(night) && night)
        ((SetWeather)site(SET_WEATHER))(1);
    native_match(match);
}

static void __cdecl set_saved_weather(int weather) {
    const BYTE *match=((GetMatch)site(GET_MATCH))();
    int16_t overs;
    memcpy(&overs,match+0x58c4,sizeof(overs));
    BOOL night=weather==NATIVE_NIGHT && overs==UNLIMITED &&
               night_stadium(read32(site(MATCH_GROUND)));
    if(!set_schedule(night) && night) weather=1;
    ((SetWeather)site(SET_WEATHER))(weather);
}

static void jump(BYTE *instruction,const BYTE *from,const void *target,BYTE opcode) {
    uint32_t displacement=(uint32_t)((uintptr_t)target-(uintptr_t)from-5u);
    instruction[0]=opcode;
    memcpy(instruction+1,&displacement,sizeof(displacement));
}

static BYTE *trampoline(unsigned address,const BYTE *original,unsigned size) {
    BYTE *code=VirtualAlloc(NULL,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    DWORD ignored;
    if(!code) return NULL;
    memcpy(code,original,size);
    jump(code+size,code+size,site(address+size),0xe9);
    if(VirtualProtect(code,size+5,PAGE_EXECUTE_READ,&ignored) &&
       FlushInstructionCache(GetCurrentProcess(),code,size+5)) return code;
    VirtualFree(code,0,MEM_RELEASE);
    return NULL;
}

static BOOL texture_present(void) {
    static const WCHAR relative[]=L"misc\\textures\\ballpink.fsh";
    WCHAR path[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,path,MAX_PATH);
    if(!n || n>=MAX_PATH) return FALSE;
    while(n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
    if(!n || n+sizeof(relative)/sizeof(relative[0])>MAX_PATH) return FALSE;
    memcpy(path+n,relative,sizeof(relative));
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file==INVALID_HANDLE_VALUE) return FALSE;
    BYTE magic[4];
    DWORD read;
    BOOL ok=ReadFile(file,magic,sizeof(magic),&read,NULL) &&
            read==sizeof(magic) && !memcmp(magic,"SHPI",sizeof(magic));
    CloseHandle(file);
    return ok;
}

BOOL EG_InstallNightTests(BYTE *image) {
    static const BYTE match_entry[]={0x53,0x55,0x56,0x8b,0x74,0x24,0x10};
    static const BYTE fixture_entry[]={0x55,0x8b,0x6c,0x24,0x08};
    static const BYTE load_call[]={0xe8,0x44,0x29,0xfb,0xff};
    static const BYTE conditions_branch[]={0x0f,0x85,0x18,0x01,0x00,0x00};
    Patch startup[4];
    BYTE detour[8];
    game_image=image;
    if(!texture_present()) {
        EG_Log(EG_SETTINGS,"NightTests","NOT APPLIED. ballpink.fsh is missing or has an invalid FSH header.");
        return FALSE;
    }
    for(unsigned i=0;i<sizeof(clock_sites)/sizeof(clock_sites[0]);++i) {
        const ClockSite *s=&clock_sites[i];
        if(memcmp(site(s->address),s->prefix,s->prefix_size)) goto failed;
        add_immediate(s->address+s->prefix_size,s->day_minutes<<16,s->night_minutes<<16,4);
    }
    add_immediate(0x48abe0,0x1875,0x18eb,2); /* Keep Night weather in an unlimited-overs match. */
    add_immediate(0x48ac97,4,0,4);            /* Start at session one, as in the day initializer. */
    add_immediate(0x405d60,0x1b,sizeof(pink_ball)-1,1);
    add_immediate(0x405d62,0x785cd4,(uintptr_t)pink_ball,4);
    add_immediate(0x405d82,0x15,sizeof(pink_ball)-1,1);
    add_immediate(0x405d84,0x785c9c,(uintptr_t)pink_ball,4);
    add_immediate(0x4a432a,0x795b90,(uintptr_t)first_break,4);
    add_immediate(0x4a4318,0x795bb0,(uintptr_t)second_break,4);
    for(unsigned i=0;i<night_clock_count;++i) {
        Patch *p=&night_clock[i];
        if(memcmp(p->address,p->original,p->size)) goto failed;
    }

    native_match=(Initialize)trampoline(INIT_MATCH,match_entry,sizeof(match_entry));
    native_fixture=(Initialize)trampoline(INIT_FIXTURE,fixture_entry,sizeof(fixture_entry));
    if(!native_match || !native_fixture) goto failed;
    memset(detour,0x90,sizeof(detour));
    jump(detour,site(INIT_MATCH),initialize_match,0xe9);
    make_patch(&startup[0],INIT_MATCH,match_entry,detour,sizeof(match_entry));
    jump(detour,site(INIT_FIXTURE),load_fixture,0xe9);
    make_patch(&startup[1],INIT_FIXTURE,fixture_entry,detour,sizeof(fixture_entry));
    jump(detour,site(SAVED_WEATHER_CALL),set_saved_weather,0xe8);
    make_patch(&startup[2],SAVED_WEATHER_CALL,load_call,detour,sizeof(load_call));
    /* Keep the native stadium's Day/Night list even when overs are unlimited. */
    detour[5]=0x90;
    jump(detour,site(UNLIMITED_DAY_ONLY_BRANCH),site(0x4efd95),0xe9);
    make_patch(&startup[3],UNLIMITED_DAY_ONLY_BRANCH,conditions_branch,detour,sizeof(conditions_branch));
    if(!apply(startup,sizeof(startup)/sizeof(startup[0]),TRUE)) goto failed;
    EG_Log(EG_SETTINGS,"NightTests","APPLIED. Play Now Conditions and 25% night Test fixture selection.");
    return TRUE;
failed:
    if(native_match) VirtualFree((void *)native_match,0,MEM_RELEASE);
    if(native_fixture) VirtualFree((void *)native_fixture,0,MEM_RELEASE);
    EG_Log(EG_SETTINGS,"NightTests","NOT APPLIED. Native hooks or clock sites are incompatible.");
    return FALSE;
}
