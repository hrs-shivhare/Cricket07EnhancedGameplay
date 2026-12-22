#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/Sliders/plugin.c"
HMODULE EG_Module;
BOOL EG_SpeedScaledTiming=TRUE;
static BOOL test_delivery_live;
static unsigned test_bounces;
BOOL SW_LiveDeliveryBounces(unsigned *bounces) {
    if(!test_delivery_live) return FALSE;
    *bounces=test_bounces;
    return TRUE;
}
static char shot_log[384];
static unsigned shot_logs, delivery_changes, field_changes;
void EG_Log(EG_Channel channel,const char *source,const char *message) {
    if(channel==EG_STROKE && !strcmp(source,"Sliders")) {
        snprintf(shot_log,sizeof(shot_log),"%s",message);
        ++shot_logs;
    }
    if(channel==EG_SLIDERS && strstr(message," before=") && strstr(message," after=")) {
        if(!strncmp(message,"delivery=",9)) ++delivery_changes;
        if(!strncmp(message,"field_condition=",16)) ++field_changes;
    }
}
#include <assert.h>
static void put32(void *p,uint32_t v){memcpy(p,&v,4);}
static void putf(void *p,float v){memcpy(p,&v,4);}
static void puts16(void *p,int16_t v){memcpy(p,&v,2);}
static float getf(void *p){float v;memcpy(&v,p,4);return v;}
static int get16(void *p){int16_t v;memcpy(&v,p,2);return v;}
static void close_value(double a,double b){assert(fabs(a-b)<.00001);}
BYTE bridge_actor[0xcc0];
float bridge_position[3], bridge_velocity[3];
int bridge_advance;
void *bridge_table;
static float actual_ideal;
static void __cdecl take_window(void *table,float centre,float width,float ideal) {
    assert(table==bridge_table && centre==0.0f && width==14.0f);
    actual_ideal=ideal;
}
__attribute__((naked)) static void exercise_timing_bridge(void) {
    __asm__ volatile(
        "subl $32,%esp\n\tmovl _bridge_advance,%eax\n\tmovl %eax,28(%esp)\n\t"
        "pushl $0x40800000\n\tpushl $0x41600000\n\tpushl $0\n\tpushl _bridge_table\n\t"
        "call _timing_bridge\n\taddl $48,%esp\n\tret\n\t");
}
__attribute__((naked)) static void exercise_bridge(void) {
    __asm__ volatile("pushl %esi\n\t"
                     "movl $_bridge_actor,%esi\n\t"
                     "pushl $_bridge_velocity\n\t"
                     "pushl $_bridge_position\n\t"
                     "call _velocity_bridge\n\t"
                     "addl $8,%esp\n\t"
                     "popl %esi\n\t"
                     "ret\n\t");
}
int main(void){
 base=VirtualAlloc(NULL,6606446,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);assert(base);

 assert(GetFullPathNameW(L"plugins/Cricket07EnhancedGameplay/config/GameplaySliders.ini",MAX_PATH,config_path,NULL));assert(load());
 assert(sliders[BallMarkerDisplayTime]==50.0 && sliders[FullTossPowerBoost]==55.0);
 assert(sliders[SloggerPowerBoost]==55.0);
 assert(sliders[InputPowerContactInfluence]==45.0);
 assert(sliders[InputPowerBallSpeedInfluence]==50.0);
 float lead;
 assert(!EG_BallMarkerLead(&lead));
 config_loaded=TRUE;
 double side_chance;
 const double side_defaults[]={50,50,100,100,0,0};
 for(int group=0;group<BS_CHANCE_COUNT;++group) {
     assert(EG_BowlingSideChance((BowlingSideChance)group,&side_chance));
     close_value(side_chance,side_defaults[group]);
 }
 assert(!EG_BowlingSideChance(BS_CHANCE_COUNT,&side_chance));
 assert(EG_BallMarkerLead(&lead) && lead==1.0f);
 close_value(EG_SloggerPowerFactor(),1.025);
 close_value(EG_InputPowerContactWeight(),0.45);
 close_value(EG_InputPowerBallSpeedFactor(),0.1);
 for(int i=0;i<SLIDER_COUNT;++i)sliders[i]=50;
 sliders[ShotTimingDifficulty]=0;sliders[AdvanceShotTimingDifficulty]=100;
 native_window_builder=take_window;
 bridge_table=at(0x9c6d48);
 exercise_timing_bridge();close_value(actual_ideal,2.0);
 double full,ideal;
 assert(EG_ReadBatTimingWidths(0,0,1.0,&full,&ideal));close_value(full,14);close_value(ideal,2);
 assert(EG_ReadBatTimingWidths(0,1,.9,&full,&ideal));close_value(full,14);close_value(ideal,5.4);
 assert(!EG_ReadBatTimingWidths(1,0,1.0,&full,&ideal));
 bridge_table=at(0x9c6d9c);
 bridge_advance=1;exercise_timing_bridge();close_value(actual_ideal,6.0);
 assert(EG_ReadBatTimingWidths(1,1,1.0,&full,&ideal));close_value(full,14);close_value(ideal,6);
 float wide_ideal=10.f;
 timing_width(&wide_ideal,14.0f,1,bridge_table);close_value(wide_ideal,13.986);
 assert(EG_ReadBatTimingWidths(1,1,1.0,&full,&ideal));close_value(full,14);close_value(ideal,13.986);
 assert(EG_ReadBatTimingWidths(0,0,1.0,&full,&ideal));close_value(full,14);close_value(ideal,2);
 sliders[ShotTimingDifficulty]=sliders[AdvanceShotTimingDifficulty]=50;
 BYTE *difficulty=at(0x9c6e40);
 for(unsigned i=0;i<20;++i) {
     BYTE *record=difficulty+i*0xf8;
     putf(record+0x30,14);putf(record+0x38,.15f);putf(record+0x3c,.2f);
 }
 sliders[MaxPositionAdjustment]=100;sliders[MaxTrajectoryAdjustment]=0;
 difficulty_limits(difficulty);
 for(unsigned i=0;i<20;++i) {
     BYTE *record=difficulty+i*0xf8;
     close_value(getf(record+0x38),.35);close_value(getf(record+0x3c),0);
 }
 sliders[MaxPositionAdjustment]=sliders[MaxTrajectoryAdjustment]=50;
 const char *names[]={"NONE","OFFSPIN_OFFBREAK","OFFSPIN_ARM","OFFSPIN_DOOSRA","OFFSPIN_TEESRA","OFFSPIN_FULLFLIGHT","LEGSPIN_LEGBREAK","LEGSPIN_GOOGLY","LEGSPIN_TOPSPINNER","LEGSPIN_FLIPPER","LEGSPIN_ZOOTER","LEGSPIN_FULLFLIGHT","MEDIUM_NORMAL","MEDIUM_OUTSWING","MEDIUM_INSWING","MEDIUM_LEGCUTTER","MEDIUM_OFFCUTTER","MEDIUM_BOUNCER","MEDIUM_YORKER","MEDIUM_SLOWER","FAST_NORMAL","FAST_OUTSWING","FAST_INSWING","FAST_LEGCUTTER","FAST_OFFCUTTER","FAST_BOUNCER","FAST_YORKER","FAST_REVERSE","MFAST_NORMAL","MFAST_OUTSWING","MFAST_INSWING","MFAST_LEGCUTTER","MFAST_OFFCUTTER","MFAST_BOUNCER","MFAST_YORKER","MFAST_SLOWER"};
 for(unsigned i=0;i<36;++i)put32(at(0x7f0ab8)+4*i,(uint32_t)(uintptr_t)names[i]);
 BYTE table[16]={0},rows[210*40],before[sizeof(rows)];unsigned n=0;
 for(unsigned type=1;type<=35;++type)for(unsigned pitch=0;pitch<6;++pitch){BYTE *r=rows+40*n++;memset(r,0,40);put32(r,type);putf(r+4,20);putf(r+8,30);putf(r+20,.5);putf(r+24,2);put32(r+28,pitch);puts16(r+32,-100);puts16(r+34,20);puts16(r+36,100);}
 put32(table+4,(uint32_t)(uintptr_t)rows);put32(table+8,(uint32_t)(uintptr_t)(rows+sizeof(rows)));
 memcpy(before,rows,sizeof(rows));delivery_table(table);assert(!memcmp(rows,before,sizeof(rows)));assert(!delivery_changes);
 sliders[PitchFriction]=100;sliders[PitchBounce]=100;sliders[PaceBowlingBouncerLength]=100;sliders[PaceBowlingSpeedMin]=100;sliders[PaceBowlingSpeedMax]=0;sliders[PaceBowlingSwing]=100;sliders[PaceBowlingRevolutions]=0;sliders[SpinBowlingRevolutions]=100;sliders[SpinBowlingFlight]=100;
 delivery_table(table);
 assert(delivery_changes>210);
 for(unsigned i=0;i<210;++i){BYTE *r=rows+40*i;unsigned type=u32(r);close_value(getf(r+24),4.5);close_value(getf(r+20),(type==17||type==25||type==33)?1:.75);assert(u32(r+28)==i%6);assert(get16(r+34)==20);
  if(type>=12){close_value(getf(r+4),30);close_value(getf(r+8),15);}else if(type==5||type==11){close_value(getf(r+4),10);close_value(getf(r+8),15);}else{close_value(getf(r+4),20);close_value(getf(r+8),30);}
  double rev=1;if(type<=11&&type!=10)rev=1.5;else if(strstr(names[type],"CUTTER"))rev=.5;else if(strstr(names[type],"SWING")||strstr(names[type],"REVERSE"))rev=1.5;
  close_value(get16(r+32),-100*rev);close_value(get16(r+36),100*rev);
 }
 BYTE field[120];memset(field,0,sizeof(field));for(int i=0;i<5;++i){putf(field+24*i+8,.3f);putf(field+24*i+12,.04f);}
 BYTE success[]={0xb8,1,0,0,0,0xc3};memcpy(at(0x55e9c0),success,sizeof(success));sliders[FieldBounce]=100;sliders[FieldFriction]=0;
 assert(field_load(field,"test",NULL)==1);for(int i=0;i<5;++i){close_value(getf(field+24*i+8),.55);close_value(getf(field+24*i+12),.015);}
 assert(field_changes==10);
 BYTE actor[0xcc0]={0};for(int i=0;i<BallMarkerDisplayTime;++i)sliders[i]=100;
 for(size_t i=0;i<SV_RouteCount();++i){const SV_Route *r=SV_RouteAt(i);put32(actor+0xc1c,(uint32_t)(uintptr_t)at(0x9c8db0+r->resource*0x138));put32(actor+0x2e0,r->mode_mask==2);float v[]={3,4,0};int grouped=0;
  for(size_t j=0;j<sizeof(groups)/sizeof(groups[0]);++j)if(!strcmp(r->section,groups[j].name))++grouped;assert(grouped<=1);final_velocity(v,actor);close_value(v[0],.6*(grouped?30:17.5));close_value(v[1],.8*(grouped?30:17.5));}
 assert(shot_logs==SV_RouteCount() && shot_logs>32);
 for(int i=0;i<SLIDER_COUNT;++i)sliders[i]=50;float v[]={3,4,0};final_velocity(v,actor);close_value(v[0],3);close_value(v[1],4);
 /* Mirror 0x55839B: position is first and velocity is second. */
 const float position[]={0.125f,0.375f,-8.25f};
 const float velocity[]={18.0f,0.0f,24.0f};
 const double slider_cases[][3]={{50,100,42.5},{50,0,17.5},{100,50,42.5},{100,100,55},
                                 {0,0,5},{50,50,30},{50,75,36.25}};
 put32(bridge_actor+0xc1c,(uint32_t)(uintptr_t)at(0x9c8db0+30*0x138));
 at(0x595360)[0]=0xc3;native_state=at(0x595360);
 for(size_t i=0;i<sizeof(slider_cases)/sizeof(slider_cases[0]);++i) {
    sliders[ShotForce]=slider_cases[i][0];
    sliders[CutShotForce]=slider_cases[i][1];
    double expected_speed=slider_cases[i][2];
    memcpy(bridge_position,position,sizeof(position));
    memcpy(bridge_velocity,velocity,sizeof(velocity));
    shot_log[0]=0;
    exercise_bridge();
    assert(!memcmp(bridge_position,position,sizeof(position)));
    for(unsigned j=0;j<3;++j) close_value(bridge_velocity[j],velocity[j]*expected_speed/30.0);
    double global_add=.25*slider_cases[i][0]-12.5, group_add=.25*slider_cases[i][1]-12.5;
    char values[192];
    snprintf(values,sizeof(values),
             "global_add_mps=%.7g group_add_mps=%.7g combined_add_mps=%.7g speed_before_force_mps=30 speed_after_mps=%.7g",
             global_add,group_add,global_add+group_add,expected_speed);
    assert(strstr(shot_log,values));
 }
 const float slow[]={-3.0f,4.0f,0.0f};
 sliders[ShotForce]=0;
 sliders[CutShotForce]=50;
 memcpy(bridge_velocity,slow,sizeof(slow));
 exercise_bridge();
 for(unsigned i=0;i<3;++i) close_value(bridge_velocity[i],0);
 assert(strstr(shot_log,"speed_before_force_mps=5 speed_after_mps=0"));
 sliders[CutShotForce]=100;
 memcpy(bridge_velocity,slow,sizeof(slow));
 exercise_bridge();
 assert(!memcmp(bridge_velocity,slow,sizeof(slow)));
 sliders[ShotForce]=100;
 memset(bridge_velocity,0,sizeof(bridge_velocity));
 exercise_bridge();
 for(unsigned i=0;i<3;++i) close_value(bridge_velocity[i],0);
 sliders[CutShotForce]=50;
 sliders[IdealInputPowerBoost]=sliders[PoorInputPowerPenalty]=sliders[LoftedShotPowerBoost]=100;
 sliders[FullTossPowerBoost]=55;
 test_delivery_live=TRUE;
 put32(bridge_actor+0x2d8,3);put32(bridge_actor+0x2e0,1);
 memcpy(bridge_velocity,velocity,sizeof(velocity));
 exercise_bridge();
 double boosted_speed=30.0*1.25*1.25*1.025+12.5;
 close_value(bridge_velocity[0],.6*boosted_speed);
 close_value(bridge_velocity[2],.8*boosted_speed);
 sliders[ShotForce]=50;
 test_bounces=1;
 memcpy(bridge_velocity,velocity,sizeof(velocity));
 exercise_bridge();
 close_value(bridge_velocity[0],18.0*1.25*1.25);
 put32(bridge_actor+0x2d8,2);put32(bridge_actor+0x2e0,0);
 memcpy(bridge_velocity,velocity,sizeof(velocity));
 exercise_bridge();
 close_value(bridge_velocity[0],18.0*.75);
 close_value(bridge_velocity[2],24.0*.75);
 sliders[IdealInputPowerBoost]=sliders[PoorInputPowerPenalty]=sliders[LoftedShotPowerBoost]=50;
 WCHAR folder[MAX_PATH],legacy_ini[MAX_PATH];
 DWORD length=GetTempPathW(MAX_PATH,folder);
 assert(length>0 && length<MAX_PATH && GetTempFileNameW(folder,L"c07",0,legacy_ini));
 assert(CopyFileW(config_path,legacy_ini,FALSE));
 assert(WritePrivateProfileStringW(L"Batting",L"ContactPowerBoost",L"100",legacy_ini));
 assert(WritePrivateProfileStringW(L"Batting",L"InputPowerContactInfluence",L"60",legacy_ini));
 assert(WritePrivateProfileStringW(L"Batting",L"InputPowerBallSpeedInfluence",L"0",legacy_ini));
 wcscpy(config_path,legacy_ini);
 assert(load());
 close_value(EG_InputPowerContactWeight(),.6);
 close_value(EG_InputPowerBallSpeedFactor(),0.0);
 memcpy(bridge_velocity,velocity,sizeof(velocity));
 exercise_bridge();
 assert(!memcmp(bridge_velocity,velocity,sizeof(velocity)));
 assert(WritePrivateProfileStringW(L"Batting",L"InputPowerBallSpeedInfluence",L"100",legacy_ini));
 assert(load());
 close_value(EG_InputPowerBallSpeedFactor(),0.2);
 assert(DeleteFileW(legacy_ini));
 assert(VirtualFree(base,0,MEM_RELEASE));
 puts("PASS: additive shot force, zero clipping, unchanged contact position, and other slider behavior.");
 return 0;
}
