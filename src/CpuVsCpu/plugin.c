#include "../enhanced.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <string.h>
#include "patch.h"


static volatile LONG initialized;
static volatile LONG status;
static void *stub;

static void log_line(const char *line) { EG_Log(EG_SETTINGS, "CpuVsCpu", line); }



/* Ultimate ASI Loader invokes this AFTER LoadLibrary returns. Keep hashing,
   provider loading and patch allocation outside the Windows loader lock. */
void EG_InitCPU(void) {
    BYTE *image;
    IMAGE_DOS_HEADER *dos;
    IMAGE_NT_HEADERS32 *pe;
    if (InterlockedCompareExchange(&initialized, 1, 0)) return;
    image = (BYTE *)GetModuleHandleW(NULL);
    dos = (IMAGE_DOS_HEADER *)image;
    pe = (IMAGE_NT_HEADERS32 *)(image + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || pe->Signature != IMAGE_NT_SIGNATURE ||
        pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pe->OptionalHeader.SizeOfImage < 6606446u) {
        status = -1;
        log_line("NOT APPLIED: unsupported loaded PE image.");
        return;
    }
    if (!CpuVsCpuInstall(image, &stub)) {
        status = -2;
        log_line("NOT APPLIED: code signature conflict or memory protection/allocation failure.");
        return;
    }
    status = 1;
    log_line("APPLIED: controller Continue gate hooked at RVA 0x7AC38.");
    log_line("Play Now, tournament next match, and in-match Control Reassign accept neutral controllers.");
    log_line("APPLIED: CPU-vs-CPU automatically continues past the end-of-over summary.");
}

LONG GetCpuVsCpuStatus(void) { return InterlockedCompareExchange(&status, 0, 0); }


