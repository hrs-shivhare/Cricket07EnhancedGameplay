#undef NDEBUG
#include "../src/BowlingPlan/plugin.c"
#include <assert.h>

BOOL EG_BowlingEnabled,EG_FieldingEnabled=TRUE;
static BYTE match[0x21216], batters[11*0x168], controller[6];
static unsigned variant_logs;
static char last_variant_log[215];
static int native_field;

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    assert(channel==EG_FIELDING && !strcmp(source,"BowlingPlan"));
    if (!strncmp(message,"FIELD VARIANT ",14)) {
        snprintf(last_variant_log,sizeof(last_variant_log),"%s",message);
        ++variant_logs;
    }
}

static BYTE *get_test_match(void) { return match; }
static BYTE *get_test_controller(void) { return controller; }
static int get_test_field(void) { return native_field; }
static void set16(BYTE *p,uint16_t value) { memcpy(p,&value,2); }

int main(void) {
    unsigned outcomes[FIELD_VARIANT_COUNT]={0};
    const unsigned current=FIELD_START_VARIANT;
    variant_random_state=UINT64_C(0x450b9b3e539e2921);
    random_state=UINT64_C(4721);
    for (unsigned i=0;i<100000;++i) ++outcomes[next_field_variant(current)];
    printf("Fixed-seed sample: %u changes in 100000 events.\n",100000-outcomes[current]);
    assert(outcomes[current]>49000 && outcomes[current]<51000);
    for (unsigned i=0;i<FIELD_VARIANT_COUNT;++i)
        if (i!=current) assert(outcomes[i]>5200 && outcomes[i]<5900);
    assert(random_state==4721);

    get_match=get_test_match;
    get_bowling_controller=get_test_controller;
    hooks[3].trampoline=(void *)get_test_field;
    controller[5]=0xff;
    write_pointer(match+0xd530,batters);
    set16(match+0x58c4,20);
    native_field=56; /* Medium bowling bank, opening field. */
    write32(batters+0xa4,(2u<<10)|1u);
    set16(match+0x5910,1);
    uint64_t seed=variant_random_state;
    assert(field_select_hook()==56 && variant_logs==0 && variant_random_state==seed);

    /* The first new boundary gets one roll and repeated reads use the cache. */
    unsigned expected=next_field_variant(current);
    variant_random_state=seed;
    write32(batters+0xa4,(3u<<10)|1u);
    assert(field_select_hook()==55+(int)expected && variant_logs==1);
    assert(strstr(last_variant_log,expected==current?"events=1 changes=0":"events=1 changes=1"));
    seed=variant_random_state;
    assert(field_select_hook()==55+(int)expected && variant_logs==1 && variant_random_state==seed);

    /* A batched update still rolls once for each new four, six and wicket. */
    unsigned changes=0;
    for (unsigned i=0;i<3;++i) {
        unsigned next=next_field_variant(expected);
        changes+=expected!=next;
        expected=next;
    }
    char roll_log[32];
    snprintf(roll_log,sizeof(roll_log),"events=3 changes=%u",changes);
    variant_random_state=seed;
    write32(batters+0xa4,(4u<<10)|2u);
    set16(match+0x5910,2);
    assert(field_select_hook()==55+(int)expected && variant_logs==2);
    assert(strstr(last_variant_log,roll_log));

    /* Unsupported and unlimited formats do not enter the variant selector. */
    seed=variant_random_state;
    set16(match+0x58c4,UINT16_MAX);
    write32(batters+0xa4,(5u<<10)|2u);
    assert(field_select_hook()==native_field && variant_logs==2 && variant_random_state==seed);
    set16(match+0x58c4,15);
    assert(field_select_hook()==native_field && variant_logs==2 && variant_random_state==seed);

    puts("PASS: 50% field rotation, all ten variants, per-event rolls, and limited-overs scope.");
    return 0;
}
