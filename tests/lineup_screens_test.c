#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/Lineup/screens.c"
#include <assert.h>
#include <stdio.h>

typedef int (__cdecl *Action)(void);
typedef void (__cdecl *ResetBack)(void);

static BYTE *fixture;
static BYTE screen[16],backend[0x200];
static BYTE home_group[0x38],away_group[0x38],menu_input[0x80];
static BYTE keyboard[0x25c4],pad[0x25c4],neutral_pad[0x25c4],non_controller[0x25c4];
static BYTE malformed_device[0x25c4];
static const uint32_t keyboard_bit=UINT32_C(1)<<2;
static const uint32_t pad_bit=UINT32_C(1)<<5;
static const uint32_t neutral_pad_bit=UINT32_C(1)<<11;
static const uint32_t other_input_bit=UINT32_C(1)<<9;
static uint32_t home_original,away_original,menu_original;
static void *current_screen=screen;
static int queued[2],queue_count;
static int selected,builds,finalized,start_requests;

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    (void)channel;(void)source;(void)message;
}

static int read_int(unsigned address) {
    int value;
    memcpy(&value,at(fixture,address),sizeof(value));
    return value;
}

static void put_int(unsigned address,int value) {
    memcpy(at(fixture,address),&value,sizeof(value));
}

static uint32_t group_mask(const BYTE *group) {
    uint32_t mask;
    memcpy(&mask,group+INPUT_GROUP_MASK,sizeof(mask));
    return mask;
}

static void __cdecl clear_queue(void) { queue_count=0; }
static void __cdecl push_team(int id) {
    assert(queue_count<2);
    queued[queue_count++]=id;
}
static int __cdecl pop_team(void) { return queue_count?queued[0]:NO_TEAM; }
static void * __cdecl get_screen(void) { return &current_screen; }
static void * __cdecl get_backend(void) { return backend; }
static BYTE *THISCALL input_manager(BYTE *self) {
    assert(self==backend);
    return backend;
}
static BYTE *THISCALL lookup_device(BYTE *manager,unsigned slot,unsigned context) {
    BYTE *devices[]={NULL,keyboard,pad,neutral_pad,non_controller,malformed_device};
    assert(manager==backend && context==5);
    return slot<sizeof(devices)/sizeof(devices[0])?devices[slot]:NULL;
}
static void THISCALL apply_mask(BYTE *group,const uint32_t *mask) {
    memcpy(group+INPUT_GROUP_MASK,mask,sizeof(*mask));
}
static void THISCALL enable_group(BYTE *group) { group[0x2c]=1; }
static void __cdecl init_editor(int team,int back,int next,int mode,int source) {
    assert(mode==0 && source==11);
    selected=team;
    put_int(NEXT_SCREEN,next);
    put_int(BACK_SCREEN,back);
}
static void __attribute__((thiscall)) build_xi(void *self,int side,int team) {
    assert(self==backend+0xe0 && side==builds && team==read_int(side?0x9303e0:0x92f8e8));
    ++builds;
}
static void __attribute__((thiscall)) request_match(void *self) {
    assert(self==backend);
    ++start_requests;
}
static void __cdecl finalize_xi(void) { ++finalized; }
static void __cdecl no_operation(void) {}

static int __cdecl go_to_screen(int id,int transition) {
    assert(transition==1);
    if(screen[4]==SQUAD_SCREEN) {
        ((EnableGroup)at(fixture,ENABLE_ON_EXIT))(home_group);
        assert(group_mask(home_group)==home_original);
        assert(group_mask(away_group)==away_original);
        assert(group_mask(menu_input+0x48)==menu_original);
    }
    screen[4]=(BYTE)id;
    if(id==SQUAD_SCREEN) {
        /* Replay the native reset call made on entry to the editor. */
        ((ResetBack)at(fixture,RESET_BACK-2))();
        BYTE *group=selected==7?home_group:away_group;
        ((EnableGroup)at(fixture,ENABLE_ON_ENTRY))(group);
        assert(group[0x2c]);
        if(home_original && away_original) {
            assert(group_mask(group)==(selected==7?home_original:away_original));
            assert(group_mask(menu_input+0x48)==menu_original);
        } else {
            assert(group_mask(group)==(keyboard_bit|pad_bit|neutral_pad_bit));
            assert(group_mask(menu_input+0x48)==other_input_bit);
        }
    }
    return 0;
}

static void redirect(unsigned address,const void *replacement) {
    BYTE *site=at(fixture,address);
    site[0]=0xe9;
    write_call(site,replacement);
}

static void relocate(unsigned address,size_t length,unsigned operand) {
    BYTE *code=at(fixture,address);
    for(size_t i=0;i+sizeof(operand)<=length;++i) {
        if(memcmp(code+i,&operand,sizeof(operand))) continue;
        put_int(address+(unsigned)i,(int)(uintptr_t)at(fixture,operand));
        return;
    }
    assert(!"Expected absolute operand was missing");
}

int main(void) {
    fixture=VirtualAlloc(NULL,0x650000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    assert(fixture);
    memcpy(at(fixture,0x4ef020),open_lineups,sizeof(open_lineups));
    memcpy(at(fixture,0x508ee0),continue_lineups,sizeof(continue_lineups));
    memcpy(at(fixture,0x509540),back_lineups,sizeof(back_lineups));
    memcpy(at(fixture,RESET_BACK-2),reset_back,sizeof(reset_back));
    memcpy(at(fixture,GET_TEAM),get_team,sizeof(get_team));
    memcpy(at(fixture,GET_CONTROLLER),get_controller,sizeof(get_controller));
    memcpy(at(fixture,SET_BACK),set_back,sizeof(set_back));
    memcpy(at(fixture,0x50ab70),lineup_input_in,sizeof(lineup_input_in));
    memcpy(at(fixture,0x508ba0),lineup_input_out,sizeof(lineup_input_out));
    memcpy(at(fixture,GET_BACKEND),backend_getter,sizeof(backend_getter));
    memcpy(at(fixture,GET_INPUT_MANAGER),get_input_manager,sizeof(get_input_manager));
    memcpy(at(fixture,GET_INPUT_DEVICE),input_device,sizeof(input_device));
    memcpy(at(fixture,ENABLE_INPUT_GROUP),enable_input_group,sizeof(enable_input_group));
    memcpy(at(fixture,SET_INPUT_MASK),set_input_mask,sizeof(set_input_mask));
    at(fixture,RESET_BACK)[5]=0xc3;
    assert(!install_screens(fixture));
    at(fixture,RESET_BACK)[5]=reset_back[7];
    assert(install_screens(fixture));
    assert(!install_screens(fixture));
    const BYTE return_after_reset[]={0x83,0xc4,0x04,0xc3};
    memcpy(at(fixture,RESET_BACK+5),return_after_reset,sizeof(return_after_reset));
    *at(fixture,ENABLE_ON_ENTRY+5)=0xc3;
    *at(fixture,ENABLE_ON_EXIT+5)=0xc3;
    relocate(GET_TEAM,sizeof(get_team),0x92f8e8);
    relocate(GET_TEAM,sizeof(get_team),0x9303e0);
    relocate(GET_CONTROLLER,sizeof(get_controller),0x930ec8);
    relocate(GET_CONTROLLER,sizeof(get_controller),0x930ecc);
    relocate(GET_CONTROLLER,sizeof(get_controller),0x930ed8);
    relocate(GET_CONTROLLER,sizeof(get_controller),0x930edc);
    relocate(SET_BACK,sizeof(set_back),BACK_SCREEN);

    redirect(0x4daa40,clear_queue);
    redirect(0x4daa60,push_team);
    redirect(0x4daac0,pop_team);
    redirect(0x487930,get_screen);
    redirect(0x40bad0,get_backend);
    redirect(GET_INPUT_MANAGER,input_manager);
    redirect(GET_INPUT_DEVICE,lookup_device);
    redirect(ENABLE_INPUT_GROUP,enable_group);
    redirect(SET_INPUT_MASK,apply_mask);
    redirect(0x4d9f50,init_editor);
    redirect(0x4180d0,build_xi);
    redirect(0x48d800,go_to_screen);
    redirect(0x4dad90,finalize_xi);
    redirect(0x4db4d0,no_operation);
    redirect(0x4db4e0,no_operation);
    redirect(0x40a8e0,request_match);
    at(fixture,0x4daa30)[0]=0xa1;
    put_int(0x4daa31,(int)(uintptr_t)at(fixture,NEXT_SCREEN));
    at(fixture,0x4daa35)[0]=0xc3;
    at(fixture,0x4daa20)[0]=0xa1;
    put_int(0x4daa21,(int)(uintptr_t)at(fixture,BACK_SCREEN));
    at(fixture,0x4daa25)[0]=0xc3;
    assert(FlushInstructionCache(GetCurrentProcess(),NULL,0));

    put_int(0x92f8e8,7);
    put_int(0x9303e0,0);
    BYTE *menu=menu_input;
    memcpy(backend+0x94,&menu,sizeof(menu));
    BYTE *devices[]={keyboard,pad,neutral_pad,non_controller,malformed_device};
    const uint32_t indices[]={2,5,11,9,32};
    for(size_t i=0;i<sizeof(devices)/sizeof(devices[0]);++i) {
        devices[i][0x257c]=(i==3)?1:2;
        memcpy(devices[i]+0x25c0,&indices[i],sizeof(indices[i]));
    }
    Action open=(Action)at(fixture,0x4ef020);
    Action next=(Action)at(fixture,0x508ee0);
    Action back=(Action)at(fixture,0x509540);
    for(int assignment=0;assignment<4;++assignment) {
        int home_controller=(assignment&1)?1:-1;
        int away_controller=(assignment&2)?2:-1;
        put_int(0x930ec8,home_controller);
        put_int(0x930ecc,-1);
        put_int(0x930ed8,away_controller);
        put_int(0x930edc,-1);
        home_original=(assignment&1)?keyboard_bit:0;
        away_original=(assignment&2)?pad_bit:0;
        menu_original=(keyboard_bit|pad_bit|neutral_pad_bit|other_input_bit) &
                      ~(home_original|away_original);
        apply_mask(home_group,&home_original);
        apply_mask(away_group,&away_original);
        apply_mask(menu_input+0x48,&menu_original);
        builds=finalized=start_requests=0;
        screen[4]=60;

        assert(open()==0 && builds==2 && queue_count==2);
        assert(screen[4]==9 && selected==7 && read_int(BACK_SCREEN)==60);
        assert(next()==0 && finalized==1 && start_requests==0);
        assert(screen[4]==9 && selected==0 && read_int(BACK_SCREEN)==9);
        assert(back()==0 && finalized==2 && start_requests==0);
        assert(screen[4]==9 && selected==7 && read_int(BACK_SCREEN)==60);
        assert(next()==0 && screen[4]==9 && selected==0);
        assert(next()==0 && screen[4]==61 && start_requests==1 && finalized==4);
        assert(read_int(0x930ec8)==home_controller && read_int(0x930ed8)==away_controller);
        assert(read_int(0x930ecc)==-1 && read_int(0x930edc)==-1);
    }
    put_int(0x9303e0,7);
    assert(offer_lineup(0,0)==1 && offer_lineup(1,1)==-1);
    put_int(NEXT_SCREEN,350);
    ((EnableGroup)at(fixture,ENABLE_ON_ENTRY))(away_group);
    assert(group_mask(away_group)==away_original && group_mask(menu_input+0x48)==menu_original);
    assert(VirtualFree(fixture,0,MEM_RELEASE));
    puts("PASS: native Home/Away navigation and isolated input routing in all four controller setups.");
    return 0;
}
