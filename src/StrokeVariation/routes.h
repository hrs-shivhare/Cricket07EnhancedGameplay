#ifndef C07_SV_ROUTES_H
#define C07_SV_ROUTES_H
#include <stddef.h>

typedef struct SV_Route {
    const char *section;
    unsigned resource;
    unsigned mode_mask; /* Normal=1, SixHit=2, either=3. */
} SV_Route;

/* Registry preserves the requested 68-section order. A section serving
 * multiple XML resources has multiple entries, with the same section name. */
size_t SV_RouteCount(void);
const SV_Route *SV_RouteAt(size_t index);
const SV_Route *SV_RouteForResource(unsigned resource, int loft);
/* Common trailing _01 aliases are recognized exactly as in SV_FindShot. */
int SV_IsRouteSection(const char *section);
#endif
