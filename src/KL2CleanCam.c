/*
 * KL2CleanCam.asi - Kane & Lynch 2: Dog Days (Steam/GOG v1.2)
 * Removes the "camcorder" post effects, camera shake and chromatic aberration,
 * and adds an FOV multiplier.
 *
 * Load with an ASI loader (Ultimate ASI Loader, bundled with KL2Fix). KL2Fix
 * also disables Steam CEG, which otherwise objects to patched game code.
 * Approach to shader replacement and the addresses of the camcorder shader and
 * CA constants are based on KL2Fix by Tervel1337 (MIT licence).
 *
 * Settings are read from KL2CleanCam.ini next to this file.
 */
typedef unsigned long DWORD;
typedef int BOOL;
typedef void *HMODULE;

__declspec(dllimport) BOOL __stdcall VirtualProtect(void *, unsigned long, DWORD, DWORD *);
__declspec(dllimport) unsigned int __stdcall GetPrivateProfileIntA(const char *, const char *, int, const char *);
__declspec(dllimport) DWORD __stdcall GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
__declspec(dllimport) DWORD __stdcall GetModuleFileNameA(HMODULE, char *, DWORD);

#include "passthrough.h"
#include "extra_shaders.h"
#include "more_shaders.h"

/* ---- tiny CRT replacements (no C runtime is linked) ---- */
void *memcpy(void *d, const void *s, unsigned n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned n) { unsigned char *a = d; while (n--) *a++ = (unsigned char)c; return d; }
int _fltused = 0;

static int same(unsigned addr, const unsigned char *exp, unsigned n) {
    const unsigned char *p = (const unsigned char *)addr;
    for (unsigned i = 0; i < n; i++) if (p[i] != exp[i]) return 0;
    return 1;
}
static void write_mem(unsigned addr, const void *src, unsigned n) {
    DWORD old;
    VirtualProtect((void *)addr, n, 0x40 /*PAGE_EXECUTE_READWRITE*/, &old);
    memcpy((void *)addr, src, n);
    VirtualProtect((void *)addr, n, old, &old);
}
static void write_u8(unsigned addr, unsigned char v) { write_mem(addr, &v, 1); }
static void write_u32(unsigned addr, unsigned v) { write_mem(addr, &v, 4); }
static void write_call(unsigned at, void *target) {
    unsigned char buf[5]; unsigned rel = (unsigned)target - (at + 5);
    buf[0] = 0xE8; memcpy(buf + 1, &rel, 4); write_mem(at, buf, 5);
}

static double parse_double(const char *s, double def) {
    double v = 0, frac = 0.1; int any = 0, neg = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s++ - '0'); any = 1; }
    if (*s == '.' || *s == ',') { s++; while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * frac; frac *= 0.1; any = 1; } }
    return any ? (neg ? -v : v) : def;
}

/* ---- settings ---- */
static int  cfgNoCamcorder = 1, cfgNoShake = 1, cfgNoCA = 1, cfgNoFlares = 1, cfgNoStreaks = 1,
            cfgCleanGrade = 1, cfgKeepGrading = 0, cfgKeepBloom = 0, cfgNoDroplets = 1, cfgNoVideoEdge = 1, cfgNoTimecode = 1;
double g_halfFov = 0.5;                 /* referenced by patched game code */
void  *g_origCreateShader = (void *)0x0047C040;

/* ---- chromatic aberration: zero its strength before it reaches the GPU ---- */
typedef void (__cdecl *SetPSConstF_t)(int, float *, int);
static void __cdecl NoCA(int reg, float *d, int n) {
    d[0] = 0.0f; d[1] = 0.0f; d[3] = 0.0f;
    ((SetPSConstF_t)0x006985E0)(reg, d, n);
}

/* Runs on the first creation of the camcorder shader, i.e. after every ASI
   (including KL2Fix) has loaded, so these patches win over anything earlier. */
static int lateDone = 0;
static void late_patches(void) {
    static const unsigned char caCall[] = { 0xE8 };
    if (lateDone) return; lateDone = 1;
    if (cfgNoCA && same(0x00611B1A, caCall, 1)) write_call(0x00611B1A, (void *)NoCA);
}

/* args[0] = shader bytecode pointer, args[1] = size */
void __cdecl OnCreateCamcorderShader(void **args) {
    late_patches();
    if (cfgNoCamcorder) {
        args[0] = (void *)PassthroughPS;
        args[1] = (void *)sizeof(PassthroughPS);
    }
}

/* replaces "call 0x47C040" at 0x4167FD; ecx = shader object (thiscall) */
__attribute__((naked)) void CreateShaderStub(void) {
    __asm__ volatile(
        "pushl %ecx\n\t"
        "leal 8(%esp), %eax\n\t"
        "pushl %eax\n\t"
        "call _OnCreateCamcorderShader\n\t"
        "addl $4, %esp\n\t"
        "popl %ecx\n\t"
        "jmp *_g_origCreateShader\n\t");
}

static void replace_shader(unsigned at, unsigned origSize, unsigned origPtr, const unsigned char *ps, unsigned size) {
    unsigned char sig[12] = { 0x68, 0, 0, 0, 0, 0x68, 0, 0, 0, 0, 0x8B, 0xC8 };
    memcpy(sig + 1, &origSize, 4); memcpy(sig + 6, &origPtr, 4);
    if (!same(at, sig, sizeof(sig))) return;
    write_u32(at + 1, size);
    write_u32(at + 6, (unsigned)ps);
}

static void install(HMODULE self) {
    char ini[520]; char buf[64];
    DWORD n = GetModuleFileNameA(self, ini, 512);
    while (n > 0 && ini[n - 1] != '.' && ini[n - 1] != '\\') n--;
    if (n > 0 && ini[n - 1] == '.') { ini[n] = 'i'; ini[n + 1] = 'n'; ini[n + 2] = 'i'; ini[n + 3] = 0; }
    else { memcpy(ini, ".\\KL2CleanCam.ini", 18); }

    cfgNoCamcorder = GetPrivateProfileIntA("KL2CleanCam", "RemoveCamcorderFilter", 1, ini);
    cfgNoShake     = GetPrivateProfileIntA("KL2CleanCam", "RemoveCameraShake", 1, ini);
    cfgNoCA        = GetPrivateProfileIntA("KL2CleanCam", "RemoveChromaticAberration", 1, ini);
    cfgNoFlares    = GetPrivateProfileIntA("KL2CleanCam", "RemoveLensFlares", 1, ini);
    cfgNoStreaks   = GetPrivateProfileIntA("KL2CleanCam", "RemoveLightStreaks", 1, ini);
    cfgCleanGrade  = GetPrivateProfileIntA("KL2CleanCam", "RemoveVideoLook", 1, ini);
    cfgKeepGrading = GetPrivateProfileIntA("KL2CleanCam", "KeepColourGrading", 0, ini);
    cfgKeepBloom   = GetPrivateProfileIntA("KL2CleanCam", "KeepBloom", 0, ini);
    cfgNoDroplets  = GetPrivateProfileIntA("KL2CleanCam", "RemoveLensDropletsAndBlood", 1, ini);
    cfgNoVideoEdge = GetPrivateProfileIntA("KL2CleanCam", "RemoveVideoEdgeFilter", 1, ini);
    cfgNoTimecode  = GetPrivateProfileIntA("KL2CleanCam", "RemoveTimecode", 1, ini);
    GetPrivateProfileStringA("KL2CleanCam", "FOVMultiplier", "1.15", buf, sizeof(buf), ini);
    double fovMul = parse_double(buf, 1.15);
    if (fovMul < 0.5) fovMul = 0.5;
    if (fovMul > 2.0) fovMul = 2.0;

    /* Only patch the exact build these addresses were taken from. */
    static const unsigned char sigShader[] = { 0x68, 0x9C, 0x04, 0x00, 0x00, 0x68, 0x10, 0x61, 0xB9, 0x00, 0x8B, 0xC8, 0xE8, 0x3E, 0x58, 0x06, 0x00 };
    static const unsigned char sigShake[]  = { 0x66, 0x3B, 0xBE, 0xB8, 0x07, 0x00, 0x00, 0x75, 0x27 };
    static const unsigned char sigFov1[]   = { 0xD9, 0x86, 0x0C, 0x01, 0x00, 0x00, 0xDC, 0x0D, 0x90, 0x57, 0xB3, 0x00 };
    static const unsigned char sigFov2[]   = { 0xD9, 0x82, 0x0C, 0x01, 0x00, 0x00, 0xDC, 0x0D, 0x90, 0x57, 0xB3, 0x00 };

    /* camcorder composite (noise, compression blocks, motion smear, censor layer) */
    if (same(0x004167F1, sigShader, sizeof(sigShader)) || same(0x004167FD, sigShader + 12, 5))
        write_call(0x004167FD, (void *)CreateShaderStub);

    /* other shaders created as "push size; push ptr; mov ecx,eax; call 0x47C040":
       replace the immediates (KL2Fix does not touch these three) */
    if (cfgNoFlares)    replace_shader(0x004168E7, 832,  0x00B94B10, FlareNeutralPS,   sizeof(FlareNeutralPS));
    if (cfgNoStreaks)   replace_shader(0x00416965, 2148, 0x00B942A8, SmearZeroPS,      sizeof(SmearZeroPS));
    if (cfgNoCamcorder) replace_shader(0x00416AA0, 780,  0x00B96848, AltPassthroughPS, sizeof(AltPassthroughPS));

    if (cfgNoFlares) {
        replace_shader(0x00416B1B, 616, 0x00B970A8, SpecsNeutralPS,   sizeof(SpecsNeutralPS));    /* flare ghost sprites */
        replace_shader(0x00416ADC, 944, 0x00B96CF8, GhostFreeBloomPS, sizeof(GhostFreeBloomPS));  /* halo ghosts in bloom */
    }
    if (cfgNoDroplets) {
        replace_shader(0x00416830, 636, 0x00B916D0, DropletsBloomOffPS, sizeof(DropletsBloomOffPS));
        replace_shader(0x0041686C, 412, 0x00B96B58, DropletsOffPS,      sizeof(DropletsOffPS));
        replace_shader(0x004168A8, 660, 0x00B965B0, NoLensOverlayPS,    sizeof(NoLensOverlayPS));
    }
    if (cfgNoVideoEdge) replace_shader(0x004169A4, 416, 0x00B94E50, VideoEdgeOffPS, sizeof(VideoEdgeOffPS));
    if (cfgCleanGrade) {
        /* main grade pass: lens distortion, soft focus, scanline band, levels, smear, flares, grading */
        const unsigned char *ps; unsigned sz;
        if (cfgKeepBloom && cfgKeepGrading) { ps = MainClean_b1_g1; sz = sizeof(MainClean_b1_g1); }
        else if (cfgKeepBloom)              { ps = MainClean_b1_g0; sz = sizeof(MainClean_b1_g0); }
        else if (cfgKeepGrading)            { ps = MainClean_b0_g1; sz = sizeof(MainClean_b0_g1); }
        else                                { ps = MainClean_b0_g0; sz = sizeof(MainClean_b0_g0); }
        replace_shader(0x004167B2, 2648, 0x00B956B8, ps, sz);
    }

    /* camcorder timecode / tracker overlay: ZGameplayTrackerDisplay's draw method returns at once */
    if (cfgNoTimecode) {
        static const unsigned char sigTracker[] = { 0x6A, 0xFF, 0x68, 0x89, 0x22, 0xAD, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
        static const unsigned char retStub[]    = { 0x33, 0xC0, 0xC2, 0x08, 0x00 };   /* xor eax,eax ; ret 8 */
        if (same(0x008E2060, sigTracker, sizeof(sigTracker))) write_mem(0x008E2060, retStub, sizeof(retStub));
        /* checkpoint timecode (pops up at checkpoints and on the death screen): ZCheckpointDisplay draw */
        static const unsigned char sigCheckpoint[] = { 0x83, 0xEC, 0x50, 0x56, 0x8B, 0xF1, 0xD9, 0x46, 0x38 };
        if (same(0x006E5320, sigCheckpoint, sizeof(sigCheckpoint))) write_mem(0x006E5320, retStub, sizeof(retStub));
    }

    /* camera shake: shake / wind shake / explicit shake messages are ignored */
    if (cfgNoShake && same(0x005DE4BB, sigShake, sizeof(sigShake))) {
        write_u8(0x005DE4C2, 0xEB);
        write_u8(0x005DE4F2, 0xEB);
        write_u8(0x005DE522, 0xEB);
    }

    /* FOV: the view projection multiplies the camera FOV by a 0.5 constant; point it at ours */
    if (fovMul != 1.0) {
        g_halfFov = 0.5 * fovMul;
        if (same(0x0049434E, sigFov1, sizeof(sigFov1))) write_u32(0x00494356, (unsigned)&g_halfFov);
        if (same(0x0050EEE4, sigFov2, sizeof(sigFov2))) write_u32(0x0050EEEC, (unsigned)&g_halfFov);
    }
}

BOOL __stdcall DllMain(HMODULE h, DWORD reason, void *reserved) {
    (void)reserved;
    if (reason == 1 /*DLL_PROCESS_ATTACH*/) install(h);
    return 1;
}
