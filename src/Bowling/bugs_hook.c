#include "bugs.h"

/* At56EC6E: ECX=this, EDI=penalty, and original PUSH EDI has not run.
 * Establish the original ESI receiver before saving state, then resume at the
 * existing UI/string tail with exactly its original stack depth. */
__attribute__((naked)) void BF_SubtractBridge(void) {
    __asm__ volatile(
        "movl %ecx,%esi\n\tpushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\t"
        "pushl 0(%ebx)\n\tpushl 4(%ebx)\n\tcall _BF_SubtractFixed\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tjmp *_bf_sub_continue\n\t");
}

/* Finish the native store before reading the rounded sample. ESI is the
 * bowler. Restore the caller state, then push the native angle bound. */
__attribute__((naked)) void BF_ScatterBridge(void) {
    __asm__ volatile(
        "fstps 0x2c(%esp)\n\t"
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\t"
        "pushl 0x50(%ebx)\n\tpushl %esi\n\tcall _BF_RecordScatter\n\taddl $16,%esp\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t"
        "pushl $0x40490fdb\n\tjmp *_bf_scatter_continue\n\t");
}
