#undef NDEBUG
#include "../src/StrokeVariation/ball_length.h"
#include "../src/enhanced.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    CLASSIFIER_RVA=0x14fa00, CLASSIFIER_SIZE=99, MATCH_RVA=0x150d90, MATCH_SIZE=0x88,
    STATE_GETTER_RVA=0x1a4ac0, SAF_GETTER_RVA=0x164be0, PARTIAL_TEST_RVA=0x14e2f0
};

static unsigned invalid_settings;
void EG_Log(EG_Channel channel,const char *source,const char *message) {
    assert(channel==EG_SETTINGS && !strcmp(source,"BallLength"));
    if(strstr(message,"Invalid settings")) ++invalid_settings;
}

static void return_constant(BYTE *entry,uintptr_t value) {
    entry[0]=0xb8; /* mov eax, value */
    uint32_t immediate=(uint32_t)value;
    memcpy(entry+1,&immediate,sizeof(immediate));
    entry[5]=0xc3;
}

static BOOL in_operand(unsigned index) {
    return (index>=0x25 && index<0x29) || (index>=0x3a && index<0x3e) ||
           (index>=0x4f && index<0x53);
}

typedef int (__cdecl *Classify)(void);
typedef BYTE (__thiscall *Match)(void *self,void *shot);

int main(int argc,char **argv) {
    assert(argc==2);
    HANDLE file=CreateFileA(argv[1],GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    HANDLE mapping=CreateFileMappingW(file,NULL,PAGE_READONLY|SEC_IMAGE,0,0,NULL);
    assert(mapping);
    const BYTE *disk=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
    assert(disk);
    BYTE *image=VirtualAlloc(NULL,STATE_GETTER_RVA+6,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    assert(image);
    BYTE *classifier=image+CLASSIFIER_RVA;
    memcpy(image+MATCH_RVA,disk+MATCH_RVA,MATCH_SIZE);
    BYTE game[0x7c]={0},ball[0x2fc]={0},target[0x4c]={0},saf[0x40]={0},shot[12]={0};
    BYTE *ball_pointer=ball,*target_pointer=target;
    memcpy(game+0x78,&ball_pointer,sizeof(ball_pointer));
    memcpy(ball+0x2f8,&target_pointer,sizeof(target_pointer));
    return_constant(image+STATE_GETTER_RVA,(uintptr_t)game);
    return_constant(image+SAF_GETTER_RVA,(uintptr_t)saf);
    return_constant(image+PARTIAL_TEST_RVA,1);

    WCHAR folder[MAX_PATH],ini[MAX_PATH];
    DWORD folder_len=GetTempPathW(MAX_PATH,folder);
    assert(folder_len>0 && folder_len<MAX_PATH && GetTempFileNameW(folder,L"c07",0,ini));
    const float native_cutoffs[][3]={{2.56f,4.56f,9.06f},{2.06f,4.06f,8.56f},{2.56f,4.56f,9.06f}};
    const int categories[]={0,1,2,6};
    static const BYTE results[7][4]={
        {100,0,0,0}, {50,100,0,0}, {0,0,100,50}, {100,100,100,100},
        {0,100,100,0}, {100,100,0,0}, {0,0,0,100}
    };
    Classify classify=(Classify)classifier;
    Match match=(Match)(image+MATCH_RVA);
    for(unsigned scenario=0;scenario<3;++scenario) {
        if(scenario) {
            assert(WritePrivateProfileStringW(L"Gameplay",L"CpuBallLengthShort",scenario==1?L"8.0":L"5.5",ini));
            assert(WritePrivateProfileStringW(L"Gameplay",L"CpuBallLengthGood",L"6.0",ini));
            assert(WritePrivateProfileStringW(L"Gameplay",L"CpuBallLengthFull",L"1.5",ini));
        }
        memcpy(classifier,disk+CLASSIFIER_RVA,CLASSIFIER_SIZE);
        classifier[0]^=1;
        assert(!EG_InstallBallLength(image,ini));
        classifier[0]^=1;
        assert(EG_InstallBallLength(image,ini));
        for(unsigned i=0;i<CLASSIFIER_SIZE;++i) {
            if(!in_operand(i)) assert(classifier[i]==disk[CLASSIFIER_RVA+i]);
        }
        assert(!memcmp(image+MATCH_RVA,disk+MATCH_RVA,MATCH_SIZE));
        assert(FlushInstructionCache(GetCurrentProcess(),image,STATE_GETTER_RVA+6));

        for(unsigned j=0;j<3;++j) {
            float limit=native_cutoffs[scenario][j];
            float around[]={nextafterf(limit,0),limit,nextafterf(limit,INFINITY)};
            for(unsigned k=0;k<3;++k) {
                for(int sign=-1;sign<=1;sign+=2) {
                    float z=sign*around[k];
                    memcpy(target+0x48,&z,sizeof(z));
                    unsigned category=j+(k==2);
                    assert(classify()==categories[category]);
                    for(unsigned row=0;row<7;++row) {
                        memcpy(saf+0x3c,&row,sizeof(row));
                        assert(match(NULL,shot)==results[row][category]);
                    }
                }
            }
        }
    }
    assert(invalid_settings==2); /* Logged for the rejected and accepted install of invalid settings. */
    DeleteFileW(ini);
    VirtualFree(image,0,MEM_RELEASE);
    UnmapViewOfFile(disk);
    CloseHandle(mapping);
    CloseHandle(file);
    puts("PASS: native x87 classifier with default/custom/invalid settings, inclusive boundaries at both ends, wildcard/groups and partial matches.");
    return 0;
}
