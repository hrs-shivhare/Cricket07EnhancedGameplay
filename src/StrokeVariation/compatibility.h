#ifndef C07_SV_COMPATIBILITY_H
#define C07_SV_COMPATIBILITY_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>

/* Hash result: 1 = reference, 0 = different, -1 = unreadable/hash failure.
 * A mismatch is advisory; it never authorizes bypassing native checks. */
int SV_HashExecutableFile(const WCHAR *path, char hex_digest[65]);
int SV_CheckImageLayout(const BYTE *image, char *error, size_t capacity);
/* Verifies every retained routine-body range in the LOADED image, before hooks.
 * Hook-site/continuation checks in SV_InstallHooks remain mandatory afterward. */
int SV_CheckNativeRoutines(const BYTE *image, char *error, size_t capacity);
int SV_CheckNativeRoutinesFile(const WCHAR *path, char *error, size_t capacity);
size_t SV_RoutineRegionCount(void);
#endif
