#undef NDEBUG
#include "../src/Bowling/sides.c"
#include <assert.h>

static BYTE match[0xd53c],player[0x86],striker[0x86],bowler[0x355],actors[8],scene[0xc0];
static double chances[BS_CHANCE_COUNT]={50,50,100,100,0,0};
static unsigned animations,decisions,openings,keeper_updates,camera_updates,events;
static BOOL practice,human;
static BYTE side_at_animation;

BOOL EG_BowlingSideChance(BowlingSideChance group,double *chance) {
    assert((unsigned)group<BS_CHANCE_COUNT);
    *chance=chances[group];return TRUE;
}
BOOL BM_Readable(const void *p,size_t length) { return p && length; }
BOOL BS_InstallHooks(BYTE *image,BM_Log log) { (void)image;(void)log;return TRUE; }
static void log_decision(const char *line) { assert(strstr(line,"BOWLING SIDE"));++decisions; }
static BYTE *get_actors(void) { return actors; }
static BYTE *get_match(void) { return match; }
static BYTE *get_scene(void) { return scene; }
static BYTE *BM_THISCALL controller(BYTE *obj) { assert(obj==actors);return human?actors:NULL; }
static int __cdecl is_practice(BYTE *obj) { assert(obj==match);return practice; }
static void BM_THISCALL animate(BYTE *obj) { assert(obj==bowler);side_at_animation=bowler[0x354];++animations; }
static int __cdecl open_innings(BYTE *obj) { assert(obj==match);++openings;return 123; }
static void BM_THISCALL update_keeper(BYTE *obj) { assert(obj==actors);++keeper_updates; }
static void __cdecl update_camera(void) { ++camera_updates; }
static void __cdecl dispatch(const uint32_t *event) { assert(*event==0x43);++events; }

static void redirect(unsigned rva,const void *fn) {
    const uint32_t target=(uint32_t)(uintptr_t)fn;
    BYTE *entry=game_image+rva;
    entry[0]=0xb8;
    memcpy(entry+1,&target,4);
    entry[5]=0xff;entry[6]=0xe0;
}

static void set_pointer(BYTE *slot,BYTE *target) {
    uint32_t ptr=(uint32_t)(uintptr_t)target;
    memcpy(slot,&ptr,4);
}

int main(void) {
    game_image=VirtualAlloc(NULL,0x1e0000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    assert(game_image);
    redirect(0x1a4ac0,get_actors);redirect(0xec220,get_match);redirect(0x1a6bf0,controller);
    redirect(0x62360,is_practice);redirect(0x170a80,animate);redirect(0x6f350,open_innings);
    redirect(0x15e290,get_scene);redirect(0x15cfd0,update_keeper);
    redirect(0x1d3140,update_camera);redirect(0x19eb10,dispatch);
    assert(FlushInstructionCache(GetCurrentProcess(),game_image,0x1e0000));
    set_pointer(bowler+0x2d4,player);set_pointer(match+0xd538,striker);
    set_pointer(scene+0xbc,actors);
    random_state=0x7382a651u;
    side_log=log_decision;

    /* Force each group to 100 in isolation and verify every roster style. */
    const int expected_groups[]={BS_LEG_SPIN,BS_CHINAMAN,BS_OFF_SPIN,BS_SLOW_LEFT_ARM,
        BS_LEFT_PACE,BS_RIGHT_PACE,BS_LEFT_PACE,BS_RIGHT_PACE,BS_LEFT_PACE,BS_RIGHT_PACE};
    for(unsigned style=0;style<10;++style) {
        memset(chances,0,sizeof(chances));
        chances[expected_groups[style]]=100;
        player[0x84]=(BYTE)style;
        player[0x85]=(BYTE)((style<4?(style&1):!(style&1))<<1);
        striker[0x85]=(BYTE)(1-(player[0x85]>>1));
        BS_PrepareAnimation(bowler);assert(side_at_animation==1);
        assert(BS_FinishSelection(bowler)==1);
        striker[0x85]^=1;
        BS_PrepareAnimation(bowler);assert(side_at_animation==0);
        assert(BS_FinishSelection(bowler)==0);
    }
    assert(decisions==20 && animations==20);
    assert(keeper_updates==20 && camera_updates==20 && events==20);
    assert(BS_OpenInnings(match)==123 && openings==1 && choice.match==NULL);
    player[0x84]=7;player[0x85]=0;striker[0x85]=1;
    chances[BS_RIGHT_PACE]=50.0;
    const uint32_t seed=random_state;
    BS_PrepareAnimation(bowler);
    const uint32_t after_first_roll=random_state;
    const BYTE first=side_at_animation;
    assert(after_first_roll!=seed && decisions==21);
    bowler[0x354]=(BYTE)!first; /* The per-delivery initializer may reset the slot. */
    BS_PrepareAnimation(bowler);
    assert(side_at_animation==first && random_state==after_first_roll && decisions==21);
    match[0x58c6]=1;
    BS_PrepareAnimation(bowler);assert(random_state!=after_first_roll && decisions==22);
    striker[0x85]=0;
    BS_PrepareAnimation(bowler);assert(!side_at_animation && decisions==23);
    striker[0x85]=1;
    BS_PrepareAnimation(bowler);assert(decisions==24);

    human=TRUE;bowler[0x354]=1;striker[0x85]=0;
    BS_PrepareAnimation(bowler);assert(side_at_animation==1 && decisions==24);
    human=FALSE;practice=TRUE;
    BS_PrepareAnimation(bowler);assert(side_at_animation==1 && decisions==24);

    random_state=0x7382a651u;
    unsigned rounds=0;
    for(unsigned i=0;i<100000;++i) rounds+=random_percent()<50.0;
    assert(rounds>49000 && rounds<51000);
    printf("Fixed-seed 50%% sample: %u round-the-wicket draws in 100000.\n",rounds);

    assert(VirtualFree(game_image,0,MEM_RELEASE));
    puts("PASS: CPU bowling side groups, same-hand Over, over and hand caching, native animation input, and human/Practice bypass.");
    return 0;
}
