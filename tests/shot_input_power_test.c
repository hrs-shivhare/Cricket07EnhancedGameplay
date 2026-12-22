#undef NDEBUG
#include "../src/StrokeVariation/variation.h"
#include "../src/StrokeVariation/routes.h"
#include "../src/StrokeVariation/hook.c"
#include <assert.h>
#include <math.h>
#include <stdio.h>

/* The game supplies these targets at runtime. */
void SV_SelectAdvance(void) {}
void SV_SelectFinalTiming(void) {}
void SV_ResetCpuSwing(void) {}
void SV_CpuEntryTiming(void) {}
void SV_CpuHoldSwing(void) {}
void SV_IsAdvanceMiss(void) {}
void SV_ApplyAdvanceFeedback(void) {}
void SV_OverrideRow(void) {}
void SV_ApplySlogger(void) {}

BYTE test_actor;
float test_position[3],test_velocity[3];
static int generator_calls;
__attribute__((used,noinline)) void __cdecl SV_GenerateContact(const BYTE *actor,const float *point,
                                                             float *velocity,int preview) {
    assert(actor==&test_actor && point==test_position && velocity==test_velocity && preview==42);
    ++generator_calls;
}

static __attribute__((naked)) void exercise_contact_bridge(void) {
    __asm__ volatile(
        "subl $0xac,%esp\n\t"
        "movl $_test_position,0xa4(%esp)\n\t"
        "pushl $42\n\tpushl $_test_velocity\n\tmovl $_test_actor,%ecx\n\t"
        "call _SV_ContactShotBridge\n\taddl $0xac,%esp\n\tret\n\t");
}

static __attribute__((naked)) uint32_t exercise_flat_contact(void) {
    __asm__ volatile(
        "subl $12,%esp\n\tmovl $0x3f8ccccd,8(%esp)\n\tcall _SV_ContactBridge\n\t"
        "movl 8(%esp),%eax\n\taddl $12,%esp\n\tret\n\t");
}

static void close_value(double observed,double expected) {
    assert(fabs(observed-expected)<1e-6);
}

static void check_human_shot_candidates(void) {
    BYTE *image=VirtualAlloc(NULL,0x400000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(image);
    uint32_t *punched=(uint32_t *)(image+0x3efccc), *glance=(uint32_t *)(image+0x3efd80);
    uint32_t *ordinary_glance=(uint32_t *)(image+0x3efd5c);
    const uint32_t punched_cpu=(uint32_t)(uintptr_t)(image+0x14df40);
    const uint32_t glance_cpu=(uint32_t)(uintptr_t)(image+0x14dfa0);
    const uint32_t ordinary_gate=(uint32_t)(uintptr_t)(image+0x14dfc0);
    punched[2]=47; punched[7]=0x7a440; punched[8]=punched_cpu;
    glance[2]=52; glance[7]=0; glance[8]=glance_cpu;
    ordinary_glance[8]=ordinary_gate;
    assert(!SV_EnableHumanShotCandidates(image));
    assert(punched[8]==punched_cpu && glance[8]==glance_cpu);

    glance[7]=0x3a480;
    DWORD previous;
    assert(VirtualProtect(punched,0x100,PAGE_READONLY,&previous));
    assert(SV_EnableHumanShotCandidates(image));
    assert(punched[8]==(uint32_t)(uintptr_t)(image+0x14df30) && glance[8]==0);
    assert(punched[7]==0x7a440 && glance[7]==0x3a480 && ordinary_glance[8]==ordinary_gate);
    assert(!strcmp(SV_RouteForResource(45,0)->section,"ON_DRIVE"));
    assert(!strcmp(SV_RouteForResource(46,0)->section,"ON_DRIVE"));
    assert(!strcmp(SV_RouteForResource(47,0)->section,"ON_DRIVE_PUNCHED"));
    assert(!SV_RouteForResource(45,1));
    assert(!SV_RouteForResource(46,1));
    assert(!SV_RouteForResource(47,1));
    assert(!strcmp(SV_RouteForResource(52,0)->section,"LEG_GLANCE"));
    assert(!SV_RouteForResource(47,1));
    assert(VirtualFree(image,0,MEM_RELEASE));
}

static void check_sweep_substitution_patch(void) {
    BYTE *image=VirtualAlloc(NULL,0x15b000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(image);
    BYTE *entry=image+0x159fd3;
    const BYTE native[]={0x85,0xdb,0x74,0x71,0x53,0xe8,0x03,0x34,0xff,0xff,
                         0x83,0xc4,0x04,0x85,0xc0,0x74,0x64};
    const BYTE cleanup[]={0x8b,0x84,0x24,0x84,0x01,0x00,0x00,0x85,0xc0};
    memcpy(entry,native,sizeof(native));
    assert(!SV_DisableSweepToHookSubstitution(image));
    assert(!memcmp(entry,native,sizeof(native)));
    memcpy(entry+0x75,cleanup,sizeof(cleanup));
    DWORD previous;
    assert(VirtualProtect(entry,0x75+sizeof(cleanup),PAGE_EXECUTE_READ,&previous));
    assert(SV_DisableSweepToHookSubstitution(image));
    assert(entry[2]==0xeb && entry+4+(int8_t)entry[3]==entry+0x75);
    assert(!memcmp(entry,native,2) && !memcmp(entry+3,native+3,sizeof(native)-3));
    assert(!memcmp(entry+0x75,cleanup,sizeof(cleanup)));
    assert(VirtualFree(image,0,MEM_RELEASE));
}

int main(void) {
    check_human_shot_candidates();
    check_sweep_substitution_patch();
    exercise_contact_bridge();
    assert(generator_calls==1);
    assert(exercise_flat_contact()==0x3f800000u);

    const SV_PowerInputs power={25,35,.8};
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,24,.1),33.1);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,32,.1),33.9);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,40,.1),34.7);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,40,0),33.9);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,40,.2),35.5);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.45,NAN,.1),33.9);
    close_value(SV_InputPower(&power,SV_ContactScore(.46),.45,40,.1),32.0);
    close_value(SV_InputPower(&power,SV_ContactScore(.86),.45,40,.1),32.0);
    close_value(SV_InputPower(&power,SV_ContactScore(.33),.45,40,.1),30.245);
    close_value(SV_InputPower(&power,SV_ContactScore(.99),.45,40,.1),30.245);
    close_value(SV_InputPower(&power,SV_ContactScore(.326),.45,40,.1),30.2);
    close_value(SV_InputPower(&power,SV_ContactScore(.994),.45,40,.1),30.2);
    close_value(SV_InputPower(&power,SV_ContactScore(0),.45,40,.1),30.2);
    close_value(SV_InputPower(&power,SV_ContactScore(1),.45,40,.1),30.2);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.30,NAN,.1),33.6);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),.60,40,.1),35.0);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),1,40,.1),35.8);
    close_value(SV_InputPower(&power,SV_ContactScore(NAN),.45,40,.1),33.8);
    /* Edge and bat-pad rows give the full interpolation weight to power_x. */
    close_value(SV_InputPower(&power,SV_ContactScore(.66),0,40,.1),33.8);
    close_value(SV_InputPower(&power,SV_ContactScore(0),0,40,.1),33.8);
    close_value(SV_InputPower(&power,SV_ContactScore(.66),0,24,.1),32.2);
    close_value(SV_InputPower(&power,SV_ContactScore(1),0,NAN,.1),33.0);

    const double bounds[]={-5,-3,-1,1,3,5};
    SV_Anchors anchors={0};
    anchors.ideal[0]=(SV_Values){20,-20,3};
    anchors.ideal[1]=(SV_Values){40,0,5};
    anchors.ideal[2]=(SV_Values){30,20,7};
    for(int i=0;i<5;++i) {
        anchors.minimum[i]=(SV_Values){10,10,10};
        anchors.maximum[i]=(SV_Values){30,20,20};
    }
    SV_Values row;
    SV_PowerInputs inputs;
    assert(SV_InterpolateZone(-.5,bounds,&anchors,2,0,.25,0,&row,&inputs));
    close_value(inputs.minimum,30);close_value(inputs.maximum,40);close_value(inputs.fraction,.5);
    close_value(row.pitch,6);close_value(row.yaw,15);
    assert(SV_InterpolateZone(.25,bounds,&anchors,2,0,.25,0,&row,&inputs));
    close_value(inputs.minimum,20);close_value(inputs.maximum,40);close_value(inputs.fraction,.75);
    close_value(row.pitch,4.5);close_value(row.yaw,-5);
    assert(SV_InterpolateZone(0,bounds,&anchors,2,0,.25,0,&row,&inputs));
    close_value(inputs.fraction,1);
    const double timings[]={-4.5,-2.5,2.5,4.5};
    const int zones[]={0,1,3,4};
    for(unsigned i=0;i<4;++i) {
        int zone=zones[i];
        assert(SV_InterpolateZone(timings[i],bounds,&anchors,zone,.6,.2,0,&row,&inputs));
        close_value(inputs.minimum,10);close_value(inputs.maximum,30);close_value(inputs.fraction,.6);
        close_value(row.pitch,16);close_value(row.yaw,12);
        assert(SV_InterpolateZone(timings[i],bounds,&anchors,zone,.6,.2,1,&row,&inputs));
        close_value(inputs.fraction,.25);close_value(row.pitch,12.5);close_value(row.yaw,12);
        int far_edge=zone+(zone>2),toward_ideal=zone+(zone<2);
        assert(SV_InterpolateZone(bounds[far_edge],bounds,&anchors,zone,.6,.2,1,&row,&inputs));
        close_value(inputs.fraction,0);close_value(row.pitch,10);close_value(row.yaw,12);
        assert(SV_InterpolateZone(bounds[toward_ideal],bounds,&anchors,zone,.6,.2,1,&row,&inputs));
        close_value(inputs.fraction,1);close_value(row.pitch,20);close_value(row.yaw,12);
    }
    assert(SV_InterpolateZone(-10,bounds,&anchors,0,.6,.2,1,&row,&inputs));
    close_value(inputs.fraction,0);
    assert(SV_InterpolateZone(10,bounds,&anchors,4,.6,.2,1,&row,&inputs));
    close_value(inputs.fraction,0);
    puts("PASS: sweep substitution patch, contact weighting, shot interpolation, and human shot routes.");
    return 0;
}
