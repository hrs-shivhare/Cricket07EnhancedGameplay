#ifdef NDEBUG
#undef NDEBUG
#endif
/* Free Hit guard validation with a guard call already hooked by another ASI
   (for example Cricket 07 Reborn's DRS "hold LBW out" hook). Links patch.c once. */
#include "../src/FreeHit/patch.c"
#include <assert.h>

#define IMAGE_SPAN 0x200000u
#define GETTER_VA 0x595360u

static struct { IMAGE_NT_HEADERS32 nt; IMAGE_SECTION_HEADER text; } headers;
static char last[512];
static int lines;

static void capture(const char *line) {
    snprintf(last, sizeof(last), "%s", line);
    ++lines;
}

static const FH_Signature *find(const char *name) {
    for (size_t i = 0; i < sizeof(fh_signatures) / sizeof(fh_signatures[0]); ++i)
        if (!strcmp(fh_signatures[i].name, name)) return &fh_signatures[i];
    assert(!"signature missing");
    return NULL;
}

static void place(BYTE *base, const FH_Signature *s) { memcpy(base + s->rva, s->bytes, s->size); }

static void redirect(BYTE *base, const FH_Signature *s, uintptr_t target) {
    int32_t displacement = (int32_t)(target - ((uintptr_t)base + s->rva + 5));
    memcpy(base + s->rva + 1, &displacement, sizeof(displacement));
}

static BOOL check(const FH_Image *image, const FH_Signature *s) {
    lines = 0;
    last[0] = 0;
    return signature(image, s, capture);
}

static void __cdecl own_function(void) {}

int main(void) {
    FH_Image image;
    BYTE *base = VirtualAlloc(NULL, IMAGE_SPAN, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    const FH_Signature *lbw = find("LBW free-hit guard"), *release = find("bowler-release caller and manager argument");
    uintptr_t foreign = (uintptr_t)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Sleep");
    BYTE *loose = VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    unsigned hooked = 0;
    assert(base && loose && foreign);

    /* Every hookable guard natively calls the delivery-manager getter, and only guards are hookable. */
    for (size_t i = 0; i < sizeof(fh_signatures) / sizeof(fh_signatures[0]); ++i) {
        const FH_Signature *s = &fh_signatures[i];
        int32_t displacement;
        if (!s->hooked_call) continue;
        ++hooked;
        assert(s->bytes[0] == 0xe8 && s->size > 5 && strstr(s->name, "free-hit guard"));
        memcpy(&displacement, s->bytes + 1, sizeof(displacement));
        assert(FH_REFERENCE_BASE + s->rva + 5 + (uint32_t)displacement == GETTER_VA);
    }
    assert(hooked == 6 && !release->hooked_call);

    headers.nt.FileHeader.NumberOfSections = 1;
    headers.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
    headers.text.VirtualAddress = 0x1000;
    headers.text.Misc.VirtualSize = IMAGE_SPAN - 0x1000;
    headers.text.Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
    assert((void *)IMAGE_FIRST_SECTION(&headers.nt) == (void *)&headers.text);
    image.base = base;
    image.size = IMAGE_SPAN;
    image.pe = &headers.nt;

    /* 1. Native bytes: accepted silently. */
    place(base, lbw);
    assert(check(&image, lbw) && lines == 0);

    /* 2. Call redirected into another loaded module, tail unchanged: accepted and named. */
    redirect(base, lbw, foreign);
    assert(check(&image, lbw) && lines == 1);
    assert(strstr(last, "LBW free-hit guard: call hooked by ") && strstr(last, "; accepted."));
    assert(strstr(last, "KERNEL32") || strstr(last, "kernel32"));
    printf("logged: %s\n", last);

    /* 3. Redirected call with a changed tail: refused. */
    base[lbw->rva + 13] ^= 0x01; /* jne displacement */
    assert(!check(&image, lbw) && strstr(last, "NOT APPLIED") && strstr(last, "differs"));
    base[lbw->rva + 13] ^= 0x01;
    base[lbw->rva + 6] = 0xb9; /* cmp operand */
    assert(!check(&image, lbw) && strstr(last, "NOT APPLIED"));
    place(base, lbw);

    /* 4. Call target inside the executable but not the getter: refused. */
    redirect(base, lbw, (uintptr_t)base + 0x195370u);
    assert(!check(&image, lbw) && strstr(last, "inside the executable"));

    /* 5. Call target in this module (the plugin itself): refused. */
    redirect(base, lbw, (uintptr_t)&own_function);
    assert(!check(&image, lbw) && strstr(last, "not executable code of another loaded module"));

    /* 6. Call target in executable memory outside any module: refused. */
    redirect(base, lbw, (uintptr_t)loose);
    assert(!check(&image, lbw) && strstr(last, "not executable code of another loaded module"));

    /* 7. Non-guard call signatures stay strict even when redirected to another module. */
    place(base, release);
    assert(check(&image, release) && lines == 0);
    redirect(base, release, foreign);
    assert(!check(&image, release) && strstr(last, "differs"));

    /* 8. A guard replaced by something other than a call stays strict. */
    place(base, lbw);
    base[lbw->rva] = 0xe9;
    redirect(base, lbw, foreign);
    assert(!check(&image, lbw) && strstr(last, "differs"));

    VirtualFree(loose, 0, MEM_RELEASE);
    VirtualFree(base, 0, MEM_RELEASE);
    puts("free_hit_hooked_guard_test: all checks passed");
    return 0;
}
