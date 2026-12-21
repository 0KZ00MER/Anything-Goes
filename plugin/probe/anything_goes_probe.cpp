// anything_goes_probe.cpp - Anything Goes: police-flag probe (VISE plugin, research build).
//
// Hooks the handler of VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE (0x1A222320871FDED3) and only watches it:
// every call goes straight to the game's own function, the answer is never changed. Once a second it logs
// who asked (module + offset of the caller) and how many times, so that we can see which game systems ask
// "is this a police vehicle?" (Moses' Register screen, mod shops, police reactions...).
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

double g_since = 0;
LONG64 g_overflow_logged = 0;

void VISE_CALL on_tick(void*, double dt)
{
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
const char kVersion[] = "0.1.0";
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

    vise_hook_desc_v1 desc{};
    desc.size = sizeof desc;
    desc.target_rva = kHandlerRva;
    desc.detour = (void*)&detour;
    desc.original = (void**)&g_original;
    vise_status_t st = host->register_hook(host->ctx, &desc, &g_hook);
    if (st != VISE_OK) {
        logf(VISE_LOG_WARN, "AnythingGoes probe: hook refused (%s), staying off", vise_status_name(st));
        return VISE_OK;
    }
    host->register_tick(host->ctx, &on_tick, nullptr, &g_tick);
    log_line(VISE_LOG_INFO, "AnythingGoes probe 0.1.0: watching the police check (answers unchanged)");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (host && vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    if (host && vise_handle_valid(g_hook) && host->unregister_hook) host->unregister_hook(host->ctx, g_hook);
    g_host = nullptr;
}
