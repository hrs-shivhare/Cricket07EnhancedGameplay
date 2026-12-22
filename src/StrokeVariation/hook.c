#include "hook.h"
#include <string.h>

void *sv_slogger_resume;
void *sv_mistime_resume;
void *sv_feedback_resume,*sv_feedback_done;
static void *sv_native_collision __attribute__((used));
static void *sv_final_timing_resume __attribute__((used));
static void *sv_cpu_reset_resume __attribute__((used));
static void *sv_cpu_entry_resume __attribute__((used));
static void *sv_cpu_commit_resume __attribute__((used));
static void *sv_cpu_wait __attribute__((used));

/* Final descriptor-specific advance classification. Entry stack contains
   countdown, coordinate and table. EBP is the batter, and entry ESP+44
   retains the ordinary window multiplier from the caller's ESP+0x1C. */
__attribute__((naked)) void SV_AdvanceBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 80(%ebx)\n\t"
        "pushl 8(%ebx)\n\tpushl 48(%ebx)\n\tpushl 44(%ebx)\n\tpushl 40(%ebx)\n\t"
        "call _SV_SelectAdvance\n\taddl $32,%esp\n\tmovl %eax,28(%ebx)\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tret\n\t");
}

/* After the native CPU class assignment, before the native class check. */
__attribute__((naked)) static void SV_FinalTimingBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 8(%ebx)\n\tcall _SV_SelectFinalTiming\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "cmpl %ebx,0x2d8(%ebp)\n\tjmp *_sv_final_timing_resume\n\t");
}

/* Native has just chosen this delivery's target class. ESI is the batter. */
__attribute__((naked)) static void SV_CpuResetBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\tsubl $528,%esp\n\tandl $-16,%esp\n\t"
        "movl %esp,%edi\n\tfxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 4(%ebx)\n\tcall _SV_ResetCpuSwing\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "movl 0x2b4(%esi),%eax\n\tjmp *_sv_cpu_reset_resume\n\t");
}

/* EAX is the native polling class and EBP is the batter. */
__attribute__((naked)) static void SV_CpuEntryBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\tsubl $528,%esp\n\tandl $-16,%esp\n\t"
        "movl %esp,%edi\n\tfxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\t"
        "pushl 28(%ebx)\n\tpushl 8(%ebx)\n\tcall _SV_CpuEntryTiming\n\taddl $16,%esp\n\t"
        "movl %eax,28(%ebx)\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "cmpl $6,%eax\n\tmovl %eax,0x2d8(%ebp)\n\tjmp *_sv_cpu_entry_resume\n\t");
}

/* Before animation starts, optionally hold the resolved CPU descriptor. */
__attribute__((naked)) static void SV_CpuCommitBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\tsubl $528,%esp\n\tandl $-16,%esp\n\t"
        "movl %esp,%edi\n\tfxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 8(%ebx)\n\tcall _SV_CpuHoldSwing\n\taddl $16,%esp\n\t"
        "testl %eax,%eax\n\tjz 1f\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tjmp *_sv_cpu_wait\n\t"
        "1:\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "cmpl $0,0xc70(%ebp)\n\tjne 2f\n\tjmp *_sv_cpu_wait\n\t"
        "2:\n\tjmp *_sv_cpu_commit_resume\n\t");
}

/* Same native collision call for all other swings. A timing miss returns
   false directly with the original thiscall stack cleanup. */
__attribute__((naked)) void SV_AdvanceCollisionBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $12,%esp\n\t"
        "pushl 8(%ebx)\n\tcall _SV_IsAdvanceMiss\n\taddl $16,%esp\n\t"
        "testl %eax,%eax\n\tjz 1f\n\t"
        "movl $0,28(%ebx)\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\t"
        "popal\n\tpopfl\n\tret $12\n\t"
        "1:\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "jmp *_sv_native_collision\n\t");
}

/* At 4B361A the spatial HUD has already written its marker and Ideal band.
   The preview replaces only the band. A shot snapshot replaces the marker
   position and band. The helper assigns the full
   label via bounded plugin storage and the native copying text setter. Skip
   the unsafe eight-byte native formatter, retaining its cookie/dirty tail.
   Consume exactly the remaining Ideal-high x87 value. */
__attribute__((naked)) void SV_FeedbackBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $4,%esp\n\t"
        "pushl 8(%ebx)\n\tpushl 4(%ebx)\n\tpushl 0(%ebx)\n\t"
        "call _SV_ApplyAdvanceFeedback\n\taddl $16,%esp\n\ttestl %eax,%eax\n\tjz 1f\n\t"
        "movl %eax,28(%ebx)\n\tfxrstor (%edi)\n\tfstp %st(0)\n\t"
        "movl %ebx,%esp\n\tpopal\n\tpopfl\n\tjmp *_sv_feedback_done\n\t"
        "1:\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "flds 40(%esp)\n\tfcomps 16(%esp)\n\tjmp *_sv_feedback_resume\n\t");
}

/* These helpers preserve every native register, flags, and the full x87/SSE
   state. C runs with an empty x87 stack; it never inherits the game's live
   intermediates or its temporary rounding-control mode. */
__attribute__((naked)) void SV_RowBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\t"
        /* Entry ESP = EBX+36; entry ECX is saved at +24, ESI at +4. */
        "pushl 4(%ebx)\n\tpushl 44(%ebx)\n\tpushl 40(%ebx)\n\tpushl 24(%ebx)\n\t"
        "call _SV_OverrideRow\n\taddl $16,%esp\n\tmovl %eax,28(%ebx)\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tret $8\n\t");
}
/* 557CE0 reads the collision point from ESP+0xA4 after the native generator
   has popped its two arguments. Before that call returns, the same point is
   at entry ESP+0xB0, or +0xD4 from the PUSHFD/PUSHAD frame. */
__attribute__((naked)) static void SV_ContactShotBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\t"
        "pushl 44(%ebx)\n\tpushl 40(%ebx)\n\tpushl 212(%ebx)\n\tpushl 24(%ebx)\n\t"
        "call _SV_GenerateContact\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tret $8\n\t");
}
__attribute__((naked)) void SV_SloggerBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\t"
        "pushl 4(%ebx)\n\tleal 96(%ebx),%eax\n\tpushl %eax\n\t"
        "call _SV_ApplySlogger\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "jmp *_sv_slogger_resume\n\t");
}
__attribute__((naked)) void SV_MistimeBridge(void) {
    __asm__ volatile("movl $0x3f800000,8(%esp)\n\tjmp *_sv_mistime_resume\n\t");
}

/* Keep the native human flat bonus neutral on both difficulty paths. */
__attribute__((naked)) void SV_ContactBridge(void) {
    __asm__ volatile("movl $0x3f800000,12(%esp)\n\tret\n\t");
}

typedef struct Patch {
    BYTE *at;const void *to;size_t n;BYTE opcode;
    BYTE expected[20],original[20],replacement[20];DWORD protection;
} Patch;
static void encode(Patch *p) {
    memset(p->replacement,0x90,p->n);
    if(!p->opcode) return;
    uint32_t delta=(uint32_t)(uintptr_t)p->to-(uint32_t)(uintptr_t)(p->at+5);
    p->replacement[0]=p->opcode;
    memcpy(p->replacement+1,&delta,4);
}

BOOL SV_EnableHumanShotCandidates(BYTE *image) {
    /* These descriptor callbacks run after the native direction, footwork,
       shot-mode and bowler masks match. Keep that filtering in the game. */
    if(!image) return FALSE;
    uint32_t *punched=(uint32_t *)(image+0x3efcccu);
    uint32_t *glance=(uint32_t *)(image+0x3efd80u);
    const uint32_t geometry_only=(uint32_t)(uintptr_t)(image+0x14df30u);
    const uint32_t punched_cpu=(uint32_t)(uintptr_t)(image+0x14df40u);
    const uint32_t glance_cpu=(uint32_t)(uintptr_t)(image+0x14dfa0u);
    if(punched[2]!=47 || punched[7]!=0x7a440 || punched[8]!=punched_cpu ||
       glance[2]!=52 || glance[7]!=0x3a480 || glance[8]!=glance_cpu) return FALSE;

    BYTE *start=(BYTE *)&punched[8];
    SIZE_T size=(SIZE_T)((BYTE *)(glance+9)-start);
    DWORD protection,ignored;
    if(!VirtualProtect(start,size,PAGE_READWRITE,&protection)) return FALSE;
    punched[8]=geometry_only; /* Keep the same delivery veto as Shot17b. */
    glance[8]=0;              /* The native callback only checked CPU control. */
    if(VirtualProtect(start,size,protection,&ignored)) return TRUE;
    punched[8]=punched_cpu;
    glance[8]=glance_cpu;
    VirtualProtect(start,size,protection,&ignored);
    return FALSE;
}

BOOL SV_DisableSweepToHookSubstitution(BYTE *image) {
    static const BYTE entry[]={0x85,0xdb,0x74,0x71,0x53,0xe8,0x03,0x34,0xff,0xff,
                               0x83,0xc4,0x04,0x85,0xc0,0x74,0x64};
    static const BYTE exit[]={0x8b,0x84,0x24,0x84,0x01,0x00,0x00,0x85,0xc0};
    if(!image) return FALSE;
    BYTE *site=image+0x159fd3u;
    BYTE *branch=site+2;
    DWORD protection,ignored;
    HANDLE process=GetCurrentProcess();
    if(memcmp(site,entry,sizeof(entry)) || memcmp(site+0x75,exit,sizeof(exit)) ||
       !VirtualProtect(branch,1,PAGE_EXECUTE_READWRITE,&protection)) return FALSE;

    /* Always take the cleanup branch. EBX still holds the selected descriptor. */
    *branch=0xeb;
    if(FlushInstructionCache(process,branch,1) &&
       VirtualProtect(branch,1,protection,&ignored)) return TRUE;
    *branch=entry[2];
    FlushInstructionCache(process,branch,1);
    VirtualProtect(branch,1,protection,&ignored);
    return FALSE;
}

int SV_InstallHooks(BYTE *image,BOOL speed_scaled) {
    Patch p[14];DWORD ignored;size_t writable=0;
    const BYTE row[]={0xe8,0x01,0xf1,0x00,0x00,0x8b,0x8e,0xb4,0x02,0x00,0x00};
    const BYTE slogger[]={0xd9,0x44,0x24,0x3c,0xd8,0x0d,0x60,0xb1,0x79,0x00,0xd9,0x5c,0x24,0x3c};
    const BYTE mistime[]={0x83,0xbe,0xd8,0x02,0x00,0x00,0x03,0x74,0x3c};
    const BYTE contact[]={0xc7,0x44,0x24,0x08,0xcd,0xcc,0x8c,0x3f};
    const BYTE contact_hard_jump[]={0xe9,0xf1,0x02,0x00,0x00};
    const BYTE contact_other_jump[]={0xe9,0x70,0x02,0x00,0x00};
    const BYTE feedback[]={0xd9,0x44,0x24,0x28,0xd8,0x5c,0x24,0x10};
    const BYTE feedback_label[]={0xe8,0xec,0xff,0x22,0x00};
    const BYTE feedback_done[]={0x8b,0x4c,0x24,0x20,0x5f,0x5e,0xc6,0x45,
        0x7b,0x01,0x5d,0x5b,0xe8,0xe7,0x5a,0x29,0x00,0x83,0xc4,0x14,0xc3};
    const BYTE early_gate[]={0x0f,0x84,0xea,0x00,0x00,0x00};
    const BYTE collision[]={0xe8,0xa6,0x22,0xef,0xff,0x84,0xc0,0x74,0x47};
    const BYTE collision_entry[]={0x81,0xec,0x84,0x00,0x00,0x00,0x53};
    const BYTE final_timing[]={0x39,0x9d,0xd8,0x02,0x00,0x00};
    const BYTE contact_call[]={0xe8,0x10,0xea,0xff,0xff};
    const BYTE cpu_reset[]={0x8b,0x86,0xb4,0x02,0x00,0x00};
    const BYTE cpu_entry[]={0x83,0xf8,0x06,0x89,0x85,0xd8,0x02,0x00,0x00};
    const BYTE cpu_commit[]={0x83,0xbd,0x70,0x0c,0x00,0x00,0x00,0x0f,0x84,0xc0,0x04,0x00,0x00};
    BYTE advance[]={0xe8,0,0,0,0};
    uint32_t operand;
    if(!image) return 0;
    memset(p,0,sizeof(p));
    p[0].at=image+(SV_ROW_VA-0x400000);p[0].to=SV_RowBridge;p[0].n=5;p[0].opcode=0xe8;
    p[1].at=image+(SV_SLOGGER_VA-0x400000);p[1].to=SV_SloggerBridge;p[1].n=14;p[1].opcode=0xe9;
    p[2].at=image+(SV_MISTIME_VA-0x400000);p[2].to=SV_MistimeBridge;p[2].n=7;p[2].opcode=0xe9;
    p[3].at=image+(SV_CONTACT_HARD_VA-0x400000);p[3].to=SV_ContactBridge;p[3].n=8;p[3].opcode=0xe8;
    p[4].at=image+(SV_CONTACT_OTHER_VA-0x400000);p[4].to=SV_ContactBridge;p[4].n=8;p[4].opcode=0xe8;
    p[5].at=image+(SV_ADVANCE_VA-0x400000);p[5].to=SV_AdvanceBridge;p[5].n=5;p[5].opcode=0xe8;
    p[6].at=image+(SV_FEEDBACK_VA-0x400000);p[6].to=SV_FeedbackBridge;p[6].n=8;p[6].opcode=0xe9;
    p[7].at=image+(SV_ADVANCE_EARLY_GATE_VA-0x400000);p[7].n=sizeof(early_gate);
    p[8].at=image+(SV_ADVANCE_COLLISION_VA-0x400000);p[8].to=SV_AdvanceCollisionBridge;p[8].n=5;p[8].opcode=0xe8;
    p[9].at=image+(0x557cdb-0x400000);p[9].to=SV_ContactShotBridge;
    p[9].n=sizeof(contact_call);p[9].opcode=0xe8;
    p[10].at=image+(SV_FINAL_TIMING_VA-0x400000);p[10].to=SV_FinalTimingBridge;
    p[10].n=sizeof(final_timing);p[10].opcode=0xe9;
    p[11].at=image+(SV_CPU_RESET_VA-0x400000);p[11].to=SV_CpuResetBridge;
    p[11].n=sizeof(cpu_reset);p[11].opcode=0xe9;
    p[12].at=image+(SV_CPU_ENTRY_VA-0x400000);p[12].to=SV_CpuEntryBridge;
    p[12].n=sizeof(cpu_entry);p[12].opcode=0xe9;
    p[13].at=image+(SV_CPU_COMMIT_VA-0x400000);p[13].to=SV_CpuCommitBridge;
    p[13].n=sizeof(cpu_commit);p[13].opcode=0xe9;
    memcpy(p[0].expected,row,5);memcpy(p[1].expected,slogger,14);memcpy(p[2].expected,mistime,7);
    memcpy(p[3].expected,contact,8);memcpy(p[4].expected,contact,8);
    operand=(uint32_t)(uintptr_t)(image+(0x79b160-0x400000));
    memcpy(p[1].expected+6,&operand,4);
    operand=0x54f1d0u-(SV_ADVANCE_VA+5u);memcpy(advance+1,&operand,4);
    memcpy(p[5].expected,advance,5);memcpy(p[6].expected,feedback,8);
    if(memcmp(p[0].at,row,sizeof(row)) || memcmp(p[1].at,p[1].expected,14) ||
       memcmp(p[2].at,mistime,sizeof(mistime)) ||
       memcmp(p[3].at,contact,sizeof(contact)) || memcmp(p[4].at,contact,sizeof(contact)) ||
       memcmp(p[3].at+8,contact_hard_jump,sizeof(contact_hard_jump)) ||
       memcmp(p[4].at+8,contact_other_jump,sizeof(contact_other_jump)) ||
       memcmp(p[5].at,advance,sizeof(advance)) || memcmp(p[6].at,feedback,sizeof(feedback)) ||
       memcmp(p[7].at,early_gate,sizeof(early_gate)) ||
       memcmp(p[8].at,collision,sizeof(collision)) ||
       memcmp(image+(0x44ddc0-0x400000),collision_entry,sizeof(collision_entry)) ||
       memcmp(image+(0x4b366f-0x400000),feedback_label,sizeof(feedback_label)) ||
       memcmp(image+(SV_FEEDBACK_DONE_VA-0x400000),feedback_done,sizeof(feedback_done)) ||
       memcmp(p[9].at,contact_call,sizeof(contact_call)) ||
       (speed_scaled && (memcmp(p[10].at,final_timing,sizeof(final_timing)) ||
                         memcmp(p[11].at,cpu_reset,sizeof(cpu_reset)) ||
                         memcmp(p[12].at,cpu_entry,sizeof(cpu_entry)) ||
                         memcmp(p[13].at,cpu_commit,sizeof(cpu_commit))))) return 0;
    const size_t count=speed_scaled?14:10;
    for(size_t i=0;i<count;++i) {
        memcpy(p[i].original,p[i].at,p[i].n);encode(&p[i]);
        if(!VirtualProtect(p[i].at,p[i].n,PAGE_EXECUTE_READWRITE,&p[i].protection)) {
            for(size_t j=writable;j>0;--j) VirtualProtect(p[j-1].at,p[j-1].n,p[j-1].protection,&ignored);
            return 0;
        }
        ++writable;
    }
    /* Publish destinations before installing jumps. ASI init runs at startup. */
    sv_slogger_resume=image+(0x556be6-0x400000);
    sv_mistime_resume=image+(0x55815a-0x400000);
    sv_feedback_resume=image+(0x4b3622-0x400000);
    sv_feedback_done=image+(SV_FEEDBACK_DONE_VA-0x400000);
    sv_native_collision=image+(0x44ddc0-0x400000);
    sv_final_timing_resume=p[10].at+sizeof(final_timing);
    sv_cpu_reset_resume=p[11].at+sizeof(cpu_reset);
    sv_cpu_entry_resume=p[12].at+sizeof(cpu_entry);
    sv_cpu_commit_resume=p[13].at+sizeof(cpu_commit);
    sv_cpu_wait=image+(0x55b2ceu - 0x400000u);
    for(size_t i=0;i<count;++i) memcpy(p[i].at,p[i].replacement,p[i].n);
    for(size_t i=count;i>0;--i) {
        FlushInstructionCache(GetCurrentProcess(),p[i-1].at,p[i-1].n);
        VirtualProtect(p[i-1].at,p[i-1].n,p[i-1].protection,&ignored);
    }
    return 1;
}
