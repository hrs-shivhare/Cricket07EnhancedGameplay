#include "wide.h"

/* CALL site5D399B: ESI is the striker, EDI points to the actual ball position.
 * Preserve all original GPRs, EFLAGS and x87/SSE state. Forward by tail-jump to
 * the original publisher or return to the exact same native epilogue. */
__attribute__((naked)) void WL_OffsideBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\t"
        "subl $528,%esp\n\tandl $-16,%esp\n\tmovl %esp,%edi\n\t"
        "fxsave (%edi)\n\tfninit\n\tcld\n\tsubl $8,%esp\n\t"
        "pushl 0(%ebx)\n\tpushl 4(%ebx)\n\t"
        "call _WL_ShouldForgiveOffside\n\taddl $16,%esp\n\ttestl %eax,%eax\n\tjnz 1f\n\t"
        "fxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tjmp *_wl_movement_forward\n\t"
        "1:\n\tfxrstor (%edi)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\tret\n\t");
}
