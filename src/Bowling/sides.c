#include "sides.h"
#include <stdio.h>
#include <string.h>

typedef BYTE *(__cdecl *GetObjectFn)(void);
typedef BYTE *(BM_THISCALL *GetController)(BYTE *);
typedef int (__cdecl *MatchPredicate)(BYTE *);
typedef void (BM_THISCALL *PrepareAnimation)(BYTE *);
typedef int (__cdecl *OpenInnings)(BYTE *);
typedef void (__cdecl *DispatchEvent)(const uint32_t *);

static BYTE *game_image;
static BM_Log side_log;
static uint32_t random_state;
static const BYTE *changed_bowler;
static struct {
    const BYTE *match;
    unsigned innings, over, bowler_id, style, bowler_left, striker_left;
    BYTE round;
} choice;

static uint32_t read32(const void *p) { uint32_t v;memcpy(&v,p,sizeof(v));return v; }
static unsigned read16(const void *p) { uint16_t v;memcpy(&v,p,sizeof(v));return v; }
static BYTE *pointer(const void *p) { return (BYTE *)(uintptr_t)read32(p); }

static double random_percent(void) {
    random_state^=random_state<<13;
    random_state^=random_state>>17;
    random_state^=random_state<<5;
    return random_state*(100.0/4294967296.0);
}

static BYTE choose_side(const BYTE *match,const BYTE *bowler,const BYTE *striker) {
    const unsigned innings=match[0x58c9], over=read16(match+0x58c6);
    const unsigned bowler_id=read16(bowler), style=bowler[0x84]&15u;
    const unsigned bowler_left=(bowler[0x85]>>1)&1u, striker_left=striker[0x85]&1u;
    if(style>9) return 0;
    if(choice.match==match && choice.innings==innings && choice.over==over &&
       choice.bowler_id==bowler_id && choice.style==style &&
       choice.bowler_left==bowler_left && choice.striker_left==striker_left) return choice.round;

    BowlingSideChance group=style<2?(bowler_left?BS_CHINAMAN:BS_LEG_SPIN):
        style<4?(bowler_left?BS_SLOW_LEFT_ARM:BS_OFF_SPIN):(bowler_left?BS_LEFT_PACE:BS_RIGHT_PACE);
    double probability=0.0, roll=-1.0;
    if(bowler_left!=striker_left && EG_BowlingSideChance(group,&probability) &&
       probability>0.0 && probability<100.0) roll=random_percent();
    BYTE round=(BYTE)(probability>=100.0 || (roll>=0.0 && roll<probability));
    choice.match=match;choice.innings=innings;choice.over=over;
    choice.bowler_id=bowler_id;choice.style=style;choice.bowler_left=bowler_left;
    choice.striker_left=striker_left;choice.round=round;
    if(side_log) {
        char line[192];
        snprintf(line,sizeof(line),"BOWLING SIDE innings=%u over=%u bowler=%u style=%u arm=%s striker=%s chance=%.6g roll=%.6g side=%s",
                 innings+1,over+1,bowler_id,style,bowler_left?"left":"right",striker_left?"left":"right",
                 probability,roll,round?"round":"over");
        side_log(line);
    }
    return round;
}

void BM_THISCALL BS_PrepareAnimation(BYTE *bowler) {
    changed_bowler=NULL;
    BYTE *actors=((GetObjectFn)(game_image+0x1a4ac0u))();
    if(actors && !((GetController)(game_image+0x1a6bf0u))(actors)) {
        BYTE *match=((GetObjectFn)(game_image+0xec220u))();
        if(BM_Readable(match,0xd53cu) && !((MatchPredicate)(game_image+0x62360u))(match)) {
            BYTE *player=pointer(bowler+0x2d4);
            BYTE *striker=pointer(match+0xd538);
            BYTE round=BM_Readable(player,0x86u) && BM_Readable(striker,0x86u)?
                choose_side(match,player,striker):0;
            if(bowler[0x354]!=round) changed_bowler=bowler;
            bowler[0x354]=round;
        }
    }
    ((PrepareAnimation)(game_image+0x170a80u))(bowler);
}

int BM_THISCALL BS_FinishSelection(BYTE *bowler) {
    if(changed_bowler==bowler) {
        changed_bowler=NULL;
        /* Match the original switch's wicketkeeper, camera and event refresh. */
        BYTE *scene=((GetObjectFn)(game_image+0x15e290u))();
        ((PrepareAnimation)(game_image+0x15cfd0u))(pointer(scene+0xbc));
        ((void (__cdecl *)(void))(game_image+0x1d3140u))();
        const uint32_t event=0x43;
        ((DispatchEvent)(game_image+0x19eb10u))(&event);
    }
    return bowler[0x354];
}

int __cdecl BS_OpenInnings(BYTE *match) {
    choice.match=NULL;
    return ((OpenInnings)(game_image+0x6f350u))(match);
}

BOOL BS_Install(BYTE *image,BM_Log log) {
    double chance;
    if(!EG_BowlingSideChance(BS_RIGHT_PACE,&chance)) {
        if(log) log("BOWLING FIX NOT APPLIED: BowlingSides. GameplaySliders.ini failed to load.");
        return FALSE;
    }
    LARGE_INTEGER counter={0};
    QueryPerformanceCounter(&counter);
    random_state=counter.LowPart^GetCurrentProcessId()^GetTickCount();
    if(!random_state) random_state=0xa9e3779bu;
    game_image=image;
    side_log=log;
    if(!BS_InstallHooks(image,log)) return FALSE;
    if(log) log("BOWLING FIX APPLIED: BowlingSides. CPU choice uses the configured chance once per over and on striker hand changes.");
    return TRUE;
}
