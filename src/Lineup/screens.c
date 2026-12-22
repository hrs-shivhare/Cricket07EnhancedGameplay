#include "../enhanced.h"
#include "screens_reference.h"
#include <stdint.h>
#include <string.h>

enum {
    IMAGE_BASE = 0x400000,
    SQUAD_SCREEN = 9,
    START_MATCH_SCREEN = 61,
    NO_TEAM = 0x44,
    GET_TEAM = 0x487af0,
    GET_CONTROLLER = 0x487e10,
    SET_BACK = 0x4db4c0,
    GET_BACKEND = 0x40bad0,
    GET_INPUT_MANAGER = 0x6e5c40,
    GET_INPUT_DEVICE = 0x6eda10,
    ENABLE_INPUT_GROUP = 0x6f59c0,
    SET_INPUT_MASK = 0x6f5970,
    NEXT_SCREEN = 0x9a442c,
    BACK_SCREEN = 0x9a4430,
    AWAY_GATE = 0x4ef02d,
    HOME_GATE = 0x4ef061,
    RESET_BACK = 0x50aff1,
    ENABLE_ON_ENTRY = 0x50abbd,
    ENABLE_ON_EXIT = 0x508bb5,
    INPUT_GROUP_MASK = 0x30,
};

#define THISCALL __attribute__((thiscall))
typedef int (__cdecl *GetTeam)(int side);
typedef int (__cdecl *GetController)(int side,int slot);
typedef void (__cdecl *SetBack)(int screen);
typedef BYTE *(__cdecl *GetBackend)(void);
typedef BYTE *(THISCALL *GetInputManager)(BYTE *backend);
typedef BYTE *(THISCALL *GetInputDevice)(BYTE *manager,unsigned slot,unsigned context);
typedef void (THISCALL *EnableGroup)(BYTE *group);
typedef void (THISCALL *SetInputMask)(BYTE *group,const uint32_t *mask);

typedef struct LineupInput {
    BYTE *editor_group;
    BYTE *menu_group;
    uint32_t editor_mask;
    uint32_t menu_mask;
} LineupInput;

static BYTE *image;
static BOOL installed;
static LineupInput lineup_input;

static BYTE *at(BYTE *base,unsigned address) {
    return base+(address-IMAGE_BASE);
}

/* Only the two squad-editor eligibility tests call this replacement.
 * The native controller accessor and its real assignments stay intact. */
static int __cdecl offer_lineup(int side,int slot) {
    GetTeam team=(GetTeam)at(image,GET_TEAM);
    unsigned home=(unsigned)team(0),away=(unsigned)team(1);
    if(home<NO_TEAM && away<NO_TEAM && home!=away) return 0;
    return ((GetController)at(image,GET_CONTROLLER))(side,slot);
}

static void __cdecl keep_lineup_back(int screen) {
    int next,previous;
    memcpy(&next,at(image,NEXT_SCREEN),sizeof(next));
    memcpy(&previous,at(image,BACK_SCREEN),sizeof(previous));
    /* The native Away editor normally resets Back to Match Conditions.
     * Preserve the Home editor as its predecessor when entered from Home. */
    if(next==START_MATCH_SCREEN && previous==SQUAD_SCREEN) screen=previous;
    ((SetBack)at(image,SET_BACK))(screen);
}

static void restore_input_masks(void) {
    if(!lineup_input.editor_group) return;
    SetInputMask set_mask=(SetInputMask)at(image,SET_INPUT_MASK);
    set_mask(lineup_input.editor_group,&lineup_input.editor_mask);
    set_mask(lineup_input.menu_group,&lineup_input.menu_mask);
    lineup_input=(LineupInput){0};
}

static uint32_t connected_device_mask(BYTE *manager) {
    uint32_t mask=0;
    GetInputDevice get_device=(GetInputDevice)at(image,GET_INPUT_DEVICE);
    /* Same eight ports, frontend context, and ready flag as controller select. */
    for(unsigned slot=1;slot<=8;++slot) {
        const BYTE *device=get_device(manager,slot,5);
        if(!device || !(device[0x257c]&2)) continue;
        uint32_t index;
        memcpy(&index,device+0x25c0,sizeof(index));
        if(index<32) mask|=UINT32_C(1)<<index;
    }
    return mask;
}

static void THISCALL enable_lineup_input(BYTE *group) {
    restore_input_masks();
    ((EnableGroup)at(image,ENABLE_INPUT_GROUP))(group);

    int next;
    memcpy(&next,at(image,NEXT_SCREEN),sizeof(next));
    if(next!=SQUAD_SCREEN && next!=START_MATCH_SCREEN) return;
    GetController controller=(GetController)at(image,GET_CONTROLLER);
    BOOL home_human=controller(0,0)!=-1 || controller(0,1)!=-1;
    BOOL away_human=controller(1,0)!=-1 || controller(1,1)!=-1;
    if(home_human && away_human) return;

    BYTE *backend=((GetBackend)at(image,GET_BACKEND))();
    if(!backend) return;
    BYTE *manager=((GetInputManager)at(image,GET_INPUT_MANAGER))(backend);
    BYTE *menu_input;
    memcpy(&menu_input,backend+0x94,sizeof(menu_input));
    if(!manager || !menu_input) return;
    uint32_t devices=connected_device_mask(manager);
    if(!devices) return;

    BYTE *menu_group=menu_input+0x48;
    if(menu_group==group) return;
    lineup_input.editor_group=group;
    lineup_input.menu_group=menu_group;
    memcpy(&lineup_input.editor_mask,group+INPUT_GROUP_MASK,sizeof(uint32_t));
    memcpy(&lineup_input.menu_mask,menu_group+INPUT_GROUP_MASK,sizeof(uint32_t));
    uint32_t editor_mask=lineup_input.editor_mask|devices;
    uint32_t menu_mask=lineup_input.menu_mask&~devices;
    SetInputMask set_mask=(SetInputMask)at(image,SET_INPUT_MASK);
    /* Keep controller events on one group. Mouse routing stays native. */
    set_mask(menu_group,&menu_mask);
    set_mask(group,&editor_mask);
}

static void THISCALL finish_lineup_input(BYTE *group) {
    restore_input_masks();
    ((EnableGroup)at(image,ENABLE_INPUT_GROUP))(group);
}

static BOOL matches(BYTE *base,unsigned address,const BYTE *expected,size_t length) {
    const BYTE *start=at(base,address);
    MEMORY_BASIC_INFORMATION info;
    if(!VirtualQuery(start,&info,sizeof(info)) || info.State!=MEM_COMMIT ||
       length>(uintptr_t)info.BaseAddress+info.RegionSize-(uintptr_t)start)
        return FALSE;
    DWORD protection=info.Protect;
    if(protection!=PAGE_EXECUTE_READ && protection!=PAGE_EXECUTE_READWRITE &&
       protection!=PAGE_EXECUTE_WRITECOPY) return FALSE;
    return memcmp(start,expected,length)==0;
}

static void write_call(BYTE *site,const void *target) {
    uint32_t relative=(uint32_t)((uintptr_t)target-(uintptr_t)(site+5));
    memcpy(site+1,&relative,sizeof(relative));
}

static BOOL install_screens(BYTE *base) {
    if(!matches(base,0x4ef020,open_lineups,sizeof(open_lineups)) ||
       !matches(base,0x508ee0,continue_lineups,sizeof(continue_lineups)) ||
       !matches(base,0x509540,back_lineups,sizeof(back_lineups)) ||
       !matches(base,RESET_BACK-2,reset_back,sizeof(reset_back)) ||
       !matches(base,GET_TEAM,get_team,sizeof(get_team)) ||
       !matches(base,GET_CONTROLLER,get_controller,sizeof(get_controller)) ||
       !matches(base,SET_BACK,set_back,sizeof(set_back)) ||
       !matches(base,0x50ab70,lineup_input_in,sizeof(lineup_input_in)) ||
       !matches(base,0x508ba0,lineup_input_out,sizeof(lineup_input_out)) ||
       !matches(base,GET_BACKEND,backend_getter,sizeof(backend_getter)) ||
       !matches(base,GET_INPUT_MANAGER,get_input_manager,sizeof(get_input_manager)) ||
       !matches(base,GET_INPUT_DEVICE,input_device,sizeof(input_device)) ||
       !matches(base,ENABLE_INPUT_GROUP,enable_input_group,sizeof(enable_input_group)) ||
       !matches(base,SET_INPUT_MASK,set_input_mask,sizeof(set_input_mask))) return FALSE;

    struct CallPatch {
        unsigned address;
        const void *target;
        BYTE original[5];
        DWORD protection;
    } patches[]={
        {.address=AWAY_GATE,.target=offer_lineup},
        {.address=HOME_GATE,.target=offer_lineup},
        {.address=RESET_BACK,.target=keep_lineup_back},
        {.address=ENABLE_ON_ENTRY,.target=enable_lineup_input},
        {.address=ENABLE_ON_EXIT,.target=finish_lineup_input},
    };
    const size_t count=sizeof(patches)/sizeof(patches[0]);
    size_t writable=0;
    for(;writable<count;++writable) {
        struct CallPatch *patch=&patches[writable];
        BYTE *site=at(base,patch->address);
        memcpy(patch->original,site,sizeof(patch->original));
        if(!VirtualProtect(site,sizeof(patch->original),PAGE_EXECUTE_READWRITE,&patch->protection)) break;
    }
    BOOL ok=FALSE;
    if(writable==count) {
        image=base;
        for(size_t i=0;i<count;++i) write_call(at(base,patches[i].address),patches[i].target);
        ok=FlushInstructionCache(GetCurrentProcess(),NULL,0);
        if(!ok) {
            for(size_t i=0;i<count;++i)
                memcpy(at(base,patches[i].address),patches[i].original,sizeof(patches[i].original));
            FlushInstructionCache(GetCurrentProcess(),NULL,0);
        }
    }
    while(writable) {
        const struct CallPatch *patch=&patches[--writable];
        DWORD ignored;
        VirtualProtect(at(base,patch->address),sizeof(patch->original),patch->protection,&ignored);
    }
    return ok;
}

void EG_InitLineupScreens(void) {
    BYTE *base=(BYTE *)GetModuleHandleW(NULL);
    installed=(uintptr_t)base==IMAGE_BASE && install_screens(base);
    EG_Log(EG_LINEUPS,"Lineup",installed?
        "APPLIED: edit both XIs. Keyboard and controllers can edit either XI when a CPU side is playing.":
        "NOT APPLIED: two-team lineup editor signatures or hook installation failed.");
}

LONG GetLineupScreensStatus(void) { return installed?1:-1; }
