#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/Bowling/swing.c"
#include <assert.h>

static char delivery_log[384];
static unsigned release_logs;
static BOOL have_scatter;
BOOL EG_SpeedScaledTiming;
double EG_InputPowerBallSpeedFactor(void) { return 0.1; }

BOOL BF_TakeScatter(const BYTE *bowler,BF_ScatterSample *out) {
    assert(bowler);
    if(!have_scatter) return FALSE;
    have_scatter=FALSE;
    *out=(BF_ScatterSample){0.5f,0.125f};
    return TRUE;
}

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    assert(channel==EG_DELIVERIES && !strcmp(source,"Bowling"));
    snprintf(delivery_log,sizeof(delivery_log),"%s",message);
    ++release_logs;
}

static void put_ptr(BYTE *p,const void *value) {
    uint32_t address=(uint32_t)(uintptr_t)value;
    memcpy(p,&address,sizeof(address));
}

static void put_float(BYTE *p,float value) {
    memcpy(p,&value,sizeof(value));
}

int main(void) {
    BYTE *image=VirtualAlloc(NULL,0x420000u,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    assert(image);
    BYTE backend[0x1c3]={0},world[0x28f8]={0},wrapper[0xe0]={0};
    BYTE ball[SW_BALL_SIZE]={0},bowler[0x2ec]={0};
    BYTE delivery[0x10]={0},actors[0x7c]={0};
    static const char delivery_name[40]="FAST_OUTSWING";
    put_ptr(image+BM_WORLD_RVA,world);
    put_ptr(world+0x28f4,wrapper);
    put_ptr(wrapper+0xdc,ball);
    put_ptr(image+0x3f0ab8u+4*21,delivery_name);
    bowler[0x2e8]=21;
    put_float(ball+0x2d8,18);
    put_float(ball+0x2e0,24);
    put_float(ball+0x10,100);

    BYTE get_backend[]={0xb8,0,0,0,0,0xc3}; /* mov eax, backend; ret */
    put_ptr(get_backend+1,backend);
    memcpy(image+0xbad0u,get_backend,sizeof(get_backend));
    BYTE getter[]={0xb8,0,0,0,0,0xc3};
    put_ptr(getter+1,delivery);
    memcpy(image+0x195360u,getter,sizeof(getter));
    put_ptr(getter+1,actors);
    memcpy(image+0x1a4ac0u,getter,sizeof(getter));
    put_ptr(actors+0x78,bowler);
    BYTE native_release[]={0xb8,1,0,0,0,0xc2,0x20,0}; /* mov eax, 1; ret 32 */
    memcpy(image+0x16cb90u,native_release,sizeof(native_release));
    assert(FlushInstructionCache(GetCurrentProcess(),image,0x420000u));
    active_image=image;
    shift_enabled=FALSE;

    const char expected[]="DELIVERY name=FAST_OUTSWING id=21 target_line=0.250000 "
                          "target_length_from_stumps=6.000000 sidespin=-80 topspin=60 speed=30 ";
    for(int end=1;end>=-1;end-=2) {
        have_scatter=end==1;
        backend[0x1c2]=(BYTE)end;
        put_float(ball+0x4,.6f*end);
        put_float(ball+0xc,-.8f*end);
        const float target[]={.25f*end,0,4.06f*end};
        delivery[0xc]=1;
        double speed;
        unsigned bounces;
        assert(!SW_ActualReleaseSpeed(&speed));
        assert(!SW_LiveDeliveryBounces(&bounces));
        uint32_t selected_bits;
        const float selected=40.0f;
        memcpy(&selected_bits,&selected,sizeof(selected_bits));
        assert(SW_Release(bowler,target,selected_bits,0,0,0,0,0,0)==1);
        delivery[0xc]=2;
        assert(SW_ActualReleaseSpeed(&speed) && speed==30.0);
        assert(SW_LiveDeliveryBounces(&bounces) && bounces==0);
        delivery[0xc]=4; /* Native publishes bat contact before setting outgoing velocity. */
        assert(SW_ActualReleaseSpeed(&speed) && speed==30.0);
        assert(SW_LiveDeliveryBounces(&bounces) && bounces==0);
        ball[0x2f0]=1;
        assert(SW_LiveDeliveryBounces(&bounces) && bounces==1);
        ball[0x2f0]=0;
        assert(SW_SelectedReleaseSpeed(bowler,&speed) && speed==40.0);
        put_float(ball+0x2d8,0);
        assert(SW_ActualReleaseSpeed(&speed) && speed==30.0);
        put_float(ball+0x2d8,18);
        assert(!strncmp(delivery_log,expected,sizeof(expected)-1));
        const char *expected_scatter=end==1?"marker_size=0.5 scatter_distance=0.125":
                                           "marker_size=unavailable scatter_distance=unavailable";
        assert(!strcmp(delivery_log+sizeof(expected)-1,expected_scatter));
        assert(target[0]==.25f*end && target[2]==4.06f*end);
    }
    assert(release_logs==2);
    assert(VirtualFree(image,0,MEM_RELEASE));
    puts("PASS: Bowling logs and captures actual release speed independently of selected speed and later flight speed at both ends.");
    return 0;
}
