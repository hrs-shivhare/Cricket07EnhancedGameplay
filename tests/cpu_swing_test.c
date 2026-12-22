#undef NDEBUG
#include "../src/StrokeVariation/plugin.c"
#include "../src/StrokeVariation/hook.c"
#include <assert.h>

static BYTE actor[0xcc0],backend[0x1c3],delivery[0x10],actors[0x7c],bowler[0x2f0];
static BYTE manager[0xbc];
static BYTE active_delivery[0xd0],effort_data[12],ordinary[36],advance[36];
static double test_speed=24.0;
static char last_timing_log[640];
HMODULE EG_Module;
BOOL EG_SpeedScaledTiming=TRUE, EG_TimeMistimedPower;
BOOL EG_UseContactForMistimedPower;
double EG_SloggerPowerFactor(void) { return 1.0; }
double EG_InputPowerContactWeight(void) { return 0.3; }
double EG_InputPowerBallSpeedFactor(void) { return 0.1; }

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    assert(channel==EG_STROKE && !strcmp(source,"StrokeVariation"));
    snprintf(last_timing_log,sizeof(last_timing_log),"%s",message);
}

BOOL SW_SelectedReleaseSpeed(const BYTE *selected,double *out) {
    assert(selected==bowler);
    *out=test_speed;
    return TRUE;
}
BOOL SW_ActualReleaseSpeed(double *out) { *out=test_speed;return TRUE; }
BOOL EG_ReadBatTimingWidths(int table,int advance,double shot_scale,double *window,double *ideal) {
    assert(table==(backend[0x1b4]!=0));
    *window=table?14.0:12.0;
    *ideal=(table?4.2f:advance?6.0:4.2f)*shot_scale;
    return TRUE;
}

static long double THISCALL planned_speed(void *selected,float effort) {
    assert(selected==bowler && effort==0.5f);
    return test_speed;
}

static void put32(BYTE *dest,uint32_t value) { memcpy(dest,&value,sizeof(value)); }
static void put_float(BYTE *dest,float value) { memcpy(dest,&value,sizeof(value)); }
static void put_pointer(BYTE *dest,const void *p) { put32(dest,(uint32_t)(uintptr_t)p); }

static void redirect(uint32_t va,const void *pointer,BYTE tail) {
    BYTE *code=address(va);
    code[0]=0xb8;
    put_pointer(code+1,pointer);
    code[5]=tail;
    code[6]=0xe0; /* JMP EAX when redirecting to the planned speed function. */
}

__attribute__((naked)) static void finish_resume(void) { __asm__ volatile("ret"); }
__attribute__((naked)) static void finish_wait(void) { __asm__ volatile("movl $1,%eax\n\tret"); }
__attribute__((naked)) static void finish_commit(void) { __asm__ volatile("xorl %eax,%eax\n\tret"); }

__attribute__((naked,noinline)) static void reset_bridge(void) {
    __asm__ volatile("pushl %esi\n\tmovl $_actor,%esi\n\tcall _SV_CpuResetBridge\n\tpopl %esi\n\tret");
}

__attribute__((naked,noinline)) static int entry_bridge(int native_class __attribute__((unused))) {
    __asm__ volatile("pushl %ebp\n\tmovl 8(%esp),%eax\n\tmovl $_actor,%ebp\n\t"
                     "call _SV_CpuEntryBridge\n\tpopl %ebp\n\tret");
}

__attribute__((naked,noinline)) static int commit_bridge(void) {
    __asm__ volatile("pushl %ebp\n\tmovl $_actor,%ebp\n\tcall _SV_CpuCommitBridge\n\tpopl %ebp\n\tret");
}

static void reset_delivery(int zone,int wants_advance) {
    reset_bridge();
    put32(actor+0xc70,0);
    put32(actor+0x2d4,zone);
    actor[0x2dc]=wants_advance?0x10:0;
    put32(delivery+0xc,2);
}

static int at_z(float z,int native_class) {
    put_float(actor+0x33c,z);
    const int classified=entry_bridge(native_class);
    assert((int)read32(actor+0x2d8)==classified);
    return classified;
}

static double target_z(int zone,int is_advance) {
    SV_AdvanceSpatial sample;
    assert(SV_SpeedScaledCapture(0.0,test_speed,14.0,4.2f,is_advance,&sample));
    assert(cpu_swing.fraction>0.0 && cpu_swing.fraction<1.0);
    return SV_CpuTargetZ(&sample,zone,cpu_swing.fraction);
}

static void check_contact_power(void) {
    const SV_PowerInputs power={20,30,.4};
    const char *source;
    const LONG seed=74839;
    for(int zone=0;zone<5;++zone) {
        for(int use_contact=0;use_contact<=1;++use_contact) {
            EG_UseContactForMistimedPower=use_contact;
            contact_random_state=seed;
            double weight=.3;
            double score=power_contact_score(zone,.66,&weight,&source);
            if(zone==2 || use_contact) {
                assert(!strcmp(source,"contact_parameter") && score==1.0 && contact_random_state==seed);
            } else {
                volatile LONG expected=seed;
                assert(!strcmp(source,"random") && score==random_unit(&expected) && contact_random_state==expected);
                contact_random_state=seed;
                assert(power_contact_score(zone,NAN,&weight,&source)==score);
            }
            assert(weight==.3);
            double expected_power=20.0+10.0*(.7*.4+.3*score);
            assert(fabs(SV_InputPower(&power,score,weight,NAN,0)-expected_power)<1e-12);
        }
        contact_random_state=seed;
        double weight=0;
        assert(power_contact_score(zone,.66,&weight,&source)==0.0 &&
               !strcmp(source,"disabled") && contact_random_state==seed);
        assert(SV_InputPower(&power,0,weight,NAN,0)==24);
    }
    double weight=.3;
    assert(power_contact_score(2,NAN,&weight,&source)==0.0 &&
           weight==0.0 && !strcmp(source,"unavailable"));
    puts("PASS: mistimed contact switch, independent draw, unchanged Ideal score, and zero-weight contacts.");
}

static void check_timing_preview(void) {
    for(int table=0;table<2;++table) {
        backend[0x1b4]=(BYTE)table;
        for(int full=10;full<=14;full+=4) {
            float half=full*.5f,mid=(full+2.52f)*.25f;
            const SV_NativeZone preview[]={
                {6,-1000,-half},{1,-half,-mid},{2,-mid,-1.26f},{3,-1.26f,1.26f},
                {4,1.26f,mid},{5,mid,half},{0,half,1000}
            };
            memcpy(address(0x9c6d48+table*0x54),preview,sizeof(preview));
            for(int end=-1;end<=1;end+=2) {
                backend[0x1c2]=(BYTE)end;
                if(end==1) {
                    SV_NativeZone mirrored[7];
                    for(int i=0;i<7;++i) mirrored[i]=(SV_NativeZone){preview[i].id,-preview[i].high,-preview[i].low};
                    memcpy(address(0x9c6d48+table*0x54),mirrored,sizeof(mirrored));
                }
                struct { float field[8]; } marker={{0}},band={{0}};
                BYTE label[128]={0};
                marker.field[2]=17.0f;
                band.field[2]=(float)((full-2.52)*.5*100/14+25);
                band.field[4]=(float)(2.52*100/14);
                assert(!SV_ApplyAdvanceFeedback(&marker,&band,label));
                assert(fabs(band.field[4]-2.52*100/full)<.00001);
                assert(fabs(band.field[2]+.5*band.field[4]-75.0)<.00001);
                assert(marker.field[2]==17.0f && label[0x7c]==0);

                AdvanceSaved saved={0};
                assert(SV_SpeedScaledCapture(0.0,32.0,full,2.52,0,&saved.spatial));
                saved.speed_scaled=1;
                put_pointer(actor+0xc70,ordinary);
                put_pointer(actor+0x2b4,backend);
                put32(actor+0x2d8,3);
                save_timing(actor,ordinary,table,0,&saved,"HUD fixture");
                double point,low,high;
                int cls;
                assert(SV_GetAdvanceFeedback(&point,&low,&high,&cls));
                assert(cls==3 && point==.5 && fabs((low+high)*.5-.5)<1e-12);
                assert(fabs(100.0*(high-low)-band.field[4])<.00001);
                clear_timing();
                put32(actor+0xc70,0);
            }
        }
    }
    backend[0x1b4]=0;
    backend[0x1c2]=(BYTE)-1;
    puts("PASS: centred HUD preview at 10 m and 14 m, for both ends and timing tables.");
}

int main(void) {
    check_contact_power();
    image_base=VirtualAlloc(NULL,0x640000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    assert(image_base);
    redirect(0x40bad0,backend,0xc3);
    redirect(0x595360,delivery,0xc3);
    redirect(0x5a4ac0,actors,0xc3);
    redirect(0x56c1b0,planned_speed,0xff);
    redirect(0x55e290,manager,0xc3);
    assert(FlushInstructionCache(GetCurrentProcess(),image_base,0x640000));
    put_pointer(manager+0xb8,actor);
    check_timing_preview();
    put_pointer(actors+0x78,bowler);
    put_pointer(bowler+0x2d4,active_delivery);
    put_pointer(bowler+0x2ec,effort_data);
    put_float(bowler+0x2e4,0.5f);
    put_pointer(actor+0x2b4,backend);
    put32(advance+0x1c,0x800);
    backend[0x1c2]=(BYTE)-1;
    sv_cpu_reset_resume=finish_resume;
    sv_cpu_entry_resume=finish_resume;
    sv_cpu_commit_resume=finish_commit;
    sv_cpu_wait=finish_wait;
    const SV_NativeZone normal[]={
        {6,-1000,-7},{1,-7,-4.55f},{2,-4.55f,-2.1f},{3,-2.1f,2.1f},
        {4,2.1f,4.55f},{5,4.55f,7},{0,7,1000}
    };
    memcpy(address(0x9c6d9c),normal,sizeof(normal));

    reset_delivery(3,0);
    assert(at_z(2.0f,3)==5 && !cpu_swing.actor);
    put32(delivery+0xc,1);
    put_float(bowler+0x2d8,0.9f);
    assert(at_z(-2.5f,5)==3);
    put_pointer(actor+0xc70,ordinary);
    SV_SelectFinalTiming(actor);
    AdvanceSaved human;
    assert(load_timing(actor,&human) && human.spatial.zone==3 &&
           strstr(last_timing_log,"source=planned"));
    double hud_marker,ideal_low,ideal_high;
    int hud_class;
    assert(SV_GetAdvanceFeedback(&hud_marker,&ideal_low,&ideal_high,&hud_class));
    assert(hud_class==3 && hud_marker>=ideal_low && hud_marker<=ideal_high);
    assert(fabs((ideal_low+ideal_high)*.5-.5)<1e-12);
    assert(strstr(last_timing_log,"mode=speed_scaled") &&
           strstr(last_timing_log,"input_window=12") && strstr(last_timing_log,"bounds=["));
    assert(fabs(human.spatial.bounds[5]-human.spatial.bounds[0]-9.0)<1e-12);
    put_pointer(actor+0xc70,advance);
    (void)SV_SelectAdvance(0.9f,-2.5f,0,actor,0.9f);
    assert(load_timing(actor,&human) && human.is_advance);
    assert(fabs(human.spatial.bounds[5]-human.spatial.bounds[0]-9.0)<1e-12);
    assert(fabs(human.spatial.bounds[3]-human.spatial.bounds[2]-4.05)<1e-6);
    reset_delivery(3,0);
    backend[0x1b4]=1;
    cpu_timing_random_state=74939;
    random_state=123;
    assert(at_z(2.0f,3)==7); /* Native Ideal is too early at 24 m/s. */
    const double first_fraction=cpu_swing.fraction;
    const double first_target=target_z(3,0);
    assert(at_z((float)(first_target+0.02),3)==7);
    assert(cpu_swing.fraction==first_fraction);
    assert(at_z((float)(first_target-0.02),3)==3);
    put_pointer(actor+0xc70,ordinary);
    assert(!commit_bridge());
    AdvanceSaved saved;
    assert(load_timing(actor,&saved) && saved.cpu_aim && saved.spatial.zone==3 && !saved.is_advance);
    assert(strstr(last_timing_log,"cpu_target_fraction=") && strstr(last_timing_log,"sampled_class=3"));
    assert(random_state==123);

    /* An advance request that resolves to an ordinary descriptor waits
       for the ordinary crossing without a second native selection. */
    reset_delivery(3,1);
    assert(at_z(10,5)==7 && cpu_swing.fraction!=first_fraction);
    const double advance_target=target_z(3,1), ordinary_target=target_z(3,0);
    assert(fabs(advance_target-ordinary_target-0.15*test_speed)<1e-12);
    assert(at_z((float)(advance_target-0.02),4)==3);
    put_pointer(actor+0xc70,ordinary);
    assert(commit_bridge());
    assert(at_z((float)(ordinary_target-0.02),3)==7);
    assert(!commit_bridge());
    assert(load_timing(actor,&saved) && !saved.is_advance && saved.spatial.zone==3);

    /* The shifted window applies before release, using Z independently of countdown. */
    reset_delivery(4,1);
    put32(delivery+0xc,1);
    put_float(bowler+0x2d8,0.6f);
    assert(at_z(10,5)==7);
    float z=(float)(target_z(4,1)-0.02);
    assert(at_z(z,3)==4);
    put_pointer(actor+0xc70,advance);
    assert(!commit_bridge());
    assert(load_timing(actor,&saved) && saved.is_advance && saved.spatial.zone==4);
    assert(SV_SelectAdvance(0.6f,z,1,actor,1.0f)==4);
    put32(actor+0x2d8,4); /* Native writes the CPU's target class. */
    SV_SelectFinalTiming(actor);
    assert(load_timing(actor,&saved) && saved.spatial.zone==4 && strstr(last_timing_log,"source=planned"));

    /* The opposite end, a slow ball and a skipped frame preserve every
       native target class, with the position clipped only for interpolation. */
    SV_NativeZone mirrored[7];
    for(unsigned i=0;i<7;++i) mirrored[i]=(SV_NativeZone){normal[i].id,-normal[i].high,-normal[i].low};
    memcpy(address(0x9c6d9c),mirrored,sizeof(mirrored));
    backend[0x1c2]=1;
    test_speed=20.0;
    for(int zone=1;zone<=5;++zone) {
        reset_delivery(zone,0);
        assert(at_z(-10,0)==7);
        assert(at_z(8.5f,6)==zone);
        put_pointer(actor+0xc70,ordinary);
        assert(!commit_bridge());
        assert(load_timing(actor,&saved) && saved.spatial.zone==zone);
        double bounds[6],timing;
        assert(resolve_timing(&saved,zone,bounds,&timing) && timing==bounds[zone-1]);
    }
    assert(VirtualFree(image_base,0,MEM_RELEASE));
    puts("PASS: CPU waits for a stable random Z, preserves native target classes, and resolves ordinary and advance descriptors at both ends.");
    return 0;
}
