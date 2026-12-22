#include "stamina.h"

/* Both original functions are cdecl, with player as the first stack argument.
 * Preserve entry state while dispatching; non-Workhorse tail-jumps into an
 * unmodified copy of the complete original routine, including native returns.
 * Work Horse tail-jumps to integer-only cdecl helpers with the same arguments. */
__attribute__((naked)) void WH_AddBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushl %eax\n\tmovl 12(%esp),%eax\n\t"
        "testb $8,205(%eax)\n\tjnz 1f\n\t"
        "popl %eax\n\tpopfl\n\tjmp *_wh_native_add\n\t"
        "1:\n\tpopl %eax\n\tpopfl\n\tjmp _WH_AddFixed\n\t");
}
__attribute__((naked)) void WH_BetweenBridge(void) {
    __asm__ volatile(
        "pushfl\n\tpushl %eax\n\tmovl 12(%esp),%eax\n\t"
        "testb $8,205(%eax)\n\tjnz 1f\n\t"
        "popl %eax\n\tpopfl\n\tjmp *_wh_native_between\n\t"
        "1:\n\tpopl %eax\n\tpopfl\n\tjmp _WH_BetweenFixed\n\t");
}
