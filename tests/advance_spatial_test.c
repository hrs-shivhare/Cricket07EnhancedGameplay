#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/StrokeVariation/advance.h"
#include "../src/StrokeVariation/hook.c"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void check_zone(double timing,int expected) {
    SV_AdvanceSpatial sample;
    assert(SV_AdvanceSpatialCapture(timing,2.8,&sample));
    assert(sample.zone==expected);
}

BYTE batter[0x2dc],collision_manager[16],sweep[16],ball_state[16],impact[16];
static unsigned native_collisions;
static int reject_contact;
static int selection_calls;
static int final_timing_calls;

void SV_ResetCpuSwing(void) { assert(0); }
void SV_CpuEntryTiming(void) { assert(0); }
void SV_CpuHoldSwing(void) { assert(0); }
void SV_GenerateContact(void) { assert(0); }

int __cdecl SV_SelectAdvance(float countdown,float coordinate,int table,void *actor,float scale) {
    assert(countdown==0.25f && coordinate==-7 && table==0);
    assert(actor==batter && scale==0.875f);
    ++selection_calls;
    return 3;
}
int __cdecl SV_IsAdvanceMiss(void *actor) {
    assert(actor==batter);
    return reject_contact;
}
void __cdecl SV_SelectFinalTiming(void *actor) {
    uint32_t zone=3;
    assert(actor==batter);
    memcpy(batter+0x2d8,&zone,sizeof(zone));
    ++final_timing_calls;
}
int __cdecl SV_ApplyAdvanceFeedback(void *marker,void *band,void *label) {
    (void)marker;(void)band;(void)label;assert(0);return 0;
}
float *__cdecl SV_OverrideRow(void *xml,int index,int loft,void *actor) {
    (void)xml;(void)index;(void)loft;(void)actor;assert(0);return NULL;
}
void __cdecl SV_ApplySlogger(float *value,void *actor) { (void)value;(void)actor;assert(0); }

static int __attribute__((thiscall)) native_collision(void *manager,void *a,void *b,void *c) {
    assert(manager==collision_manager && a==sweep && b==ball_state && c==impact);
    ++native_collisions;
    return 1;
}

__attribute__((naked,noinline)) static int exercise_selection(void) {
    __asm__ volatile(
        "pushl %ebp\n\tsubl $32,%esp\n\tmovl $_batter,%ebp\n\t"
        "movl $0x3f600000,28(%esp)\n\t"
        "pushl $0\n\tpushl $0xc0e00000\n\tpushl $0x3e800000\n\t"
        "call _SV_AdvanceBridge\n\taddl $44,%esp\n\tpopl %ebp\n\tret\n\t");
}

__attribute__((naked,noinline)) static int exercise_collision(void) {
    __asm__ volatile(
        "pushl %ebp\n\tmovl $_batter,%ebp\n\tmovl $_collision_manager,%ecx\n\t"
        "pushl $_impact\n\tpushl $_ball_state\n\tpushl $_sweep\n\t"
        "call _SV_AdvanceCollisionBridge\n\tpopl %ebp\n\tret\n\t");
}

__attribute__((naked,noinline)) static int finish_final_timing(void) {
    __asm__ volatile("sete %al\n\tmovzbl %al,%eax\n\tret\n\t");
}

__attribute__((naked,noinline)) static int exercise_final_timing(void) {
    __asm__ volatile(
        "pushl %ebp\n\tpushl %ebx\n\tmovl $_batter,%ebp\n\tmovl $3,%ebx\n\t"
        "call _SV_FinalTimingBridge\n\tpopl %ebx\n\tpopl %ebp\n\tret\n\t");
}

__attribute__((naked,noinline)) static uint32_t finish_mistime(void) {
    __asm__ volatile("movl 8(%esp),%eax\n\taddl $12,%esp\n\tret\n\t");
}
__attribute__((naked,noinline)) static uint32_t exercise_mistime(void) {
    __asm__ volatile(
        "subl $12,%esp\n\tmovl $0,8(%esp)\n\tjmp _SV_MistimeBridge\n\t");
}
__attribute__((naked,noinline)) static uint32_t exercise_flat_contact(void) {
    __asm__ volatile(
        "subl $12,%esp\n\tmovl $0,8(%esp)\n\tcall _SV_ContactBridge\n\t"
        "movl 8(%esp),%eax\n\taddl $12,%esp\n\tret\n\t");
}

static void check_speed_scaled(void) {
    static const struct {
        double speed;
        int is_advance;
        double bounds[6];
    } cases[]={
        {32,0,{-7,-4.2,-1.4,1.4,4.2,7}},
        {20,0,{-8.1475,-6.3975,-4.6475,-2.8975,-1.1475,0.6025}},
        {30,0,{-7.19125,-4.56625,-1.94125,0.68375,3.30875,5.93375}},
        {40,0,{-6.235,-2.735,0.765,4.265,7.765,11.265}},
        {32,1,{-2.2,0.6,3.4,6.2,9.0,11.8}},
        {20,1,{-5.1475,-3.3975,-1.6475,0.1025,1.8525,3.6025}},
        {30,1,{-2.69125,-0.06625,2.55875,5.18375,7.80875,10.43375}},
        {44,1,{0.7475,4.5975,8.4475,12.2975,16.1475,19.9975}}
    };
    SV_AdvanceSpatial sample;
    for(size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        const double *expected=cases[i].bounds;
        for(int zone=1;zone<=5;++zone) {
            double timing=(expected[zone-1]+expected[zone])*0.5;
            assert(SV_SpeedScaledCapture(timing,cases[i].speed,14,2.8,cases[i].is_advance,&sample));
            assert(sample.zone==zone);
            for(unsigned j=0;j<6;++j) assert(fabs(sample.bounds[j]-expected[j])<1e-12);
            assert(fabs(sample.bounds[2]+sample.bounds[3]-sample.bounds[0]-sample.bounds[5])<1e-12);
        }
        assert(SV_SpeedScaledCapture(expected[0]-0.01,-cases[i].speed,14,2.8,cases[i].is_advance,&sample));
        assert(sample.zone==6);
        assert(SV_SpeedScaledCapture(expected[5]+0.01,cases[i].speed,14,2.8,cases[i].is_advance,&sample));
        assert(sample.zone==5);
    }
    assert(SV_SpeedScaledCapture(10.0082674,44,14,2.8,1,&sample) && sample.zone==3);
    const double narrow_bounds[]={3.4975,5.9725,8.4475,12.2975,14.7725,17.2475};
    assert(SV_SpeedScaledCapture(10.06,44,10,2.8,1,&sample) && sample.zone==3);
    for(unsigned i=0;i<6;++i) assert(fabs(sample.bounds[i]-narrow_bounds[i])<1e-12);
    assert(SV_SpeedScaledCapture(10.06,44,10,4.2,1,&sample) && sample.zone==3);
    assert(fabs(sample.bounds[0]-narrow_bounds[0])<1e-12);
    assert(fabs(sample.bounds[5]-narrow_bounds[5])<1e-12);
    assert(fabs((sample.bounds[2]+sample.bounds[3])*0.5-10.3725)<1e-12);
    /* Wide Ideal band on a slow delivery remains centred inside the endpoints. */
    assert(SV_SpeedScaledCapture(-3.5,20,14,7.08,0,&sample) && sample.zone==3);
    assert(fabs(sample.bounds[2]+5.985)<1e-12);
    assert(fabs(sample.bounds[3]+1.56)<1e-12);
    assert(fabs(sample.bounds[5]-0.6025)<1e-12);
    assert(!SV_SpeedScaledCapture(0.0,0.0,14,2.8,0,&sample));
    assert(!SV_SpeedScaledCapture(0.0,20,14,14,0,&sample));
}

int main(void) {
    const double expected_bounds[]={-2.8,0.0,2.8,5.6,8.4,11.2};
    SV_AdvanceSpatial sample;
    double bounds[6],timing;

    assert(SV_AdvanceSpatialCapture(4.2,2.8,&sample) && sample.zone==3);
    for(int i=0;i<6;++i) assert(fabs(sample.bounds[i]-expected_bounds[i])<1e-12);
    check_zone(sample.bounds[0],1);
    check_zone(nextafter(sample.bounds[0],-INFINITY),6);
    for(int i=1;i<=4;++i) {
        check_zone(sample.bounds[i],i);
        check_zone(nextafter(sample.bounds[i],INFINITY),i+1);
    }
    assert(SV_AdvanceSpatialResolve(&sample,3,bounds,&timing) && timing==4.2);
    assert(fabs((timing-bounds[2])/(bounds[3]-bounds[2])-0.5)<1e-12);
    double hud_width=bounds[5]-bounds[0];
    assert(fabs((bounds[5]-timing)/hud_width-0.5)<1e-12);
    assert(fabs((bounds[5]-bounds[3])/hud_width-0.4)<1e-12);
    assert(fabs((bounds[5]-bounds[2])/hud_width-0.6)<1e-12);

    /* A position sampled before release still yields a marker inside the bar. */
    assert(SV_AdvanceSpatialCapture(10.0082674,2.8,&sample) && sample.zone==5);
    assert(SV_AdvanceSpatialResolve(&sample,5,bounds,&timing) && timing==10.0082674);
    assert(SV_AdvanceSpatialCapture(12.0,2.8,&sample) && sample.zone==5);
    assert(SV_AdvanceSpatialResolve(&sample,5,bounds,&timing) && timing==11.2);

    assert(SV_AdvanceSpatialCapture(6.0,2.8,&sample) && sample.zone==4);
    assert(SV_AdvanceSpatialResolve(&sample,3,bounds,&timing) && timing==bounds[3]);
    assert(SV_AdvanceSpatialCapture(2.0,2.8,&sample) && sample.zone==2);
    assert(SV_AdvanceSpatialResolve(&sample,3,bounds,&timing) && timing==bounds[2]);
    assert(SV_AdvanceSpatialCapture(5.5,1.568,&sample) && sample.zone==4);
    assert(SV_AdvanceSpatialCapture(5.5,3.024,&sample) && sample.zone==3);
    check_zone(8.55,5);
    assert(SV_AdvanceSpatialCapture(8.55,4.0,&sample) && sample.zone==4);
    assert(sample.bounds[0]==-2.8 && sample.bounds[5]==11.2);
    assert(fabs(sample.bounds[1]-(-0.3))<1e-12 && fabs(sample.bounds[4]-8.7)<1e-12);
    assert(fabs((sample.bounds[2]+sample.bounds[3])*0.5-4.2)<1e-12);
    assert(!SV_AdvanceSpatialCapture(NAN,2.8,&sample));
    assert(!SV_AdvanceSpatialCapture(4.2,0.0,&sample));
    assert(!SV_AdvanceSpatialCapture(4.2,14.0,&sample));
    check_speed_scaled();

    assert(exercise_selection()==3 && selection_calls==1);
    sv_final_timing_resume=finish_final_timing;
    assert(exercise_final_timing()==1 && final_timing_calls==1);
    sv_mistime_resume=finish_mistime;
    assert(exercise_mistime()==0x3f800000 && exercise_flat_contact()==0x3f800000);
    sv_native_collision=native_collision;
    assert(exercise_collision()==1 && native_collisions==1);
    reject_contact=1;
    assert(exercise_collision()==0 && native_collisions==1);
    puts("PASS: spatial and speed-scaled boundaries, HUD centering, Skill width, Spin Expert, x86 bridges, and misses.");
    return 0;
}
