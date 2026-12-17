// The interface 1 exports (INTERFACE.md section 1) over module/understand.h.
// Results are malloc'd copies; the host frees them with fv_free.
#include "module/understand.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "selftest_cases.inc"  // generated: const char kSelftestCases[] (JSON Lines)

#define FV_EXPORT(name) extern "C" __attribute__((export_name(#name)))

namespace {
std::uint64_t Result(const std::string &s) {
    if (s.empty()) return 0;
    void *p = std::malloc(s.size());
    if (!p) return 0;
    std::memcpy(p, s.data(), s.size());
    return (std::uint64_t(std::uintptr_t(p)) << 32) | std::uint64_t(s.size());
}
std::string Input(std::uint32_t ptr, std::uint32_t len) {
    return std::string(reinterpret_cast<const char *>(std::uintptr_t(ptr)), len);
}
// {"cases":[...]} from the embedded JSON Lines.
std::string Selftest() {
    std::string out = "{\"cases\":[";
    const char *p = kSelftestCases;
    bool first = true;
    while (*p) {
        const char *e = std::strchr(p, '\n');
        const std::size_t n = e ? std::size_t(e - p) : std::strlen(p);
        if (n) {
            if (!first) out += ',';
            out.append(p, n);
            first = false;
        }
        p += n + (e ? 1 : 0);
    }
    out += "]}";
    return out;
}
}  // namespace

FV_EXPORT(fv_interface) int fv_interface() { return fvoice::kInterface; }
FV_EXPORT(fv_alloc) std::uint32_t fv_alloc(std::uint32_t size) { return std::uint32_t(std::uintptr_t(std::malloc(size ? size : 1))); }
FV_EXPORT(fv_free) void fv_free(std::uint32_t ptr, std::uint32_t) { std::free(reinterpret_cast<void *>(std::uintptr_t(ptr))); }
// The grammar builds its tables (compiled patterns) on first use; build them here, inside the
// initialisation budget, so a request pays only for its own work. Answers do not depend on this.
void WarmUp() {
    static const char *const texts[] = {
        "set a box target 5 m in front of the car, 5m by 2m, and set the timeframe to 6.3s to 7s, oh and the car must be travelling upwards",
        "rename this tab to speed test", "go to 12.5 seconds", "explain eco mode", "disable passes 1 to 3",
        "press left at 1.2", "use the speed setup", "what can i say about passes", "start search", "next tab",
        "uh, could you show the history panel please", "restart the search after 2 minutes without improvement",
        "set input modification window from half a second until two seconds", "zz"};
    for (const char *t : texts) fvoice::Understand(std::string("{\"transcript\":\"") + t + "\"}");
}
FV_EXPORT(fv_init) std::uint64_t fv_init(std::uint32_t ptr, std::uint32_t len) {
    const std::string r = fvoice::Init(Input(ptr, len));
    WarmUp();
    return Result(r);
}
FV_EXPORT(fv_understand) std::uint64_t fv_understand(std::uint32_t ptr, std::uint32_t len) { return Result(fvoice::Understand(Input(ptr, len))); }
FV_EXPORT(fv_selftest) std::uint64_t fv_selftest() { return Result(Selftest()); }
FV_EXPORT(fv_info) std::uint64_t fv_info() { return Result(fvoice::Info()); }

// One thread that never exits: thread_local destructors never need to run.
extern "C" int __cxa_thread_atexit(void (*)(void *), void *, void *) { return 0; }
// libc++ throws only on fatal conditions (allocation failure, length errors). The module
// has no exceptions: such a condition traps, and the host treats the call as a fault.
extern "C" void *__cxa_allocate_exception(unsigned long) { __builtin_trap(); }
extern "C" [[noreturn]] void __cxa_throw(void *, void *, void (*)(void *)) { __builtin_trap(); }
// The module has no I/O (zero imports): libc's stdio teardown links these WASI calls;
// defining them here keeps them out of the import section. They report "not supported".
extern "C" int32_t __imported_wasi_snapshot_preview1_fd_write(int32_t, int32_t, int32_t, int32_t) { return 52; }
extern "C" int32_t __imported_wasi_snapshot_preview1_fd_close(int32_t) { return 52; }
extern "C" int32_t __imported_wasi_snapshot_preview1_fd_seek(int32_t, int64_t, int32_t, int32_t) { return 52; }
