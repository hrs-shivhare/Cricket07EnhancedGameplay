#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/CpuVsCpu/patch.h"
#include "../src/enhanced.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void write32(BYTE *where,uintptr_t value) {
    uint32_t word=(uint32_t)value;
    memcpy(where,&word,sizeof(word));
}

static BYTE ige[C07_IGE_MODE_OFFSET+4];
static int controllers[2][2];
static int shows,continues,logs,last_screen,last_transition;

static BYTE *__cdecl get_ige(void) {return ige;}
static int __cdecl get_controller(int side,int slot) {
    assert(side>=0 && side<2 && slot>=0 && slot<2);
    return controllers[side][slot];
}
static void __cdecl show_screen(int screen,int transition) {
    ++shows;
    last_screen=screen;
    last_transition=transition;
}
static int __cdecl end_over(void) {++continues;return 0;}
void EG_Log(EG_Channel channel,const char *source,const char *message) {
    assert(channel==EG_SETTINGS && !strcmp(source,"CpuVsCpu") &&
           !strcmp(message,"Auto-continued the end-of-over summary."));
    ++logs;
}
static void jump_to(BYTE *site,const void *fn) {
    site[0]=0xe9;
    write32(site+1,(uintptr_t)fn-(uintptr_t)(site+5));
}

int main(void) {
    BYTE *image=VirtualAlloc(NULL,0x650000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    assert(image);
    BYTE gate[]={
        0x80,0x3d,0,0,0,0,0x00,0x77,0x1a,
        0x80,0x3d,0,0,0,0,0x00,0x77,0x11,
        0x80,0x66,0x35,0xfe,0x6a,0x40,0x8d,0x4e,0x58,
        0x6a,0x08,0x8d,0x41,0x0c,0x50,0xeb,0x12,
        0x80,0x4e,0x35,0x01
    };
    BYTE getter[]={0xb8,0,0,0,0,0xc3};
    const BYTE over[]={0xe8,0x0f,0x9d,0xfc,0xff,0x83,0xc4,0x08,0xe8,0xf7,0xec,0xff,0xff};
    write32(gate+2,(uintptr_t)(image+C07_COUNT_RVA));
    write32(gate+11,(uintptr_t)(image+C07_COUNT_RVA+1));
    write32(getter+1,(uintptr_t)(image+C07_FRONTEND_RVA));
    memcpy(image+C07_GATE_RVA,gate,sizeof(gate));
    memcpy(image+C07_GET_FRONTEND_RVA,getter,sizeof(getter));
    memcpy(image+C07_OVER_REQUEST_RVA,over,sizeof(over));
    jump_to(image+C07_GET_CONTROLLERS_RVA,get_controller);
    jump_to(image+C07_GET_IGE_RVA,get_ige);
    jump_to(image+C07_SHOW_SCREEN_RVA,show_screen);
    jump_to(image+C07_END_OVER_TRANS_OUT_RVA,end_over);
    void *stub;
    assert(CpuVsCpuInstall(image,&stub));

    /* Return after each native enabled-bit write, before updating its colour. */
    image[C07_GATE_RVA+22]=0xc3;
    image[C07_ENABLE_RVA+4]=0xc3;
    BYTE code[]={
        0x56,0x8b,0x74,0x24,0x08,           /* push esi; mov esi,[esp+8] */
        0xe8,0,0,0,0,                     /* call controller gate */
        0x0f,0xb6,0x46,0x35,0x5e,0xc3     /* movzx eax,[esi+35]; pop esi; ret */
    };
    BYTE *wrapper=image+0x1000;
    memcpy(wrapper,code,sizeof(code));
    write32(wrapper+6,(uintptr_t)(image+C07_GATE_RVA)-(uintptr_t)(wrapper+10));
    assert(FlushInstructionCache(GetCurrentProcess(),NULL,0));

    struct Scenario {
        WORD screen_id;
        BOOL neutral_allowed;
    } scenarios[]={
        {11,TRUE},{20,TRUE},{606,TRUE},
        {608,FALSE},{507,FALSE},{35,FALSE},{94,FALSE},{0x15e,FALSE},{0,FALSE}
    };
    BYTE screen[16]={0},button[128]={0};
    for(size_t i=0;i<sizeof(scenarios)/sizeof(scenarios[0]);++i) {
        const struct Scenario *scenario=&scenarios[i];
        memcpy(screen+4,&scenario->screen_id,sizeof(scenario->screen_id));
        write32(image+C07_FRONTEND_RVA,scenario->screen_id?(uintptr_t)screen:0);
        for(unsigned assigned=0;assigned<4;++assigned) {
            image[C07_COUNT_RVA]=(BYTE)(assigned&1);
            image[C07_COUNT_RVA+1]=(BYTE)(assigned>>1);
            for(unsigned old_flag=0;old_flag<2;++old_flag) {
                button[0x35]=(BYTE)(0xa0|old_flag);
                unsigned flags=((unsigned (__cdecl *)(void *))wrapper)(button);
                assert(flags==(0xa0u|(assigned!=0||scenario->neutral_allowed)));
                assert(image[C07_COUNT_RVA]==(assigned&1));
                assert(image[C07_COUNT_RVA+1]==(assigned>>1));
            }
        }
    }
    BYTE *over_site=image+C07_OVER_REQUEST_RVA;
    assert(over_site[0]==0xe8);
    uint32_t delta;
    memcpy(&delta,over_site+1,4);
    void (__cdecl *request)(int,int)=(void *)(uintptr_t)((uintptr_t)(over_site+5)+delta);
    const struct {int mode,screen,transition;BOOL skip;} transitions[]={
        {6,3,1,TRUE},{10,3,1,TRUE},{11,3,1,TRUE},{12,3,1,TRUE},
        {7,4,1,FALSE},{8,5,1,FALSE},{18,4,1,FALSE},{6,3,0,FALSE},
        {7,3,1,FALSE},{8,3,1,FALSE},{3,3,1,FALSE}
    };
    for(size_t i=0;i<sizeof(transitions)/sizeof(transitions[0]);++i) {
        write32(ige+C07_IGE_MODE_OFFSET,transitions[i].mode);
        for(unsigned assigned=0;assigned<16;++assigned) {
            for(unsigned slot=0;slot<4;++slot)
                controllers[slot/2][slot%2]=(assigned&(1u<<slot))?0:-1;
            BOOL skip=assigned==0 && transitions[i].skip;
            shows=continues=logs=0;
            request(transitions[i].screen,transitions[i].transition);
            assert(shows==!skip && continues==skip && logs==skip);
            if(!skip) assert(last_screen==transitions[i].screen &&
                             last_transition==transitions[i].transition);
        }
    }
    assert(VirtualFree(stub,0,MEM_RELEASE));
    assert(VirtualFree(image,0,MEM_RELEASE));
    puts("PASS: neutral controller assignment and CPU-only end-of-over dispatch. Innings and match screens keep their native path.");
    return 0;
}
