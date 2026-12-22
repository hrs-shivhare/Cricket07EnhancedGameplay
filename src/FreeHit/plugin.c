#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "patch.h"

static volatile LONG initialized, status;

static void log_line(const char *line) { EG_Log(EG_SETTINGS, "FreeHit", line); }

/* Diagnostic only: acceptance depends on mapped PE and routine signatures. */


void EG_InitFreeHit(void) {
    if (InterlockedCompareExchange(&initialized, 1, 0)) return;
    if (!FH_Install((BYTE *)GetModuleHandleW(NULL), log_line)) {
        InterlockedExchange(&status, -1);
        return;
    }
    InterlockedExchange(&status, 1);
}

LONG GetFreeHitStatus(void) { return InterlockedCompareExchange(&status, 0, 0); }


