#include "patch.h"
#include "../enhanced.h"
#include <stdint.h>
#include <string.h>

_Static_assert(sizeof(void *) == 4, "Cricket 07 requires a 32-bit plugin");

static void put32(BYTE *where, uintptr_t value) {
    DWORD word = (DWORD)value;
    memcpy(where, &word, sizeof(word));
}

static void jump32(BYTE *where, const void *target) {
    where[0] = 0xE9;
    put32(where + 1, (uintptr_t)target - (uintptr_t)(where + 5));
}

static const BYTE *game_image;

static void __cdecl over_screen_request(int screen, int transition) {
    typedef const BYTE *(__cdecl *GetIge)(void);
    typedef int (__cdecl *GetController)(int side,int slot);
    typedef void (__cdecl *ShowScreen)(int screen,int transition);
    typedef int (__cdecl *EndOver)(void);
    if(screen==3 && transition==1) {
        const BYTE *ige=((GetIge)(game_image+C07_GET_IGE_RVA))();
        int mode;
        memcpy(&mode,ige+C07_IGE_MODE_OFFSET,sizeof(mode));
        /* The standard over summary and Test session breaks share this
           screen. Innings and match results have separate screen IDs. */
        if(mode==6 || (mode>=10 && mode<=12)) {
            GetController assigned=(GetController)(game_image+C07_GET_CONTROLLERS_RVA);
            if(assigned(0,0)==-1 && assigned(0,1)==-1 &&
               assigned(1,0)==-1 && assigned(1,1)==-1) {
                ((EndOver)(game_image+C07_END_OVER_TRANS_OUT_RVA))();
                EG_Log(EG_SETTINGS,"CpuVsCpu","Auto-continued the end-of-over summary.");
                return;
            }
        }
    }
    ((ShowScreen)(game_image+C07_SHOW_SCREEN_RVA))(screen,transition);
}

BOOL CpuVsCpuInstall(BYTE *image, void **stub_out) {
    /* Original controller counts, disabled-button path, and enabled-button path.
       Absolute operands are adjusted for the actual executable load address. */
    BYTE expected[] = {
        0x80,0x3D,0x0C,0xE5,0x90,0x00,0x00,0x77,0x1A,
        0x80,0x3D,0x0D,0xE5,0x90,0x00,0x00,0x77,0x11,
        0x80,0x66,0x35,0xFE,0x6A,0x40,0x8D,0x4E,0x58,
        0x6A,0x08,0x8D,0x41,0x0C,0x50,0xEB,0x12,
        0x80,0x4E,0x35,0x01
    };
    BYTE getter[] = {0xB8,0,0,0,0,0xC3};
    /* Preserve EAX/EFLAGS. Exhibition, tournament, and match reassignment
       skip the count test. Other screens replay the displaced comparison.
       This executable stub calls no C code and needs no stack-alignment fix. */
    BYTE code[] = {
        0x9C,                         /* pushfd */
        0x50,                         /* push eax */
        0xA1,0,0,0,0,                /* mov eax,[frontend.screen] */
        0x85,0xC0,                   /* test eax,eax */
        0x74,0x1D,                   /* jz normal */
        0x66,0x83,0x78,0x04,0x0B,    /* cmp word [eax+4],0x0B */
        0x74,0x0F,                   /* je enable */
        0x66,0x83,0x78,0x04,0x14,    /* cmp word [eax+4],0x14 */
        0x74,0x08,                   /* je enable */
        0x66,0x81,0x78,0x04,(BYTE)C07_MATCH_REASSIGN_SCREEN,
                             (BYTE)(C07_MATCH_REASSIGN_SCREEN>>8),
                                     /* cmp word [eax+4],606 */
        0x75,0x07,                   /* jne normal */
        0x58,0x9D,                   /* pop eax; popfd */
        0xE9,0,0,0,0,                /* jmp original enable path */
        0x58,0x9D,                   /* normal: pop eax; popfd */
        0x80,0x3D,0,0,0,0,0x00,     /* cmp byte [home count],0 */
        0xE9,0,0,0,0                 /* jmp original JA */
    };
    const BYTE over_expected[]={0xe8,0x0f,0x9d,0xfc,0xff,0x83,0xc4,0x08,0xe8,0xf7,0xec,0xff,0xff};
    BYTE detour[C07_HOOK_LENGTH],over_call[5]={0xe8};
    BYTE *site = image + C07_GATE_RVA;
    BYTE *over_site=image+C07_OVER_REQUEST_RVA;
    BYTE *stub;
    DWORD previous,over_previous,ignored;
    *stub_out = NULL;
    put32(expected + 2, (uintptr_t)(image + C07_COUNT_RVA));
    put32(expected + 11, (uintptr_t)(image + C07_COUNT_RVA + 1));
    put32(getter + 1, (uintptr_t)(image + C07_FRONTEND_RVA));
    if (memcmp(site, expected, sizeof(expected)) != 0 ||
        memcmp(image + C07_GET_FRONTEND_RVA, getter, sizeof(getter)) != 0 ||
        memcmp(over_site,over_expected,sizeof(over_expected))!=0)
        return FALSE;

    stub = VirtualAlloc(NULL, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!stub) return FALSE;
    memcpy(stub, code, sizeof(code));
    put32(stub + 3, (uintptr_t)(image + C07_FRONTEND_RVA));
    jump32(stub + 35, image + C07_ENABLE_RVA);
    put32(stub + 44, (uintptr_t)(image + C07_COUNT_RVA));
    jump32(stub + 49, site + C07_HOOK_LENGTH);
    if (!VirtualProtect(stub, sizeof(code), PAGE_EXECUTE_READ, &previous) ||
        !FlushInstructionCache(GetCurrentProcess(), stub, sizeof(code))) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return FALSE;
    }
    /* This jump is assembled on the stack but executes at site. */
    detour[0] = 0xE9;
    put32(detour + 1, (uintptr_t)stub - (uintptr_t)(site + 5));
    detour[5] = detour[6] = 0x90;
    if (!VirtualProtect(site, sizeof(detour), PAGE_EXECUTE_READWRITE, &previous)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return FALSE;
    }
    if(!VirtualProtect(over_site,sizeof(over_call),PAGE_EXECUTE_READWRITE,&over_previous)) {
        VirtualProtect(site,sizeof(detour),previous,&ignored);
        VirtualFree(stub,0,MEM_RELEASE);
        return FALSE;
    }
    put32(over_call+1,(uintptr_t)&over_screen_request-(uintptr_t)(over_site+5));
    game_image=image;
    memcpy(site, detour, sizeof(detour));
    memcpy(over_site,over_call,sizeof(over_call));
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(detour));
    FlushInstructionCache(GetCurrentProcess(),over_site,sizeof(over_call));
    VirtualProtect(over_site,sizeof(over_call),over_previous,&ignored);
    VirtualProtect(site, sizeof(detour), previous, &ignored);
    *stub_out = stub;
    return TRUE;
}
