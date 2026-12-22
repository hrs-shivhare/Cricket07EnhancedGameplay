#define _CRT_SECURE_NO_WARNINGS
#include "compatibility.h"
#include <wincrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct SV_RoutineRegion {
    uint32_t va;
    DWORD length;
    BYTE sha256[32];
    const char *name;
} SV_RoutineRegion;
#include "compatibility_regions.h"

static const BYTE reference_sha[32]={
    0xd7,0x76,0xdb,0xa0,0xcc,0x50,0x6b,0x96,0x8f,0x7d,0x22,0x8e,0x03,0x6c,0xf4,0x2a,
    0xeb,0x4a,0xbe,0x45,0xa8,0xd1,0xad,0x0d,0x72,0x26,0xcd,0xeb,0xf9,0x15,0x53,0xa2
};
static int message(char *error,size_t capacity,const char *text) {
    if(error && capacity) snprintf(error,capacity,"%s",text);
    return 0;
}
static int readable_region(const void *pointer,size_t length) {
    uintptr_t pos=(uintptr_t)pointer,end=pos+length;
    MEMORY_BASIC_INFORMATION m;
    if(!pos || end<pos) return 0;
    while(pos<end) {
        uintptr_t next;
        if(!VirtualQuery((void *)pos,&m,sizeof(m)) || m.State!=MEM_COMMIT ||
           (m.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return 0;
        next=(uintptr_t)m.BaseAddress+m.RegionSize;
        if(next<=pos) return 0;
        pos=next;
    }
    return 1;
}
int SV_HashExecutableFile(const WCHAR *path,char hex_digest[65]) {
    BYTE buffer[16384],digest[32];DWORD n,size=32;
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;HANDLE file;int result=-1;
    static const char hex[]="0123456789abcdef";
    if(hex_digest) hex_digest[0]=0;
    if(!path) return -1;
    file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                     NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) return -1;
    if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) ||
       !CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)) goto done;
    for(;;) {
        if(!ReadFile(file,buffer,sizeof(buffer),&n,NULL)) goto done;
        if(!n) break;
        if(!CryptHashData(hash,buffer,n,0)) goto done;
    }
    if(!CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0) || size!=32) goto done;
    if(hex_digest) {
        for(unsigned i=0;i<32;++i) {hex_digest[2*i]=hex[digest[i]>>4];hex_digest[2*i+1]=hex[digest[i]&15];}
        hex_digest[64]=0;
    }
    result=memcmp(digest,reference_sha,32)?0:1;
done:
    if(hash) CryptDestroyHash(hash);
    if(provider) CryptReleaseContext(provider,0);
    CloseHandle(file);return result;
}
int SV_CheckImageLayout(const BYTE *image,char *error,size_t capacity) {
    const IMAGE_DOS_HEADER *dos;
    const IMAGE_NT_HEADERS32 *pe;
    if(!readable_region(image,sizeof(*dos))) return message(error,capacity,"unreadable DOS header");
    dos=(const IMAGE_DOS_HEADER *)image;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<(LONG)sizeof(*dos) ||
       dos->e_lfanew>0x100000) return message(error,capacity,"invalid DOS/PE header offset");
    pe=(const IMAGE_NT_HEADERS32 *)(image+dos->e_lfanew);
    if(!readable_region(pe,sizeof(*pe)) || pe->Signature!=IMAGE_NT_SIGNATURE ||
       pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       pe->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32) ||
       pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
       pe->OptionalHeader.ImageBase!=0x400000u || pe->OptionalHeader.SizeOfImage<6606446u)
        return message(error,capacity,"unsupported x86 PE layout/image base or image too small");
    if(error && capacity) *error=0;
    return 1;
}
size_t SV_RoutineRegionCount(void) {return sizeof(sv_routine_regions)/sizeof(sv_routine_regions[0]);}
int SV_CheckNativeRoutinesFile(const WCHAR *path,char *error,size_t capacity) {
    HANDLE file=INVALID_HANDLE_VALUE,map=NULL; BYTE *raw=NULL,*image=NULL; int ok=0;
    LARGE_INTEGER size; const IMAGE_DOS_HEADER *dos; const IMAGE_NT_HEADERS32 *pe;
    const IMAGE_SECTION_HEADER *sections; size_t section_offset;
    if(!path) return message(error,capacity,"missing executable path");
    file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(file==INVALID_HANDLE_VALUE) return message(error,capacity,"cannot open executable for routine verification");
    if(!GetFileSizeEx(file,&size) || size.QuadPart<sizeof(IMAGE_DOS_HEADER) || size.QuadPart>0x7fffffff) goto done;
    map=CreateFileMappingW(file,NULL,PAGE_READONLY,0,0,NULL);if(!map) goto done;
    raw=MapViewOfFile(map,FILE_MAP_READ,0,0,0);if(!raw) goto done;
    dos=(const IMAGE_DOS_HEADER *)raw;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<(LONG)sizeof(*dos) || dos->e_lfanew>0x100000 ||
       (uint64_t)dos->e_lfanew+sizeof(*pe)>(uint64_t)size.QuadPart) goto done;
    pe=(const IMAGE_NT_HEADERS32 *)(raw+dos->e_lfanew);
    if(pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       pe->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32) ||
       pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC || pe->OptionalHeader.ImageBase!=0x400000 ||
       pe->OptionalHeader.SizeOfImage<6606446u || pe->OptionalHeader.SizeOfImage>0x10000000u ||
       pe->OptionalHeader.SizeOfHeaders>(uint64_t)size.QuadPart || pe->OptionalHeader.SizeOfHeaders>pe->OptionalHeader.SizeOfImage) goto done;
    section_offset=(size_t)dos->e_lfanew+sizeof(DWORD)+sizeof(IMAGE_FILE_HEADER)+pe->FileHeader.SizeOfOptionalHeader;
    if(section_offset+(size_t)pe->FileHeader.NumberOfSections*sizeof(*sections)>(uint64_t)size.QuadPart) goto done;
    sections=(const IMAGE_SECTION_HEADER *)(raw+section_offset);
    image=VirtualAlloc(NULL,pe->OptionalHeader.SizeOfImage,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!image) goto done;
    memcpy(image,raw,pe->OptionalHeader.SizeOfHeaders);
    for(unsigned i=0;i<pe->FileHeader.NumberOfSections;++i) {
        DWORD count=sections[i].SizeOfRawData,va=sections[i].VirtualAddress,offset=sections[i].PointerToRawData;
        if((uint64_t)offset+count>(uint64_t)size.QuadPart || va>=pe->OptionalHeader.SizeOfImage) goto done;
        if(count>pe->OptionalHeader.SizeOfImage-va) count=pe->OptionalHeader.SizeOfImage-va;
        memcpy(image+va,raw+offset,count);
    }
    ok=SV_CheckNativeRoutines(image,error,capacity);
done:
    if(!ok && error && capacity && !*error) snprintf(error,capacity,"invalid or unreadable executable file");
    if(image) VirtualFree(image,0,MEM_RELEASE);
    if(raw) UnmapViewOfFile(raw);
    if(map) CloseHandle(map);
    if(file!=INVALID_HANDLE_VALUE) CloseHandle(file);
    return ok;
}
int SV_CheckNativeRoutines(const BYTE *image,char *error,size_t capacity) {
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;int result=0;
    if(!SV_CheckImageLayout(image,error,capacity)) return 0;
    if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))
        return message(error,capacity,"cannot initialize routine SHA-256 verifier");
    for(size_t i=0;i<SV_RoutineRegionCount();++i) {
        const SV_RoutineRegion *region=&sv_routine_regions[i];
        const BYTE *at=image+(region->va-0x400000u);
        BYTE digest[32];DWORD size=32;
        if(!readable_region(at,region->length)) {
            if(error && capacity) snprintf(error,capacity,"unreadable routine at 0x%08lx (%s)",(unsigned long)region->va,region->name);
            goto done;
        }
        if(!CryptCreateHash(provider,CALG_SHA_256,0,0,&hash) ||
           !CryptHashData(hash,at,region->length,0) ||
           !CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0) || size!=32) {
            message(error,capacity,"routine SHA-256 calculation failed");goto done;
        }
        CryptDestroyHash(hash);hash=0;
        if(memcmp(digest,region->sha256,32)) {
            if(error && capacity) snprintf(error,capacity,"routine signature mismatch at 0x%08lx (%s)",(unsigned long)region->va,region->name);
            goto done;
        }
    }
    if(error && capacity) *error=0;
    result=1;
done:
    if(hash) CryptDestroyHash(hash);
    CryptReleaseContext(provider,0);return result;
}
