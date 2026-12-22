#ifndef C07_SV_CONFIG_H
#define C07_SV_CONFIG_H
#include <stddef.h>
#include <wchar.h>
#include "variation.h"
#define SV_MAX_SHOTS 74

typedef struct SV_Shot {
    char name[96];
    SV_Anchors anchors;
    /* Logical file order: VeryEarly, Early, Ideal, Late, VeryLate. */
    unsigned fields[5];
} SV_Shot;

typedef struct SV_Config {
    SV_Shot shots[SV_MAX_SHOTS];
    size_t count;
} SV_Config;

/* Loads VeryEarly.ini, Early.ini, Ideal.ini, Late.ini and VeryLate.ini
   from directory. All zone files must contain the same
   shot sections in the same order. Failure leaves *out untouched. */
int SV_LoadConfig(const wchar_t *directory, SV_Config *out,
                  char *error, size_t error_size);
/* Common trailing _01 aliases match; other suffixes remain distinct. */
const SV_Shot *SV_FindShot(const SV_Config *config, const char *native_name);
#endif
