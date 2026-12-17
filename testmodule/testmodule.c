/* A minimal interface 1 voice module for host tests: zero imports, fixed answers, no libc.
 *   transcript "ping" -> program [app.help]
 *   "trap" -> unreachable trap; "spin" -> endless loop (fuel limit); "big" -> 70 KiB response (over the limit)
 *   anything else -> none
 * fv_selftest has one case ("ping"). Build: testmodule/build.sh */
typedef unsigned int u32;
typedef unsigned long long u64;
#define EXPORT(name) __attribute__((export_name(#name)))

extern unsigned char __heap_base;
static u32 heap_top = 0;

static void *bump(u32 n) {
    if (!heap_top) heap_top = (u32)&__heap_base;
    u32 p = (heap_top + 15u) & ~15u;
    u32 need = p + n, have = (u32)__builtin_wasm_memory_size(0) * 65536u;
    if (need > have && __builtin_wasm_memory_grow(0, (need - have + 65535u) / 65536u) == (unsigned long)-1) return 0;
    heap_top = need;
    return (void *)p;
}

static u32 len(const char *s) { u32 n = 0; while (s[n]) ++n; return n; }

static u64 out(const char *s) {
    u32 n = len(s);
    char *p = bump(n);
    if (!p) return 0;
    for (u32 i = 0; i < n; ++i) p[i] = s[i];
    return ((u64)(u32)p << 32) | n;
}

static int contains(const char *h, u32 n, const char *w) {
    u32 m = len(w);
    for (u32 i = 0; i + m <= n; ++i) {
        u32 k = 0;
        while (k < m && h[i + k] == w[k]) ++k;
        if (k == m) return 1;
    }
    return 0;
}

/* Copies the raw JSON value after `key` (up to , or }) so id and context_revision echo the request. */
static void field(const char *r, u32 n, const char *key, char *dst, u32 cap) {
    u32 m = len(key);
    for (u32 i = 0; i + m < n; ++i) {
        u32 k = 0;
        while (k < m && r[i + k] == key[k]) ++k;
        if (k < m) continue;
        u32 j = i + m, d = 0;
        while (j < n && r[j] != ',' && r[j] != '}' && d + 1 < cap) dst[d++] = r[j++];
        dst[d] = 0;
        return;
    }
    dst[0] = 'n'; dst[1] = 'u'; dst[2] = 'l'; dst[3] = 'l'; dst[4] = 0;
}

EXPORT(fv_interface) int fv_interface(void) { return 1; }
EXPORT(fv_alloc) u32 fv_alloc(u32 n) { return (u32)bump(n); }
EXPORT(fv_free) void fv_free(u32 p, u32 n) { (void)p; (void)n; }
EXPORT(fv_init) u64 fv_init(u32 p, u32 n) { (void)p; (void)n; return out("{\"ok\":true}"); }

EXPORT(fv_info) u64 fv_info(void) {
    return out("{\"name\":\"forevertas-voice-test\",\"version\":\"0.0.1-test\",\"interface\":1,"
               "\"requires\":[\"app.help\"],\"changelog\":\"Host test module.\",\"selftest\":{\"cases\":1}}");
}

EXPORT(fv_selftest) u64 fv_selftest(void) {
    return out("{\"cases\":[{\"request\":{\"interface\":1,\"id\":\"s0\",\"context_revision\":0,\"transcript\":\"ping\"},"
               "\"expect\":{\"kind\":\"program\",\"steps\":[{\"capability\":\"app.help\",\"args\":{}}]},\"must\":true}]}");
}

EXPORT(fv_understand) u64 fv_understand(u32 p, u32 n) {
    const char *r = (const char *)p;
    char id[128], rev[32];
    field(r, n, "\"id\":", id, sizeof id);
    field(r, n, "\"context_revision\":", rev, sizeof rev);
    if (contains(r, n, "\"trap\"")) __builtin_trap();
    if (contains(r, n, "\"spin\"")) { volatile u32 x = 0; for (;;) ++x; }
    if (contains(r, n, "\"big\"")) {
        u32 size = 70u * 1024u;
        char *b = bump(size);
        if (!b) return 0;
        for (u32 i = 0; i < size; ++i) b[i] = ' ';
        b[0] = '{'; b[size - 1] = '}';
        return ((u64)(u32)b << 32) | size;
    }
    const char *tail = contains(r, n, "\"ping\"")
        ? ",\"module\":\"0.0.1-test\",\"kind\":\"program\",\"steps\":[{\"capability\":\"app.help\",\"args\":{}}]}"
        : ",\"module\":\"0.0.1-test\",\"kind\":\"none\"}";
    const char *parts[] = {"{\"interface\":1,\"id\":", id, ",\"context_revision\":", rev, tail};
    char buf[512];
    u32 o = 0;
    for (u32 i = 0; i < 5; ++i)
        for (u32 k = 0; parts[i][k] && o + 1 < sizeof buf; ++k) buf[o++] = parts[i][k];
    buf[o] = 0;
    return out(buf);
}
