#include "body_contact.h"
#include "../enhanced.h"
#include <string.h>

static BOOL clear_immediate(BYTE *site,const BYTE *expected,size_t length,
                            unsigned offset,const char *feature) {
    BYTE *operand=site+offset;
    DWORD protection,ignored;
    HANDLE process=GetCurrentProcess();
    if(memcmp(site,expected,length) ||
       !VirtualProtect(operand,1,PAGE_EXECUTE_READWRITE,&protection)) {
        EG_Log(EG_SETTINGS,feature,"NOT APPLIED. Live instruction signature or code-page protection check failed.");
        return FALSE;
    }
    *operand=0;
    if(!FlushInstructionCache(process,operand,1) ||
       !VirtualProtect(operand,1,protection,&ignored)) {
        *operand=expected[offset];
        FlushInstructionCache(process,operand,1);
        VirtualProtect(operand,1,protection,&ignored);
        EG_Log(EG_SETTINGS,feature,"NOT APPLIED. Could not finalize the change. Restored the native instruction.");
        return FALSE;
    }
    EG_Log(EG_SETTINGS,feature,"APPLIED.");
    return TRUE;
}

BOOL EG_DisableSecondaryBatterBodyCollision(BYTE *image) {
    static const BYTE gate[]={
        0x83,0xb8,0xac,0x02,0x00,0x00,0x05, /* cmp dword ptr [eax+2AC],5 */
        0x7f,0x23,                          /* jg native cleanup/continue scan */
        0x6a,0x01,0x8d,0x44,0x24,0x68,0x50,0x6a,0x0d
    };
    /* Lower the allowed contact count to zero before the batter capsule test.
       The scanner can still handle first contact and scan the other actors. */
    return clear_immediate(image+0x4e9e7,gate,sizeof(gate),6,"SecondaryBatterBodyCollision");
}

BOOL EG_DisablePostEdgeVelocityRewrite(BYTE *image) {
    static const BYTE latch[]={
        0x83,0xfd,0x0b,0x74,0x13,0x83,0xfd,0x0d,0x74,0x0e,0x83,0xfd,0x08,0x74,0x09,
        0x83,0xfd,0x04,0x0f,0x85,0x0c,0x01,0x00,0x00,
        0xc6,0x44,0x24,0x13,0x01, /* mov byte ptr [esp+13],1 */
        0xe9,0x02,0x01,0x00,0x00
    };
    /* Leave the special-overlap flag clear. The scan keeps searching and can
       still apply a normal response for an incoming contact. */
    return clear_immediate(image+0x4e4b4,latch,sizeof(latch),28,"PostEdgeVelocityRewrite");
}
