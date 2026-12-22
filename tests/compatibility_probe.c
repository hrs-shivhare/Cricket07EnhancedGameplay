#include "../src/StrokeVariation/compatibility.h"
#include <stdio.h>

int main(int argc, char **argv) {
    WCHAR path[MAX_PATH];
    char hash[65], reason[256]={0};
    if(argc!=2 || !MultiByteToWideChar(CP_UTF8,0,argv[1],-1,path,MAX_PATH)) return 2;
    int identity=SV_HashExecutableFile(path,hash);
    if(identity<0) return 2;
    printf("Hash %s reference.\n",identity?"matches":"differs from");
    if(!SV_CheckNativeRoutinesFile(path,reason,sizeof(reason))) {
        printf("Rejected: %s\n",reason);
        return 1;
    }
    printf("Accepted: %u routine ranges matched.\n",(unsigned)SV_RoutineRegionCount());
    return 0;
}
