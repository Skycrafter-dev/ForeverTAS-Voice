// The interface 1 exports (INTERFACE.md section 1) over module/understand.h.
// Results are malloc'd copies; the host frees them with fv_free.
#include "module/understand.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <QJsonDocument>
#include <QJsonObject>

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
struct JsonSpan { const char *begin = nullptr, *end = nullptr; };
const char *SkipSpaces(const char *p, const char *e) {
    while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    return p;
}
const char *StringEnd(const char *p, const char *e) {
    if (p == e || *p++ != '"') return nullptr;
    while (p < e) {
        const auto c = *p++;
        if (c == '"') return p;
        if (c == '\\' && p < e) ++p;
    }
    return nullptr;
}
const char *ValueEnd(const char *p, const char *e) {
    if (p == e) return nullptr;
    if (*p == '"') return StringEnd(p,e);
    if (*p == '{' || *p == '[') {
        unsigned depth = 1;
        for (++p; p < e; ++p) {
            switch (*p) {
            case '"': {
                const auto *q=StringEnd(p,e);
                if (!q) return nullptr;
                p=q-1;
                break;
            }
            case '{': case '[': ++depth; break;
            case '}': case ']': if (--depth == 0) return p+1; break;
            }
        }
        return nullptr;
    }
    const auto *start=p;
    while (p < e && *p != ',' && *p != '}' && *p != ']' && *p != ' ' &&
                         *p != '\t' && *p != '\r' && *p != '\n') ++p;
    return p!=start?p:nullptr;
}
// Locate a top-level value in a row of trusted, embedded fixture JSON.
// No decoding or construction of a QVariant/QJson tree is needed.
JsonSpan Member(const char *p, const char *e, std::string_view wanted) {
    p=SkipSpaces(p,e);
    while (p < e && *p != '}') {
        const auto *keyEnd=StringEnd(p,e);
        if (!keyEnd) return {};
        const std::string_view key(p+1, static_cast<std::size_t>(keyEnd-p-2));
        p=SkipSpaces(keyEnd,e);
        if (p==e || *p++!=':')return {};
        p=SkipSpaces(p,e);
        const auto *q=ValueEnd(p,e);
        if (!q)return {};
        if (key==wanted)return {p,q};
        p=SkipSpaces(q,e);
        if (p==e || *p++!=',')return {};
        p=SkipSpaces(p,e);
    }
    return {};
}

bool AppendAdvertisedCase(std::string &out, const char *value, const char *end) {
    value=SkipSpaces(value,end);
    if (value==end || *value!='{')return false;
    const auto *altEnd=ValueEnd(value,end);
    if (!altEnd)return false;
    const auto cap=Member(value+1,altEnd,"capability");
    if (!cap.begin || cap.end-cap.begin<3 || *cap.begin!='"'|| cap.end[-1]!='"')return false;
    const std::string_view id(cap.begin+1,static_cast<std::size_t>(cap.end-cap.begin-2));
    if (id.find('\\')!=std::string_view::npos)return false;
    auto *rest=SkipSpaces(altEnd,end);
    if (rest==end || *rest++!=',')return false;
    // The alternate, not the incoming request, is checked against the
    // immutable init capabilities. Preserve the old row's exact expectation.
    if (!fvoice::HasAdvertisedCapability(std::string(id))) {
        out+='{' ;
        out.append(rest,end);
        return true;
    }
    const auto old=Member(rest,end,"expect"), next=Member(value+1,altEnd,"expect");
    if (!old.begin || !next.begin)return false;
    out+='{' ;
    out.append(rest,old.begin);
    out.append(next.begin,next.end);
    out.append(old.end,end);
    return true;
}

// {"cases":[...]} from the embedded JSON Lines.
std::string Selftest() {
    std::string out = "{\"cases\":[";
    out.reserve(sizeof(kSelftestCases)+4096);
    const char *p = kSelftestCases;
    bool first = true;
    while (*p) {
        const char *e = std::strchr(p, '\n');
        const std::size_t n = e ? std::size_t(e - p) : std::strlen(p);
        if (n) {
            if (!first) out += ',';
            // Keep the old exact refusal in these fixtures. On a host that
            // advertises its replacement, assert the exact new setup-only
            // result instead. This uses the fixed init surface, never the
            // command parser and never a field from the test request.
            // The optional key is first in its fixture. Do not scan or
            // parse the other ~1.4 MiB inside the 20M self-test list budget.
            static constexpr char advertisedKey[] = "{\"advertised_expect\":";
            if (n >= sizeof(advertisedKey)-1 && p[2] == 'a' &&
                std::memcmp(p, advertisedKey, sizeof(advertisedKey)-1) == 0) {
                if (AppendAdvertisedCase(out,p+sizeof(advertisedKey)-1,p+n)) {
                    first=false;
                    p+=n+(e?1:0);
                    continue;
                }
                // Compatibility fallback for a fixture that is not laid out
                // like the ordinary generated rows.
                auto c = QJsonDocument::fromJson(QByteArray(p, n)).object();
                const auto alternate = c.value(QStringLiteral("advertised_expect")).toObject();
                c.remove(QStringLiteral("advertised_expect"));
                if (fvoice::HasAdvertisedCapability(alternate.value(QStringLiteral("capability")).toString().toStdString()))
                    c.insert(QStringLiteral("expect"), alternate.value(QStringLiteral("expect")));
                out += QJsonDocument(c).toJson(QJsonDocument::Compact).toStdString();
            } else {
                out.append(p, n);
            }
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
// initialisation budget, so a request pays only for its own work. The app does not run the self-test on the
// instance it answers with, and a new instance follows a fault: without these, the first requests cost up to 35M fuel
// more than the same ones later. Each text was chosen for the patterns it is the first to reach
// (tests/request_cost.py --cold checks them). Answers do not depend on this.
void WarmUp() {
    static const char *const texts[] = {
        "Disable pass 2.",
        "Start the bruteful.",
        "Go ahead and show the base run",
        "Use the setup of the selected history result.",
        "zz",
        "help with tabs then what is a pass and how do i search",
        "box target, start the search, set the target to finish time, use the cpu, on the ground",
        "Go to checkpoint time, modify inputs from half a second until that pickup. Use Basic brute force for maximum speed, "
        "only accept runs where Y is at least 82, start the search and ping me when speed improves by 5 kilometers per hour.",
        "first checkpoint compare selected history with comparison car",
        "one hundred and twenty three point five seconds",
        "Can I use arrow keys on pass 2",
        "Add a Once condition from one to two seconds: less than half a second since the last restart.",
        "um restart when best reaches twelve point five",
        "Use the real car model",
        "Set playback to 0.5 times normal, then go back two more game ticks on my replay.",
        "move the point 2 metres left, make it 6 by 2, x above 100, after checkpoint 2, window from 3 to 5 seconds",
        "which results have been saved?",
        "Save this setup as speed test.",
        "My inputs after 2 seconds should be 0.2 seconds later.",
        "Set the target to Stunt points.",
        "Start a finish-distance search with basic bruteforce measured at a tenth of a second.",
        "require body pitch rate above 100 degrees per second for the last 5 ticks",
        "require body roll rate below 2 radians per second",
        "find a backwards bazooka, minimum height 2 metres",
    };
    int spoken = 4;  // the first ones also as a spoken final: its readings are compared by patterns of their own
    for (const char *t : texts) {
        const auto text = std::string("\"") + t + "\"";
        fvoice::Understand("{\"transcript\":" + text + "}");
        if (spoken-- <= 0) continue;
        fvoice::Understand("{\"interface\":1,\"id\":\"\",\"context\":{},\"final\":true,\"mode\":\"speech\",\"native_final\":true,"
                           "\"stable\":true,\"transcript\":" + text + ",\"alternatives\":[{\"logprob\":-0.5,\"text\":" + text +
                           "},{\"logprob\":-0.6,\"text\":\"zz\"}]}");
    }
}
FV_EXPORT(fv_init) std::uint64_t fv_init(std::uint32_t ptr, std::uint32_t len) {
    const std::string r = fvoice::Init(Input(ptr, len));
    WarmUp();
    return Result(r);
}
FV_EXPORT(fv_understand) std::uint64_t fv_understand(std::uint32_t ptr, std::uint32_t len) {
    const auto request = Input(ptr, len);
#ifdef FV_COLD_CHECK  // tests/request_cost.py --cold: the app makes a new instance after a fault
    if (request.find("\"id\": \"NEW-INSTANCE\"") != std::string::npos) __builtin_trap();
#endif
    return Result(fvoice::Understand(request));
}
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
