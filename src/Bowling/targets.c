#include "targets.h"
#include "targets_reference.h"
#include <float.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

static void say(BM_Log log, const char *s) { if (log) log(s); }

static BOOL parse_coordinate(const WCHAR *text, BOOL distance, float *out) {
    WCHAR *end;
    double v;
    float f;
    if (!text || !out) return FALSE;
    errno = 0;
    v = wcstod(text, &end);
    if (errno == ERANGE || end == text || !isfinite(v) || fabs(v) > FLT_MAX) return FALSE;
    while (iswspace(*end)) ++end;
    if (*end) return FALSE;
    /* Subtract in double BEFORE rounding to native float32. Rounding the INI
       distance to float first would change some original target coordinates. */
    if (distance) v = 10.06 - v;
    if (!isfinite(v) || fabs(v) > FLT_MAX) return FALSE;
    f = (float)v;
    if (!isfinite(f) || (v != 0 && f == 0)) return FALSE;
    *out = f;
    return TRUE;
}
BOOL BT_ParseCoordinate(const WCHAR *text, float *out) { return parse_coordinate(text, FALSE, out); }
BOOL BT_ParseDistance(const WCHAR *text, float *out) { return parse_coordinate(text, TRUE, out); }

static BOOL image_section(BYTE *base, DWORD rva, size_t length, DWORD flags) {
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS32 *pe = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(pe);
    for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i) {
        size_t size = s[i].Misc.VirtualSize;
        if (size < s[i].SizeOfRawData) size = s[i].SizeOfRawData;
        if (rva >= s[i].VirtualAddress && (uint64_t)rva + length <= (uint64_t)s[i].VirtualAddress + size &&
            (s[i].Characteristics & flags) == flags) {
            uintptr_t at = (uintptr_t)(base + rva), end = at + length;
            if (!BM_Readable(base + rva, length)) return FALSE;
            if (!(flags & IMAGE_SCN_MEM_EXECUTE)) return TRUE;
            while (at < end) {
                MEMORY_BASIC_INFORMATION m;
                DWORD protection;
                if (!VirtualQuery((void *)at, &m, sizeof(m))) return FALSE;
                protection = m.Protect & 0xffu;
                if (protection != PAGE_EXECUTE_READ && protection != PAGE_EXECUTE_READWRITE &&
                    protection != PAGE_EXECUTE_WRITECOPY) return FALSE;
                at = (uintptr_t)m.BaseAddress + m.RegionSize;
            }
            return TRUE;
        }
    }
    return FALSE;
}

BOOL BT_Validate(BYTE *base, BM_Log log) {
    size_t size;
    if (!BM_Validate(base, &size, log)) return FALSE;
    if (size < BT_TABLE_RVA + BT_TABLE_SIZE ||
        !image_section(base, BT_TABLE_RVA, BT_TABLE_SIZE, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE) ||
        !image_section(base, 0x168de0u, sizeof(bt_lookup), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE) ||
        !image_section(base, 0x16b810u, sizeof(bt_sample), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE) ||
        memcmp(base + 0x168de0u, bt_lookup, sizeof(bt_lookup)) ||
        memcmp(base + 0x16b810u, bt_sample, sizeof(bt_sample))) {
        say(log, "TARGETS NOT APPLIED: incompatible table section, native record lookup or target sampler.");
        return FALSE;
    }
    for (unsigned i = 0; i < BT_RECORDS; ++i) {
        uint16_t key;
        memcpy(&key, base + BT_TABLE_RVA + i*BT_STRIDE, sizeof(key));
        if (key != bt_record_keys[i]) {
            say(log, "TARGETS NOT APPLIED: native table record keys/order differ from the compatible layout.");
            return FALSE;
        }
    }
    return TRUE;
}

int BT_Apply(BYTE *base, const WCHAR *path, BM_Log log) {
    static const WCHAR *names[] = {L"X1", L"Z1", L"X2", L"Z2"};
    BYTE before[BT_TABLE_SIZE], next[BT_TABLE_SIZE];
    WCHAR value[128], section[48];
    DWORD attributes, n, old, ignored;
    unsigned valid = 0, retained = 0, changed = 0;
    BOOL distances = FALSE;
    char line[240];
    if (!path || !*path) { say(log, "TARGETS NOT APPLIED: config path unavailable."); return -1; }
    attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        say(log, "TARGETS DISABLED: Cricket07BowlingTargets.ini missing/unreadable; native rectangles retained.");
        return 0;
    }
    n = GetPrivateProfileStringW(L"BowlingTargets", L"Enabled", L"1", value, 128, path);
    if (n == 1 && value[0] == L'0') {
        say(log, "TARGETS DISABLED: Enabled=0; native rectangles retained."); return 0;
    }
    if (n != 1 || value[0] != L'1') {
        say(log, "TARGETS NOT APPLIED: Enabled must be 0 or 1."); return -1;
    }
    n = GetPrivateProfileStringW(L"BowlingTargets", L"ZCoordinates", L"Native", value, 128, path);
    if (n >= 127) {
        say(log, "TARGETS NOT APPLIED: invalid ZCoordinates."); return -1;
    }
    if (!_wcsicmp(value, L"DistanceFromWickets")) distances = TRUE;
    else if (_wcsicmp(value, L"Native")) {
        say(log, "TARGETS NOT APPLIED: ZCoordinates must be DistanceFromWickets or Native."); return -1;
    }
    if (!BT_Validate(base, log)) return -1;
    memcpy(before, base + BT_TABLE_RVA, sizeof(before));
    memcpy(next, before, sizeof(next));
    for (unsigned i = 0; i < BT_RECORDS; ++i) for (unsigned slot = 0; slot < BT_SLOTS; ++slot) {
        float rectangle[4];
        BOOL ok = TRUE;
        size_t offset = i*BT_STRIDE + 4 + slot*16;
        swprintf(section, sizeof(section)/sizeof(section[0]), L"Record_%04X_T%u", (unsigned)bt_record_keys[i], slot);
        for (unsigned j = 0; j < 4; ++j) {
            n = GetPrivateProfileStringW(section, names[j], L"", value, 128, path);
            if (!n || n >= 127 || !(distances && (j == 1 || j == 3) ?
                BT_ParseDistance(value, &rectangle[j]) : BT_ParseCoordinate(value, &rectangle[j]))) { ok = FALSE; break; }
        }
        /* Native sampling subtracts endpoints: reject otherwise-finite pairs that overflow that subtraction. */
        if (ok && (!isfinite(rectangle[2] - rectangle[0]) || !isfinite(rectangle[3] - rectangle[1]))) ok = FALSE;
        if (!ok) {
            ++retained;
            snprintf(line, sizeof(line), "WARNING: Record_%04X_T%u missing/invalid coordinates; this entire rectangle retains executable values.",
                     (unsigned)bt_record_keys[i], slot);
            say(log, line);
            continue;
        }
        ++valid;
        if (memcmp(before + offset, rectangle, sizeof(rectangle))) ++changed;
        memcpy(next + offset, rectangle, sizeof(rectangle));
    }
    if (changed) {
        /* Loader initialization only, before interactive play; no per-delivery writes or hooks. */
        if (memcmp(base + BT_TABLE_RVA, before, sizeof(before)) ||
            !VirtualProtect(base + BT_TABLE_RVA, BT_TABLE_SIZE, PAGE_READWRITE, &old)) {
            say(log, "TARGETS NOT APPLIED: table changed during initialization or memory protection failed."); return -1;
        }
        memcpy(base + BT_TABLE_RVA, next, sizeof(next));
        if (!VirtualProtect(base + BT_TABLE_RVA, BT_TABLE_SIZE, old, &ignored)) {
            memcpy(base + BT_TABLE_RVA, before, sizeof(before));
            VirtualProtect(base + BT_TABLE_RVA, BT_TABLE_SIZE, old, &ignored);
            say(log, "TARGETS NOT APPLIED: protection restoration failed; original rectangle bytes restored."); return -1;
        }
    }
    snprintf(line, sizeof(line), "TARGETS APPLIED: %u/64 configured, %u retained, %u changed; Z=%s; no added handedness conversion.",
             valid, retained, changed, distances ? "distance from 10.06m (native Z=10.06-distance)" : "native coordinates");
    say(log, line);
    return 1;
}
