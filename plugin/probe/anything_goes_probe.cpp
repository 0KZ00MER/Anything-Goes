// anything_goes_probe.cpp - Anything Goes: police-flag probe (VISE plugin, research build).
//
// Hooks the handler of VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE (0x1A222320871FDED3) and only watches it:
// every call goes straight to the game's own function, the answer is never changed. Once a second it logs
// who asked (module + offset of the caller) and how many times, so that we can see which game systems ask
// "is this a police vehicle?" (Moses' Register screen, mod shops, police reactions...).
//
// Page Up (game in front): starts a capture of every native the game's scripts call, with VISE's own native
// tracer; Page Up again (or 60 s) stops it and writes the summary to AnythingGoes_trace_<n>.txt in the game
// folder (and the last events to AnythingGoes_trace_<n>_events.jsonl). Used to see what a game script asks
// when, say, Moses refuses a vehicle: capture once doing nothing, once doing the action, and compare.
//
// Build 1.0.2.1 only: the handler offset comes from VISE's native map for that build, and the plugin does
// nothing on another build.

#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "vise.h"

namespace {

constexpr uint64_t kHandlerRva = 0x04A89010;  // VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE, build 1.0.2.1
constexpr uint64_t kImplRva = 0x04AA8490;     // the function the handler calls (logged, not hooked)
constexpr const char* kBuild = "1.0.2.1";

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{};
vise_handle_t g_hook{};
uint64_t g_base = 0;
uint64_t g_size = 0;

using HandlerFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
HandlerFn g_original = nullptr;

// Callers seen by the detour: a fixed table filled lock-free (the game may call from any thread).
constexpr int kSlots = 64;
struct Caller {
    volatile LONG64 address;  // return address, 0 = free slot
    volatile LONG64 calls;
    LONG64 logged;            // only touched on the tick thread
};
Caller g_callers[kSlots];
volatile LONG64 g_overflow = 0;
volatile LONG64 g_total = 0;

void log_line(vise_log_level_t level, const char* text)
{
    if (!g_host) return;
    vise_str_view_t v{text, strlen(text)};
    g_host->log(g_host->ctx, level, v);
}

void logf(vise_log_level_t level, const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    log_line(level, buf);
}

void count_caller(uint64_t ret)
{
    InterlockedIncrement64(&g_total);
    for (int i = 0; i < kSlots; i++) {
        LONG64 a = g_callers[i].address;
        if (a == (LONG64)ret) {
            InterlockedIncrement64(&g_callers[i].calls);
            return;
        }
        if (a == 0) {
            LONG64 prev = InterlockedCompareExchange64(&g_callers[i].address, (LONG64)ret, 0);
            if (prev == 0 || prev == (LONG64)ret) {
                InterlockedIncrement64(&g_callers[i].calls);
                return;
            }
        }
    }
    InterlockedIncrement64(&g_overflow);
}

// Native handlers take the call context in rcx; the other registers are passed through untouched in case.
// The original runs first, so nothing the game passes in is disturbed by our bookkeeping.
uint64_t detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    uint64_t r = g_original(a, b, c, d);
    count_caller((uint64_t)__builtin_return_address(0));
    return r;
}

void describe(uint64_t address, char* out, size_t cap)
{
    if (g_base && address >= g_base && address < g_base + g_size) {
        snprintf(out, cap, "game+0x%08llX", (unsigned long long)(address - g_base));
        return;
    }
    HMODULE mod = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)address, &mod) && mod) {
        char path[MAX_PATH] = {};
        GetModuleFileNameA(mod, path, MAX_PATH);
        const char* name = strrchr(path, '\\');
        name = name ? name + 1 : path;
        snprintf(out, cap, "%s+0x%llX", name, (unsigned long long)(address - (uint64_t)mod));
        return;
    }
    snprintf(out, cap, "0x%016llX", (unsigned long long)address);
}

// ---- VISE native tracer (vise_core.dll, vise/native_tracer.hpp, API version 1), declared here as C layout ----
struct TraceEvent {
    uint64_t seq, timestamp_us, hash;
    uint32_t source, arg_count;
    uint64_t args[4], result;
    uint32_t is_unnamed;
    char name[96];
};
struct TraceSummary {
    uint64_t hash, hit_count;
    uint32_t arg_count, is_unnamed;
    uint64_t last_args[4], last_result;
    char name[96];
};
struct TraceStats {
    uint64_t total_hits, unique_hashes, recorded_events, retained_events;
    uint32_t enabled, game_hook_active;
};
struct TracerApi {
    uint32_t size, version;
    void* ctx;
    uint32_t (VISE_CALL* is_enabled)(void*);
    void (VISE_CALL* set_enabled)(void*, uint32_t);
    void (VISE_CALL* set_flags)(void*, uint32_t unnamed_only, uint32_t trace_game, uint32_t trace_mods,
                                uint32_t deduplicate_ms);
    vise_status_t (VISE_CALL* add_allow)(void*, uint64_t);
    vise_status_t (VISE_CALL* add_block)(void*, uint64_t);
    void (VISE_CALL* clear_filters)(void*);
    void (VISE_CALL* clear_records)(void*);
    void (VISE_CALL* stats)(void*, TraceStats*);
    uint32_t (VISE_CALL* snapshot_recent)(void*, TraceEvent*, uint32_t);
    uint32_t (VISE_CALL* snapshot_summary)(void*, TraceSummary*, uint32_t);
    vise_status_t (VISE_CALL* dump_to_file)(void*, const char* utf8_path, uint32_t format);
    void (VISE_CALL* record_event)(void*, const TraceEvent*);
};
using GetTracerFn = int(VISE_CALL*)(void*, uint32_t);

TracerApi g_tracer{};
bool g_tracer_ok = false;
bool g_tracing = false;
double g_trace_time = 0;
int g_trace_n = 0;
bool g_key_was_down = false;
char g_game_dir[MAX_PATH] = {};
constexpr double kTraceMax = 60.0;
constexpr uint32_t kSummaryRows = 4096;

void find_tracer()
{
    HMODULE core = GetModuleHandleA("vise_core.dll");
    auto get = core ? (GetTracerFn)(void*)GetProcAddress(core, "vise_core_get_native_tracer_bridge") : nullptr;
    if (!get) {
        log_line(VISE_LOG_WARN, "AnythingGoes probe: VISE's native tracer is not available, Page Up capture off");
        return;
    }
    TracerApi api{};
    if (!get(&api, sizeof api) || api.version != 1 || api.size < sizeof api) {
        log_line(VISE_LOG_WARN, "AnythingGoes probe: VISE's native tracer has another version, Page Up capture off");
        return;
    }
    g_tracer = api;
    g_tracer_ok = true;
}

void find_game_dir()
{
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&find_game_dir, &self);
    GetModuleFileNameA(self, g_game_dir, MAX_PATH);
    for (int up = 0; up < 2; up++) {  // ...\plugins\anything_goes_probe.asi -> ...\ (the game folder)
        char* cut = strrchr(g_game_dir, '\\');
        if (cut) *cut = 0;
    }
}

bool game_in_front()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void start_trace()
{
    g_tracer.set_enabled(g_tracer.ctx, 0);
    g_tracer.clear_filters(g_tracer.ctx);
    g_tracer.set_flags(g_tracer.ctx, 0, 1, 0, 0);  // every native, game scripts only, no throttling
    g_tracer.clear_records(g_tracer.ctx);
    g_tracer.set_enabled(g_tracer.ctx, 1);
    TraceStats st{};
    g_tracer.stats(g_tracer.ctx, &st);
    g_tracing = true;
    g_trace_time = 0;
    g_trace_n++;
    logf(VISE_LOG_INFO, "AnythingGoes probe: capture %d started (game hook %s). Page Up again to stop.", g_trace_n,
         st.game_hook_active ? "on" : "OFF - nothing will be captured");
}

void stop_trace(const char* why)
{
    g_tracer.set_enabled(g_tracer.ctx, 0);
    g_tracing = false;
    TraceStats st{};
    g_tracer.stats(g_tracer.ctx, &st);
    auto* rows = (TraceSummary*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(TraceSummary) * kSummaryRows);
    uint32_t n = rows ? g_tracer.snapshot_summary(g_tracer.ctx, rows, kSummaryRows) : 0;
    char path[MAX_PATH + 64];
    snprintf(path, sizeof path, "%s\\AnythingGoes_trace_%d.txt", g_game_dir, g_trace_n);
    FILE* f = fopen(path, "w");
    if (f) {
        fprintf(f, "Anything Goes capture %d (%s): %.1f s, %llu calls, %llu different natives\n", g_trace_n, why,
                g_trace_time, (unsigned long long)st.total_hits, (unsigned long long)st.unique_hashes);
        fprintf(f, "hits\thash\tname\targs\tlast_args\tlast_result\n");
        for (uint32_t i = 0; i < n; i++) {
            const TraceSummary& r = rows[i];
            fprintf(f, "%llu\t0x%016llX\t%s\t%u\t%llX %llX %llX %llX\t%llX\n", (unsigned long long)r.hit_count,
                    (unsigned long long)r.hash, r.name[0] ? r.name : "(unnamed)", r.arg_count,
                    (unsigned long long)r.last_args[0], (unsigned long long)r.last_args[1],
                    (unsigned long long)r.last_args[2], (unsigned long long)r.last_args[3],
                    (unsigned long long)r.last_result);
        }
        fclose(f);
    }
    if (rows) HeapFree(GetProcessHeap(), 0, rows);
    char events[MAX_PATH + 64];
    snprintf(events, sizeof events, "%s\\AnythingGoes_trace_%d_events.jsonl", g_game_dir, g_trace_n);
    g_tracer.dump_to_file(g_tracer.ctx, events, 1);
    const char* file = strrchr(path, '\\');
    logf(VISE_LOG_INFO, "AnythingGoes probe: capture %d stopped (%s): %.1f s, %llu calls, %u natives, %s %s",
         g_trace_n, why, g_trace_time, (unsigned long long)st.total_hits, n, f ? "saved to" : "COULD NOT WRITE",
         file ? file + 1 : path);
}

void trace_tick(double dt)
{
    if (!g_tracer_ok) return;
    bool down = (GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0 && game_in_front();
    bool pressed = down && !g_key_was_down;
    g_key_was_down = down;
    if (g_tracing) {
        g_trace_time += dt;
        if (pressed) stop_trace("Page Up");
        else if (g_trace_time >= kTraceMax) stop_trace("60 s limit");
    } else if (pressed) {
        start_trace();
    }
}

double g_since = 0;
LONG64 g_overflow_logged = 0;

void VISE_CALL on_tick(void*, double dt)
{
    trace_tick(dt);
    g_since += dt;
    if (g_since < 1.0) return;
    g_since = 0;
    for (int i = 0; i < kSlots; i++) {
        uint64_t a = (uint64_t)g_callers[i].address;
        if (!a) continue;
        LONG64 now = g_callers[i].calls;
        LONG64 fresh = now - g_callers[i].logged;
        if (fresh <= 0) continue;
        g_callers[i].logged = now;
        char where[160];
        describe(a, where, sizeof where);
        logf(VISE_LOG_INFO, "AnythingGoes probe: police check from %s: %lld call(s) in the last second (%lld in all)",
             where, (long long)fresh, (long long)now);
    }
    LONG64 of = g_overflow;
    if (of != g_overflow_logged) {
        logf(VISE_LOG_WARN, "AnythingGoes probe: %lld call(s) from callers past the %d-slot table",
             (long long)(of - g_overflow_logged), kSlots);
        g_overflow_logged = of;
    }
}

void log_bytes(const char* what, uint64_t rva)
{
    const uint8_t* p = (const uint8_t*)(g_base + rva);
    char hex[3 * 24 + 1] = {};
    for (int i = 0; i < 24; i++) snprintf(hex + 3 * i, 4, "%02X ", p[i]);
    logf(VISE_LOG_INFO, "AnythingGoes probe: %s at game+0x%08llX starts with %s", what, (unsigned long long)rva, hex);
}

const char kName[] = "Anything Goes probe";
const char kVersion[] = "0.2.0";
const char kAuthor[] = "0KZ00MER";

}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (info) {
        info->size = sizeof(*info);
        info->abi_major = VISE_ABI_MAJOR;
        info->abi_minor = 6;  // needs register_hook (ABI 1.6) and nothing newer
        info->name = {kName, sizeof kName - 1};
        info->version = {kVersion, sizeof kVersion - 1};
        info->author = {kAuthor, sizeof kAuthor - 1};
    }
    if (!host || host->abi_major != VISE_ABI_MAJOR || host->abi_minor < 6 ||
        host->size < offsetof(vise_host_api_v1, register_hook) + sizeof(void*) || !host->register_hook)
        return VISE_ERR_ABI_MISMATCH;
    g_host = host;

    int32_t hooks = 0;
    host->query_capability(host->ctx, {"hooks", 5}, &hooks);
    vise_target_image_info_v1 image{};
    image.size = sizeof image;
    if (host->target_image(host->ctx, &image) != VISE_OK) {
        log_line(VISE_LOG_WARN, "AnythingGoes probe: no game image matched, staying off");
        return VISE_OK;
    }
    if (image.build.len != strlen(kBuild) || memcmp(image.build.data, kBuild, image.build.len) != 0) {
        logf(VISE_LOG_WARN, "AnythingGoes probe: game build %.*s is not %s, staying off",
             (int)image.build.len, image.build.data, kBuild);
        return VISE_OK;
    }
    if (!hooks) {
        log_line(VISE_LOG_WARN, "AnythingGoes probe: VISE has no hooks capability here, staying off");
        return VISE_OK;
    }
    g_base = image.base_address;
    g_size = image.image_size;
    log_bytes("police check handler", kHandlerRva);
    log_bytes("police check function", kImplRva);

    find_game_dir();
    find_tracer();

    vise_hook_desc_v1 desc{};
    desc.size = sizeof desc;
    desc.target_rva = kHandlerRva;
    desc.detour = (void*)&detour;
    desc.original = (void**)&g_original;
    vise_status_t st = host->register_hook(host->ctx, &desc, &g_hook);
    if (st != VISE_OK) {
        logf(VISE_LOG_WARN, "AnythingGoes probe: hook refused (%s), police check not watched", vise_status_name(st));
        g_hook = {};
    }
    host->register_tick(host->ctx, &on_tick, nullptr, &g_tick);
    logf(VISE_LOG_INFO, "AnythingGoes probe 0.2.0: police check %s, Page Up capture %s",
         vise_handle_valid(g_hook) ? "watched (answers unchanged)" : "not watched", g_tracer_ok ? "ready" : "off");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_tracing && g_tracer_ok) g_tracer.set_enabled(g_tracer.ctx, 0);
    if (host && vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    if (host && vise_handle_valid(g_hook) && host->unregister_hook) host->unregister_hook(host->ctx, g_hook);
    g_host = nullptr;
}
