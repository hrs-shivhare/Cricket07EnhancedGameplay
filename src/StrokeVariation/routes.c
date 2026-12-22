/* Explicit registry from tools/shots-68.manifest.json and the original
 * executable's tests/native-resources-83.json. Resource IDs are not inferred
 * from animation names. Replacement entries intentionally share one configured
 * section across both native row modes. */
#include "routes.h"
#include <string.h>

static const SV_Route routes[] = {
    {"LATE_CUT", 25, 1}, /* shot06a */
    {"SQUARE_DRIVE", 30, 1}, /* Shot08a */
    {"COVER_DRIVE", 39, 1}, /* Shot13 */
    {"COVER_DRIVE_PUNCHED", 37, 1}, /* Shot12 */
    {"STRAIGHT_DRIVE", 42, 1}, /* Shot15d */
    {"STRAIGHT_DRIVE_PUNCHED", 43, 1}, /* Shot15 */
    {"ON_DRIVE", 46, 1}, /* Shot17b */
    {"ON_DRIVE", 45, 1}, /* Shot17a */
    {"ON_DRIVE_PUNCHED", 47, 1}, /* Shot17 / ON_DRIVE_PUNCHED_01 */
    {"LEG_GLANCE", 52, 1}, /* Shot19 */
    {"LEG_GLANCE_PUSH", 53, 1}, /* Shot20a */
    {"SWEEP", 57, 1}, /* Shot22 */
    {"SWEEP_PADDLE", 59, 1}, /* Shot23a */
    {"REVERSE_SWEEP", 72, 2}, /* Shot31 */
    {"6HIT_SQUARE_DRIVE", 30, 2}, /* Shot08a */
    {"6HIT_COVER_DRIVE", 38, 2}, /* Shot13b */
    {"6HIT_STRAIGHT_DRIVE", 68, 2}, /* Shot27 */
    {"6HIT_ON_DRIVE", 69, 2}, /* Shot28 */
    {"6HIT_LEG_GLANCE", 70, 2}, /* Shot29 */
    {"6HIT_SWEEP", 71, 2}, /* Shot30 */
    {"BACKFOOT_STEER_FAST", 29, 1}, /* shot07 */
    {"BACKFOOT_STEER_FAST", 27, 1}, /* shot07c */
    {"BACKFOOT_STEER_MEDIUM_SPIN", 28, 1}, /* shot07e */
    {"SQUARE_CUT", 31, 1}, /* Shot09a */
    {"SQUARE_CUT", 34, 1}, /* Shot09e */
    {"SQUARE_CUT_STRAIGHT_BAT", 36, 1}, /* Shot10a */
    {"BACKFOOT_COVER_DRIVE", 40, 1}, /* Shot14a */
    {"BACKFOOT_STRAIGHT_DRIVE", 44, 1}, /* Shot16a */
    {"BACKFOOT_ON_DRIVE", 49, 1}, /* Shot18 */
    {"BACKFOOT_LEG_GLANCE_PACE", 56, 1}, /* Shot21 */
    {"BACKFOOT_LEG_GLANCE_FULLSWING", 55, 1}, /* Shot21a */
    {"PULL", 61, 1}, /* Shot24 */
    {"PULL_SPINNER", 60, 1}, /* Shot24a */
    {"HOOK", 62, 1}, /* Shot25a */
    {"HOOK", 63, 1}, /* Shot25b */
    {"HOOK_DUCKING", 67, 1}, /* Shot26 */
    {"6HIT_BACKFOOT_STEER_FAST", 29, 2}, /* shot07 */
    {"6HIT_BACKFOOT_STEER_FAST", 27, 2}, /* shot07c */
    {"6HIT_BACKFOOT_STEER_MEDIUM_SPIN", 28, 2}, /* shot07e */
    {"6HIT_SQUARE_CUT", 32, 2}, /* Shot09b */
    {"6HIT_SQUARE_CUT_STRAIGHT_BAT", 36, 2}, /* Shot10a */
    {"6HIT_BACKFOOT_COVER_DRIVE", 40, 2}, /* Shot14a */
    {"6HIT_BACKFOOT_STRAIGHT_DRIVE", 44, 2}, /* Shot16a */
    {"6HIT_BACKFOOT_ON_DRIVE", 49, 2}, /* Shot18 */
    {"6HIT_PULL", 61, 2}, /* Shot24 */
    {"6HIT_PULL_SPINNER", 60, 2}, /* Shot24a */
    {"6HIT_HOOK_01", 66, 2}, /* Shot25g */
    {"6HIT_HOOK_02", 62, 2}, /* Shot25a */
    {"ADVANCE_SQUARE_DRIVE", 77, 1}, /* Shot32e */
    {"ADVANCE_COVER_DRIVE", 76, 1}, /* Shot32d */
    {"ADVANCE_STRAIGHT_DRIVE", 73, 1}, /* Shot32a */
    {"ADVANCE_ON_DRIVE", 74, 1}, /* Shot32b */
    {"ADVANCE_LEG_GLANCE", 75, 1}, /* Shot32c */
    {"ADVANCE_6HIT_SQUARE_DRIVE", 77, 2}, /* Shot32e */
    {"ADVANCE_6HIT_COVER_DRIVE", 80, 2}, /* Shot32h */
    {"ADVANCE_6HIT_STRAIGHT_DRIVE", 79, 2}, /* Shot32g */
    {"ADVANCE_6HIT_ON_DRIVE", 78, 2}, /* Shot32f */
    {"ADVANCE_6HIT_LEG_GLANCE", 81, 2}, /* Shot32i */
    {"FORWARD_DEFENSIVE_SHORT_STRAIGHT", 16, 3}, /* shot01 */
    {"FORWARD_DEFENSIVE_FULL_OFF", 14, 3}, /* shot01a */
    {"FORWARD_DEFENSIVE_SHORT_OFF", 15, 3}, /* shot01d */
    {"FORWARD_DEFENSIVE_FULL_LEG", 17, 3}, /* shot02a */
    {"DEFENSIVE_BLOCK", 82, 3}, /* Shot35 */
    {"BACKFOOT_DEFENSIVE", 19, 3}, /* shot03 */
    {"BACKFOOT_DEFENSIVE_FEND", 23, 3}, /* Shot04 */
    {"BACKFOOT_DEFENSIVE_STRAIGHT", 21, 3}, /* Shot04b */
    {"BACKFOOT_DEFENSIVE_SPINNER", 24, 3}, /* shot05a */
    {"EDGE_FAST_01", 1, 3}, /* edge_fast_01 */
    {"EDGE_FAST_02", 2, 3}, /* edge_fast_02 */
    {"EDGE_FAST_03", 3, 3}, /* edge_fast_03 */
    {"EDGE_SPIN_01", 4, 3}, /* edge_spin_01 */
    {"EDGE_SPIN_02", 5, 3}, /* edge_spin_02 */
    {"BATPAD", 0, 3}, /* batpad */
};

size_t SV_RouteCount(void) { return sizeof(routes)/sizeof(routes[0]); }
const SV_Route *SV_RouteAt(size_t index) {
    return index<SV_RouteCount()?&routes[index]:NULL;
}
const SV_Route *SV_RouteForResource(unsigned resource,int loft) {
    unsigned mode=loft?2u:1u;
    for(size_t i=0;i<SV_RouteCount();++i)
        if(routes[i].resource==resource && (routes[i].mode_mask&mode)) return &routes[i];
    return NULL;
}
int SV_IsRouteSection(const char *section) {
    size_t n;
    if(!section) return 0;
    n=strlen(section);if(n>=3 && !strcmp(section+n-3,"_01")) n-=3;
    for(size_t i=0;i<SV_RouteCount();++i) {
        const char *name=routes[i].section;size_t m=strlen(name);
        if(m>=3 && !strcmp(name+m-3,"_01")) m-=3;
        if(n==m && !_strnicmp(section,name,n)) return 1;
    }
    return 0;
}
