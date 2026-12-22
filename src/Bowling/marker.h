#ifndef C07_BOWLING_MARKER_H
#define C07_BOWLING_MARKER_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#define BM_THISCALL __attribute__((thiscall))
#define BM_DRAW_RVA 0x17e9a0u
#define BM_PATCH_SIZE 9u
#define BM_MATCH_RVA 0x5a48b0u
#define BM_WORLD_RVA 0x417580u
#define BM_MARKER_OFFSET 0x3bcu
typedef void (*BM_Log)(const char *);
typedef void (BM_THISCALL *BM_Draw)(BYTE *);
typedef struct BM_Context {
    BYTE *image;
    size_t image_size;
    float lead_seconds;
    BM_Draw original;
    BYTE *trampoline;
} BM_Context;
BOOL BM_Readable(const void *, size_t);
static inline DWORD BM_ReadToggle(const WCHAR *path,const WCHAR *section,const WCHAR *key,
                                  WCHAR *value,DWORD capacity) {
    DWORD n=GetPrivateProfileStringW(section,key,L"",value,capacity,path);
    return n?n:GetPrivateProfileStringW(L"BowlingMarker",key,L"1",value,capacity,path);
}
BOOL BM_Validate(BYTE *, size_t *, BM_Log);
/* Range check for an image already accepted by BM_Validate. */
BOOL BM_ImageRange(BYTE *, uint32_t, size_t, DWORD);
BOOL BM_ShouldHide(const BM_Context *, const BYTE *);
BOOL BM_Install(BM_Context *, BYTE *, float, BM_Log);
void BM_THISCALL BM_DrawHook(BYTE *);
#endif
