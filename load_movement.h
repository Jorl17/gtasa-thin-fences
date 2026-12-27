/* Loads DynamicLocomotion.asi for a test. Its imports and the game are not there, so we replace the few functions that need them. */
static void *__thiscall vector(Vec *v, float x, float y, float z) { *v = (Vec){x, y, z}; return v; }
static void *__thiscall copy_point(ColPoint *a, const ColPoint *b) { memmove(a, b, sizeof *a); return a; }
static int __cdecl print_to(char *to, size_t size, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(to, size, format, args);
    va_end(args);
    return n;
}
/* The mod reaches the game through small functions of its own. Send one of them to the test. */
static void jump(uint8_t *at, void *to) {
    DWORD old;
    VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old);
    at[0] = 0xE9;
    *(int32_t *)(at + 1) = (int32_t)((uint8_t *)to - (at + 5));
}
static uint8_t *dl;
static LONG CALLBACK on_fault(EXCEPTION_POINTERS *e) {
    printf("FAILED  fault %08lX at %08lX\n", e->ExceptionRecord->ExceptionCode, e->ContextRecord->Eip);
    for (int i = 0; i < 24; i++) { uint32_t w = ((uint32_t *)e->ContextRecord->Esp)[i]; printf("        %08X %s%X\n", w, w - (uint32_t)dl < 0x80000 ? "mod + " : "", w - (uint32_t)dl < 0x80000 ? w - (uint32_t)dl : 0); }
    ExitProcess(3); }

/* Load the mod with the settings that a dump of its memory contains, and send its two kinds of rays to the test. */
static int load_movement(const char *path, const char *settings, void *line, void *vertical_line) {
    DWORD old;
    AddVectoredExceptionHandler(1, on_fault);
    dl = (uint8_t *)LoadLibraryExA(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    FILE *f = fopen(settings, "rb");
    if (!dl || !f) return 0;
    VirtualProtect(dl + 0x64000, 0x1000, PAGE_READWRITE, &old);
    fread(dl + 0x64240, 1, 0x160, f);
    fclose(f);
    jump(dl + LINE_FUNCTION, line); jump(dl + TOP_FUNCTION, vertical_line); jump(dl + SPEED_FUNCTION, (void *)vector); jump(dl + 0x2A3F0, (void *)copy_point);
    jump(dl + 0x3FAF0, (void *)print_to); jump(dl + 0x46240, (void *)strlen);
    return 1;
}
