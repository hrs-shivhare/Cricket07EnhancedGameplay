#include "ball_length.h"
#include "../enhanced.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

#define BALL_LENGTH_RVA 0x0014fa00u

enum { SHORT_BOUND, GOOD_BOUND, FULL_BOUND, BOUND_COUNT };
static const double stump_z=10.06;
static const struct {
    const WCHAR *key;
    const WCHAR *default_text;
    unsigned operand_offset;
} boundaries[BOUND_COUNT]={
    {L"CpuBallLengthShort",L"7.5",0x4f},
    {L"CpuBallLengthGood", L"5.5",0x3a},
    {L"CpuBallLengthFull", L"1.0",0x25},
};

/* The x87 comparisons read these four-byte values for the life of the ASI. */
static float cutoffs[BOUND_COUNT];

static BOOL read_cutoffs(const WCHAR *settings,float result[BOUND_COUNT]) {
    double distance[BOUND_COUNT];
    for(unsigned i=0;i<BOUND_COUNT;++i) {
        WCHAR value[64],*end;
        DWORD length=GetPrivateProfileStringW(L"Gameplay",boundaries[i].key,
            boundaries[i].default_text,value,64,settings);
        if(length==63) return FALSE;
        distance[i]=wcstod(value,&end);
        if(end==value) return FALSE;
        while(iswspace(*end)) ++end;
        if(*end || !(distance[i]>=0.0 && distance[i]<=stump_z)) return FALSE;
        result[i]=(float)(stump_z-distance[i]);
    }
    return result[SHORT_BOUND]<result[GOOD_BOUND] && result[GOOD_BOUND]<result[FULL_BOUND];
}

BOOL EG_InstallBallLength(BYTE *image,const WCHAR *settings) {
    static const BYTE expected[]={
        0xe8,0xbb,0x50,0x05,0x00,0x8b,0x40,0x78,0x8b,0x88,0xf8,0x02,0x00,0x00,
        0xd9,0x41,0x48,0x83,0xc1,0x48,0xd9,0xe0,0xd8,0x11,0xdf,0xe0,0xf6,0xc4,
        0x05,0x7a,0x04,0xdd,0xd8,0xd9,0x01,
        0xd8,0x15,0x58,0x93,0x78,0x00,0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x08,0xdd,
        0xd8,0xb8,0x06,0x00,0x00,0x00,0xc3,
        0xd8,0x15,0x70,0x93,0x78,0x00,0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x08,0xdd,
        0xd8,0xb8,0x02,0x00,0x00,0x00,0xc3,
        0xd8,0x1d,0x7c,0x93,0x78,0x00,0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x06,0xb8,
        0x01,0x00,0x00,0x00,0xc3,0x33,0xc0,0xc3
    };
    BYTE *routine=image+BALL_LENGTH_RVA;
    DWORD protection,ignored;
    float configured[BOUND_COUNT];
    char line[160];

    if(!read_cutoffs(settings,configured)) {
        for(unsigned i=0;i<BOUND_COUNT;++i)
            configured[i]=(float)(stump_z-wcstod(boundaries[i].default_text,NULL));
        EG_Log(EG_SETTINGS,"BallLength","Invalid settings. Using 7.5, 5.5 and 1.0 m. Require 0 <= Full < Good < Short <= 10.06.");
    }
    if(memcmp(routine,expected,sizeof(expected)) ||
       !VirtualProtect(routine,sizeof(expected),PAGE_EXECUTE_READWRITE,&protection)) {
        EG_Log(EG_SETTINGS,"BallLength","NOT APPLIED. Live classifier signature or memory protection check failed.");
        return FALSE;
    }

    /* Redirect only the classifier's operands. Other users of the original
       constants and the native shot-candidate scores keep their own values. */
    memcpy(cutoffs,configured,sizeof(cutoffs));
    for(unsigned i=0;i<BOUND_COUNT;++i) {
        uint32_t address=(uint32_t)(uintptr_t)&cutoffs[i];
        memcpy(routine+boundaries[i].operand_offset,&address,sizeof(address));
    }
    if(!FlushInstructionCache(GetCurrentProcess(),routine,sizeof(expected)) ||
       !VirtualProtect(routine,sizeof(expected),protection,&ignored)) {
        memcpy(routine,expected,sizeof(expected));
        FlushInstructionCache(GetCurrentProcess(),routine,sizeof(expected));
        VirtualProtect(routine,sizeof(expected),protection,&ignored);
        EG_Log(EG_SETTINGS,"BallLength","NOT APPLIED. Could not finalize the classifier changes.");
        return FALSE;
    }
    snprintf(line,sizeof(line),"APPLIED. Target |z| boundaries in metres: Short <= %.7g, Good <= %.7g, Full <= %.7g; above Full is Very Full.",
        cutoffs[SHORT_BOUND],cutoffs[GOOD_BOUND],cutoffs[FULL_BOUND]);
    EG_Log(EG_SETTINGS,"BallLength",line);
    return TRUE;
}
