#undef NDEBUG
#include "../src/StrokeVariation/body_contact.h"
#include "../src/enhanced.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum {
    CODE_RVA=0x4e000, PAGE_SIZE=0x1000,
    GATE_RVA=0x4e9e7, GATE_IMMEDIATE=6,
    LATCH_RVA=0x4e4b4, LATCH_IMMEDIATE=28
};

void EG_Log(EG_Channel channel,const char *source,const char *message) {
    (void)channel;
    (void)source;
    (void)message;
}

static void verify_branches(const BYTE *image,BOOL no_secondary,BOOL no_rewrite,BYTE *code) {
    static const BYTE gate_prologue[]={0x89,0xc8}; /* mov eax, ecx */
    static const BYTE allowed[]={0xb8,1,0,0,0,0xc3};
    static const BYTE rejected[]={0x31,0xc0,0xc3};
    memcpy(code,gate_prologue,sizeof(gate_prologue));
    memcpy(code+2,image+GATE_RVA,9);
    memcpy(code+11,allowed,sizeof(allowed));
    memcpy(code+11+0x23,rejected,sizeof(rejected));

    /* Execute the native proxy-index checks and flag write with a local flag. */
    static const BYTE latch_prologue[]={0x55,0x89,0xcd,0x83,0xec,0x14,0xc6,0x44,0x24,0x13,0};
    static const BYTE latch_epilogue[]={0x0f,0xb6,0x44,0x24,0x13,0x83,0xc4,0x14,0x5d,0xc3};
    BYTE *latch=code+0x100;
    memcpy(latch,latch_prologue,sizeof(latch_prologue));
    memcpy(latch+sizeof(latch_prologue),image+LATCH_RVA,34);
    memcpy(latch+sizeof(latch_prologue)+0x124,latch_epilogue,sizeof(latch_epilogue));
    assert(FlushInstructionCache(GetCurrentProcess(),code,PAGE_SIZE));

    int (__fastcall *can_test_body)(const void *)=(void *)code;
    int (__fastcall *sets_special_flag)(int)=(void *)latch;
    BYTE batter[0x2b0]={0};
    for(int count=0;count<=6;++count) {
        memcpy(batter+0x2ac,&count,sizeof(count));
        assert(can_test_body(batter)==(count<=(no_secondary?0:5)));
    }
    for(int proxy=0;proxy<=13;++proxy)
        assert(sets_special_flag(proxy)==(!no_rewrite && (proxy==4 || proxy==8 || proxy==11 || proxy==13)));
}

int main(int argc,char **argv) {
    assert(argc==2);
    HANDLE file=CreateFileA(argv[1],GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    HANDLE mapping=CreateFileMappingW(file,NULL,PAGE_READONLY|SEC_IMAGE,0,0,NULL);
    assert(mapping);
    const BYTE *native=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
    assert(native);
    BYTE *image=VirtualAlloc(NULL,CODE_RVA+PAGE_SIZE,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    BYTE *code=VirtualAlloc(NULL,PAGE_SIZE,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    assert(image && code);

    for(unsigned flags=0;flags<4;++flags) {
        DWORD old;
        memcpy(image+CODE_RVA,native+CODE_RVA,PAGE_SIZE);
        assert(VirtualProtect(image+CODE_RVA,PAGE_SIZE,PAGE_EXECUTE_READ,&old));
        BOOL no_secondary=(flags&1)!=0,no_rewrite=(flags&2)!=0;
        if(no_secondary) assert(EG_DisableSecondaryBatterBodyCollision(image));
        if(no_rewrite) assert(EG_DisablePostEdgeVelocityRewrite(image));
        for(unsigned i=CODE_RVA;i<CODE_RVA+PAGE_SIZE;++i) {
            BYTE expected=native[i];
            if((no_secondary && i==GATE_RVA+GATE_IMMEDIATE) || (no_rewrite && i==LATCH_RVA+LATCH_IMMEDIATE))
                expected=0;
            assert(image[i]==expected);
        }
        verify_branches(image,no_secondary,no_rewrite,code);
        assert(VirtualProtect(image+CODE_RVA,PAGE_SIZE,PAGE_READWRITE,&old));
        assert(old==PAGE_EXECUTE_READ);
    }
    memcpy(image+CODE_RVA,native+CODE_RVA,PAGE_SIZE);
    image[GATE_RVA+7]^=1;
    image[LATCH_RVA+29]^=1;
    assert(!EG_DisableSecondaryBatterBodyCollision(image));
    assert(!EG_DisablePostEdgeVelocityRewrite(image));
    assert(image[GATE_RVA+GATE_IMMEDIATE]==5 && image[LATCH_RVA+LATCH_IMMEDIATE]==1);
    VirtualFree(code,0,MEM_RELEASE);
    VirtualFree(image,0,MEM_RELEASE);
    UnmapViewOfFile(native);
    CloseHandle(mapping);
    CloseHandle(file);
    puts("PASS: all four toggle combinations, native gate/latch execution, and mismatched instructions rejected.");
    return 0;
}
