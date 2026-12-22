// anything_goes_probe.cpp - Anything Goes: police-flag probe (VISE plugin, research build).
//
// Hooks the handler of VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE (0x1A222320871FDED3) and only watches it:
// every call goes straight to the game's own function, that answer is never changed. Once a second it logs
// who asked (module + offset of the caller) and how many times, so that we can see which game systems ask
// "is this a police vehicle?" (Moses' Register screen, mod shops, police reactions...).
//
// Ctrl + Shift + Page Up (game in front): starts a capture of every native the game's scripts call, with VISE's own native
// tracer; the same keys again (or 60 s) stops it and writes the summary to AnythingGoes_trace_<n>.txt in the game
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
        log_line(VISE_LOG_WARN, "AnythingGoes probe: VISE's native tracer is not available, capture off");
        return;
    }
    TracerApi api{};
    if (!get(&api, sizeof api) || api.version != 1 || api.size < sizeof api) {
        log_line(VISE_LOG_WARN, "AnythingGoes probe: VISE's native tracer has another version, capture off");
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

// During a capture, every different call (arguments + answer) of the natives about vehicles, items and tags goes
// to AnythingGoes_trace_<n>_calls.txt with its time. The tracer's ring is read twice a second, before it wraps.
constexpr uint32_t kRing = 4096;
constexpr uint32_t kCallSlots = 1u << 16;
TraceEvent* g_ring = nullptr;
uint64_t* g_call_seen = nullptr;
uint32_t g_call_count = 0;
uint64_t g_last_seq = 0, g_first_us = 0, g_missed = 0;
double g_poll = 0;
FILE* g_calls = nullptr;

bool interesting(const TraceEvent& e)
{
    static const char* const kinds[] = {"VEHICLE::", "ITEMDATABASE::", "INVENTORY::", "DECORATOR::DECOR_GET",
                                        "DECORATOR::DECOR_EXIST", "MISC::_QUERY_DATA", "ENTITY::_HAS_ENTITY_TAG",
                                        "UIDATA", "DATABINDING", "UISTATE", "LOCALIZATION"};
    if (!e.name[0]) return true;
    for (const char* k : kinds)
        if (!strncmp(e.name, k, strlen(k))) return true;
    return false;
}

bool first_time(const TraceEvent& e)
{
    uint64_t key = e.hash;
    auto mix = [&key](uint64_t v) { key = (key ^ v) * 1099511628211ull; key ^= key >> 31; };
    for (uint32_t i = 0; i < 4 && i < e.arg_count; i++) mix(e.args[i]);
    mix(e.result);
    if (!key) key = 1;
    if (g_call_count > kCallSlots / 2) return false;
    for (uint32_t i = (uint32_t)key & (kCallSlots - 1);; i = (i + 1) & (kCallSlots - 1)) {
        if (g_call_seen[i] == key) return false;
        if (!g_call_seen[i]) {
            g_call_seen[i] = key;
            g_call_count++;
            return true;
        }
    }
}

void poll_calls()
{
    if (!g_calls) return;
    uint32_t n = g_tracer.snapshot_recent(g_tracer.ctx, g_ring, kRing);
    for (uint32_t i = 0; i < n && i < kRing; i++) {
        const TraceEvent& e = g_ring[i];
        if (e.seq <= g_last_seq) continue;
        if (g_last_seq && e.seq > g_last_seq + 1) g_missed += e.seq - g_last_seq - 1;
        g_last_seq = e.seq;
        if (!g_first_us) g_first_us = e.timestamp_us;
        if (!interesting(e) || !first_time(e)) continue;
        fprintf(g_calls, "%.2f\t0x%016llX\t%s\t", (double)(e.timestamp_us - g_first_us) / 1e6,
                (unsigned long long)e.hash, e.name[0] ? e.name : "(unnamed)");
        for (uint32_t a = 0; a < 4 && a < e.arg_count; a++) fprintf(g_calls, "%llX ", (unsigned long long)e.args[a]);
        fprintf(g_calls, "\t%llX\n", (unsigned long long)e.result);
    }
}

void open_calls()
{
    HANDLE heap = GetProcessHeap();
    if (!g_ring) g_ring = (TraceEvent*)HeapAlloc(heap, 0, sizeof(TraceEvent) * kRing);
    if (!g_call_seen) g_call_seen = (uint64_t*)HeapAlloc(heap, 0, sizeof(uint64_t) * kCallSlots);
    if (!g_ring || !g_call_seen) return;
    memset(g_call_seen, 0, sizeof(uint64_t) * kCallSlots);
    g_call_count = 0;
    g_last_seq = g_first_us = g_missed = 0;
    g_poll = 0;
    char path[MAX_PATH + 64];
    snprintf(path, sizeof path, "%s\\AnythingGoes_trace_%d_calls.txt", g_game_dir, g_trace_n);
    g_calls = fopen(path, "w");
    if (g_calls) fprintf(g_calls, "seconds\thash\tname\targs\tresult\n");
}

void close_calls()
{
    if (!g_calls) return;
    poll_calls();
    fprintf(g_calls, "# %u different calls, %llu calls missed between two reads\n", g_call_count,
            (unsigned long long)g_missed);
    fclose(g_calls);
    g_calls = nullptr;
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
    open_calls();
    logf(VISE_LOG_INFO, "AnythingGoes probe: capture %d started (game hook %s). Ctrl + Shift + Page Up again to stop.", g_trace_n,
         st.game_hook_active ? "on" : "OFF - nothing will be captured");
}

void stop_trace(const char* why)
{
    g_tracer.set_enabled(g_tracer.ctx, 0);
    g_tracing = false;
    close_calls();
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
    bool down = (GetAsyncKeyState(VK_PRIOR) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000) &&
                (GetAsyncKeyState(VK_SHIFT) & 0x8000) && game_in_front();
    bool pressed = down && !g_key_was_down;
    g_key_was_down = down;
    if (g_tracing) {
        g_trace_time += dt;
        g_poll += dt;
        if (g_poll >= 0.5) {
            g_poll = 0;
            poll_calls();
        }
        if (pressed) stop_trace("key");
        else if (g_trace_time >= kTraceMax) stop_trace("60 s limit");
    } else if (pressed) {
        start_trace();
    }
}

// ---- watched vehicle questions + spoof ---------------------------------------------------------------------
// Each hook runs the game's own function first and notes the answer. A question is logged once per different
// (vehicle, answer), so nothing has to be started by hand and the game doesn't slow down.
// Page Down marks the vehicle you're in: from then on, for that one vehicle only, _DOES_VEHICLE_HAVE_ANY_TAG answers
// "no" and _GET_CURRENT_VEHICLE_ITEM gives the civilian item (kPolice). Off at every start.
struct NativeCtx {  // the game's native call frame, build 1.0.2.1
    uint64_t* args;
    uint64_t* result;
    int32_t arg_count;
    int32_t reserved;
};

constexpr uint64_t kTagRva = 0x04A80E20;  // VEHICLE::_DOES_VEHICLE_HAVE_ANY_TAG(vehicle, tags)
constexpr uint64_t kItemRva = 0x04A829C0;      // VEHICLE::_GET_CURRENT_VEHICLE_ITEM(vehicle)
constexpr uint64_t kAddItemRva = 0x03E89270;   // INVENTORY::_INVENTORY_ADD_ITEM_BY_GUID(inventory, item)
constexpr uint64_t kCommitRva = 0x03E89820;    // INVENTORY::_INVENTORY_COMMIT_ITEM_CHANGE(inventory, ...)
constexpr uint64_t kMoveRva = 0x03E8AFA0;      // INVENTORY::_INVENTORY_MOVE_INVENTORY_ITEM(inventory, ...)
constexpr uint64_t kTransactionRva = 0x03E8B290;  // INVENTORY::_INVENTORY_SET_TRANSACTION_INFO(inventory, ...)
constexpr uint64_t kLinkRva = 0x03E90980;      // INVENTORY::_SET_ITEM_FOR_ENTITY(inventory, entity, item)
constexpr int kMaxTags = 12;

// A vehicle's item is its mod kit. A police car has another kit than the civilian car of the same model, and the
// collection only keeps the civilian one. This is every kit with the "police" tag in the game's own list (367 kits,
// build 1.0.2.1, docs/police-vehicles.md); one kit per model covers all its agencies and liveries.
struct Police {
    uint32_t kit;
    uint32_t civilian;  // 0 = the game has no civilian version of it: it can't be kept yet
    const char* name;
};
constexpr Police kPolice[] = {
    {0xF2ECAA9D, 0x8FC5D841, "'07 Bravado Buffalo"},
    {0xD5B0C1FB, 0xE61A7EEB, "'19 Bravado Buffalo"},
    {0xD64503B7, 0x55A7A961, "'95 Bravado Bison 900"},
    {0x07EF3140, 0xB662C1F3, "'98 Declasse Burrito"},
    {0x70612BE3, 0xB15D46FF, "Bravado Bison 1800"},
    {0x672D55BC, 0x90680C90, "Bravado Gauntlet Hellfire"},
    {0xEFA1BC7E, 0x1456E9C9, "Declasse Granger"},
    {0x0CC920FF, 0xAB6613EB, "Dinka Verus"},
    {0xFA0FA8ED, 0x31976EFF, "Dundreary Landstalker XL"},
    {0x40AAA8F5, 0xC5D61E8B, "Invetero Coquette D10"},
    {0x4990D39E, 0x49A3D05B, "Mer-Can Blast"},
    {0xBADBDC96, 0xC26DB349, "Pegassi Tempesta"},
    {0x186742C0, 0xDA5C6966, "Vapid Aleutian"},
    {0x5542604E, 0xA547B790, "Vapid Lowline"},
    {0x3EB95635, 0x9B6022CF, "Vapid Montagne"},
    {0xE94C8542, 0x4F76927A, "Vapid Stanier G2"},
    {0x685CBD1E, 0x6C8CF20D, "Western Sovereign 107"},
    {0x4AA3E1C7, 0, "'92 Mammoth Patriot"},
    {0x9E5792E8, 0, "'99 Interstate Stockade"},
    {0x015A4C8B, 0, "Airgator Airboat 09"},
    {0x9A153EB0, 0, "Brute Police Riot"},
    {0x0F10E079, 0, "Buckingham Police Maverick"},
    {0xAA075CF9, 0, "Decker Crake"},
    {0x7E85FC82, 0, "Dingus Como"},
    {0x6E7BB6C7, 0, "Dingus Garda"},
    {0x96948428, 0, "Hauners Brigade"},
    {0x24746B27, 0, "L35P"},
    {0x713D7D65, 0, "Rugger Rhode"},
};

const Police* find_police(uint32_t kit)
{
    for (const Police& p : kPolice)
        if (p.kit == kit) return &p;
    return nullptr;
}

// Tags that lock a vehicle out of Register or of a mod shop. For your registered vehicles only a question made of
// these alone is answered "no"; any other tag question gets the game's own answer. The vehicle marked by hand
// answers "no" to every tag question, to find out about other locks.
constexpr uint32_t kLockTags[] = {
    0x79FBB0C5,  // joaat("police"), asked by Moses' Register
    0x71F14BE8,  // joaat("emergency"), asked by Moses' Register
    0xD21F1E31,  // asked by the mod shop, name unknown
    0x51989E3E,  // set on the Marshall (monster truck), name unknown: also asked when a car is brought out
};

struct Watch {
    const char* what;
    uint64_t rva;
    int handle_cells;  // 2 = the first argument is an entity
    HandlerFn original;
    vise_handle_t hook;
};
Watch g_watch[] = {
    {"has any tag", kTagRva, 2, nullptr, {}},
    {"model has any tag", 0x04A810D0, 0, nullptr, {}},
    {"is stolen", 0x04A8A8A0, 2, nullptr, {}},
    {"model value", 0x04A86DB0, 0, nullptr, {}},
    {"vehicle item", kItemRva, 2, nullptr, {}},
    {"has all tags", 0x04A80DB0, 2, nullptr, {}},
    {"store state", 0x04A95AA0, 2, nullptr, {}},
    {"add to stored states", 0x04A7E690, 2, nullptr, {}},
    {"add to stored vehicles", 0x04A7E700, 2, nullptr, {}},
    {"update kept state", 0x04A96C00, 2, nullptr, {}},
    {"add inventory item", kAddItemRva, 0, nullptr, {}},
    {"commit item change", kCommitRva, 0, nullptr, {}},
    {"move inventory item", kMoveRva, 0, nullptr, {}},
    {"set transaction info", kTransactionRva, 0, nullptr, {}},
    {"link item to entity", kLinkRva, 0, nullptr, {}},
};
constexpr int kWatches = sizeof g_watch / sizeof g_watch[0];
constexpr int kFirstInventoryWatch = kWatches - 5;

struct Note {
    int watch;
    uint64_t args[3];
    uint64_t result;
    bool spoofed;
    uint32_t answered;  // what the game got instead
    int tag_count;
    uint32_t tags[kMaxTags];
    int raw_count;  // first cells of the tag argument, when its layout wasn't understood
    uint64_t raw[8];
};
constexpr int kNotes = 256;
Note g_notes[kNotes];  // ring, under g_note_lock
int g_note_head = 0, g_note_tail = 0;
long g_notes_lost = 0;
constexpr int kSeen = 1024;
uint64_t g_seen[kSeen];
int g_seen_n = 0;
SRWLOCK g_note_lock = SRWLOCK_INIT;

SRWLOCK g_mark_lock = SRWLOCK_INIT;
uint64_t g_mark[2] = {0, 0};  // the marked vehicle, 0 = spoof off
bool g_mark_key_down = false;

// Your registered vehicles that are out in the world. The game links each one to its entry in the player's
// inventory when it brings it out or registers it, and unlinks it (empty entry) when it puts it away. They get the
// same answers as the marked vehicle, without a key press.
constexpr int kOwned = 32;
uint64_t g_owned[kOwned][2];  // under g_mark_lock
int g_owned_next = 0;

void link_vehicle(uint64_t a, uint64_t b, bool linked)
{
    AcquireSRWLockExclusive(&g_mark_lock);
    int at = -1;
    for (int i = 0; i < kOwned; i++)
        if (g_owned[i][0] == a && g_owned[i][1] == b) at = i;
    if (!linked && at >= 0) g_owned[at][0] = g_owned[at][1] = 0;
    if (linked && at < 0) {
        g_owned[g_owned_next][0] = a;
        g_owned[g_owned_next][1] = b;
        g_owned_next = (g_owned_next + 1) % kOwned;
    }
    ReleaseSRWLockExclusive(&g_mark_lock);
}

// 0 = leave it alone, 1 = one of your registered vehicles, 2 = marked by hand
int spoof_level(uint64_t a, uint64_t b)
{
    if (!a && !b) return 0;
    AcquireSRWLockShared(&g_mark_lock);
    int level = g_mark[0] == a && g_mark[1] == b ? 2 : 0;
    for (int i = 0; i < kOwned && !level; i++) level = g_owned[i][0] == a && g_owned[i][1] == b ? 1 : 0;
    ReleaseSRWLockShared(&g_mark_lock);
    return level;
}

// Script memory: read through the OS so that a bad pointer can't fault inside a native.
bool read_memory(uint64_t from, void* out, size_t n)
{
    SIZE_T got = 0;
    return from >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (const void*)from, out, n, &got) && got == n;
}

void note(const Note& n)
{
    uint64_t key = 1469598103934665603ull;
    auto mix = [&key](uint64_t v) { key = (key ^ v) * 1099511628211ull; key ^= key >> 29; };
    mix((uint64_t)n.watch);
    mix(n.args[0]);
    mix(n.args[1]);
    if (n.watch >= kFirstInventoryWatch)
        for (int i = 0; i < n.raw_count; i++) mix(n.raw[i]);
    mix(n.result);
    mix(n.spoofed);
    for (int i = 0; i < n.tag_count; i++) mix(n.tags[i]);
    AcquireSRWLockExclusive(&g_note_lock);
    bool seen = false;
    for (int i = 0; i < g_seen_n && !seen; i++) seen = g_seen[i] == key;
    if (!seen) {
        if (g_seen_n == kSeen) g_seen_n = 0;
        g_seen[g_seen_n++] = key;
        int next = (g_note_head + 1) % kNotes;
        if (next == g_note_tail) g_notes_lost++;
        else {
            g_notes[g_note_head] = n;
            g_note_head = next;
        }
    }
    ReleaseSRWLockExclusive(&g_note_lock);
}

bool hide_tags(const Note& n)
{
    int level = spoof_level(n.args[0], n.args[1]);
    if (level != 1) return level == 2;
    for (int i = 0; i < n.tag_count; i++) {
        bool lock = false;
        for (uint32_t t : kLockTags) lock |= t == n.tags[i];
        if (!lock) return false;
    }
    return n.tag_count > 0;
}

template <int W>
uint64_t watched(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    auto* ctx = (NativeCtx*)a;
    Note n{};
    n.watch = W;
    // Arguments first: the result may be written over them.
    bool ok = ctx && ctx->args && ctx->arg_count >= 1 && ctx->arg_count <= 32;
    for (int i = 0; ok && i < 3 && i < ctx->arg_count; i++) n.args[i] = ctx->args[i];
    if (ok && g_watch[W].rva == kTagRva && ctx->arg_count >= 3) {
        // A script array: +8 count (low half) and capacity, +0x10 element size (4), the tags from +0x28.
        struct { uint64_t type; uint32_t count, capacity; uint64_t element, flags, data_type; } head{};
        if (read_memory(n.args[2], &head, sizeof head) && head.element == 4 && head.count > 0 &&
            head.count <= (uint32_t)kMaxTags && read_memory(n.args[2] + 0x28, n.tags, 4 * head.count))
            n.tag_count = (int)head.count;
        if (!n.tag_count && read_memory(n.args[2], n.raw, sizeof n.raw)) n.raw_count = 8;
    }
    const uint64_t rva = g_watch[W].rva;
    if (ok && (rva == kAddItemRva || rva == kCommitRva || rva == kMoveRva || rva == kTransactionRva) &&
        ctx->arg_count >= 2 && read_memory(n.args[1], n.raw, sizeof n.raw))
        n.raw_count = 8;
    if (ok && rva == kLinkRva && ctx->arg_count >= 4) {
        uint64_t item[2] = {};
        if (read_memory(ctx->args[3], item, sizeof item)) {
            link_vehicle(ctx->args[1], ctx->args[2], item[0] || item[1]);
            n.args[0] = ctx->args[2];
            n.raw[0] = item[0];
            n.raw[1] = item[1];
            n.raw_count = 2;
        }
    }
    uint64_t r = g_watch[W].original(a, b, c, d);
    if (ok && rva == kLinkRva) {  // returns nothing
        n.args[1] = n.args[2] = 0;
        note(n);
        return r;
    }
    if (!ok || !ctx->result) return r;
    n.result = *ctx->result;
    if (g_watch[W].rva == kTagRva && (uint32_t)n.result != 0 && hide_tags(n)) {
        *ctx->result = 0;
        n.spoofed = true;
    }
    if (g_watch[W].rva == kItemRva && spoof_level(n.args[0], n.args[1])) {
        const Police* p = find_police((uint32_t)n.result);
        if (p && p->civilian) {
            *ctx->result = (uint64_t)(int64_t)(int32_t)p->civilian;
            n.spoofed = true;
            n.answered = p->civilian;
        }
    }
    if (g_watch[W].handle_cells == 0) n.args[1] = n.args[2] = 0;
    note(n);
    return r;
}

void drain_notes()
{
    for (int lines = 0; lines < 40; lines++) {
        Note n;
        long lost = 0;
        AcquireSRWLockExclusive(&g_note_lock);
        bool any = g_note_tail != g_note_head;
        if (any) {
            n = g_notes[g_note_tail];
            g_note_tail = (g_note_tail + 1) % kNotes;
        } else {
            lost = g_notes_lost;
            g_notes_lost = 0;
        }
        ReleaseSRWLockExclusive(&g_note_lock);
        if (!any) {
            if (lost) logf(VISE_LOG_WARN, "AnythingGoes probe: %ld answer(s) not logged, too many at once", lost);
            return;
        }
        char tags[kMaxTags * 9 + 16] = {};
        for (int i = 0, at = 0; i < n.tag_count; i++) at += snprintf(tags + at, sizeof tags - at, " %08X", n.tags[i]);
        char raw[8 * 18 + 32] = {};
        for (int i = 0, at = 0; i < n.raw_count; i++)
            at += snprintf(raw + at, sizeof raw - at, "%s%llX", i ? " " : ", argument: ", (unsigned long long)n.raw[i]);
        const Watch& w = g_watch[n.watch];
        char instead[32] = {};
        if (n.spoofed) snprintf(instead, sizeof instead, ", answered %X instead", n.answered);
        if (w.handle_cells == 2)
            logf(VISE_LOG_INFO, "AnythingGoes probe: [%s] vehicle %llX -> %llX%s%s%s%s", w.what,
                 (unsigned long long)n.args[1], (unsigned long long)n.result, instead,
                 n.tag_count ? ", tags asked:" : "", tags, raw);
        else
            logf(VISE_LOG_INFO, "AnythingGoes probe: [%s] %llX -> %llX%s", w.what, (unsigned long long)n.args[0],
                 (unsigned long long)n.result, raw);
    }
}

bool player_vehicle(uint64_t out[2])
{
    vise_native_ctx_v1 c{};
    c.size = sizeof c;
    if (g_host->invoke_native(g_host->ctx, 0x6471F11FF69D8A77ull, &c) != VISE_OK) return false;  // PLAYER_PED_ID
    uint64_t ped[2] = {c.returns[0], c.returns[1]};
    if (!ped[0] && !ped[1]) return false;
    c = {};
    c.size = sizeof c;
    c.arg_count = 3;
    c.args[0] = ped[0];
    c.args[1] = ped[1];
    if (g_host->invoke_native(g_host->ctx, 0xE5D157829F6B52FEull, &c) != VISE_OK) return false;  // GET_VEHICLE_PED_IS_USING
    out[0] = c.returns[0];
    out[1] = c.returns[1];
    return out[0] || out[1];
}

void set_mark(uint64_t a, uint64_t b)
{
    AcquireSRWLockExclusive(&g_mark_lock);
    g_mark[0] = a;
    g_mark[1] = b;
    ReleaseSRWLockExclusive(&g_mark_lock);
}

// Page Down alone: the vehicle you're in becomes the marked one (pressing it again changes nothing). The Luau script
// anything_goes.luau listens to the same key, does the rest of the preparation and shows the message.
// Ctrl + Page Up: marked vehicle off.
void mark_tick()
{
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool on = (GetAsyncKeyState(VK_NEXT) & 0x8000) != 0 && !ctrl && !shift;
    const bool off = (GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0 && ctrl && !shift;
    const bool down = (on || off) && game_in_front();
    const bool pressed = down && !g_mark_key_down;
    g_mark_key_down = down;
    if (!pressed) return;
    if (off) {
        set_mark(0, 0);
        log_line(VISE_LOG_INFO, "AnythingGoes probe: spoof OFF");
        return;
    }
    uint64_t v[2] = {};
    if (!player_vehicle(v)) return;
    vise_native_ctx_v1 c{};
    c.size = sizeof c;
    c.arg_count = 2;
    c.args[0] = v[0];
    c.args[1] = v[1];
    const bool ok = g_host->invoke_native(g_host->ctx, 0xDE8970004F3DF5DEull, &c) == VISE_OK;  // _GET_CURRENT_VEHICLE_ITEM
    const Police* p = ok ? find_police((uint32_t)c.returns[0]) : nullptr;
    if (p && !p->civilian) {
        logf(VISE_LOG_WARN, "AnythingGoes probe: %s (item %08X) has no civilian version, not marked", p->name, p->kit);
        return;
    }
    set_mark(v[0], v[1]);
    logf(VISE_LOG_INFO, "AnythingGoes probe: spoof ON for vehicle %llX (%s, item %08X)", (unsigned long long)v[1],
         p ? p->name : "not a police vehicle, or already spoofed", ok ? (uint32_t)c.returns[0] : 0);
}

template <int W>
void hook_watch(const vise_host_api_v1* host)
{
    vise_hook_desc_v1 desc{};
    desc.size = sizeof desc;
    desc.target_rva = g_watch[W].rva;
    desc.detour = (void*)&watched<W>;
    desc.original = (void**)&g_watch[W].original;
    vise_status_t st = host->register_hook(host->ctx, &desc, &g_watch[W].hook);
    if (st != VISE_OK) {
        g_watch[W].hook = {};
        logf(VISE_LOG_WARN, "AnythingGoes probe: [%s] not watched (%s)", g_watch[W].what, vise_status_name(st));
    }
    if constexpr (W + 1 < kWatches) hook_watch<W + 1>(host);
}

double g_since = 0;
LONG64 g_overflow_logged = 0;

void VISE_CALL on_tick(void*, double dt)
{
    mark_tick();
    trace_tick(dt);
    g_since += dt;
    if (g_since < 1.0) return;
    g_since = 0;
    drain_notes();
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
const char kVersion[] = "0.9.0";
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
    hook_watch<0>(host);
    host->register_tick(host->ctx, &on_tick, nullptr, &g_tick);
    logf(VISE_LOG_INFO, "AnythingGoes probe 0.9.0: police check %s, Page Down = spoof the vehicle you're in, registered vehicles spoofed by themselves, Ctrl + Shift + Page Up capture %s",
         vise_handle_valid(g_hook) ? "watched (answers unchanged)" : "not watched", g_tracer_ok ? "ready" : "off");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_tracing && g_tracer_ok) g_tracer.set_enabled(g_tracer.ctx, 0);
    if (host && vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    for (auto& w : g_watch)
        if (host && vise_handle_valid(w.hook) && host->unregister_hook) host->unregister_hook(host->ctx, w.hook);
    if (host && vise_handle_valid(g_hook) && host->unregister_hook) host->unregister_hook(host->ctx, g_hook);
    g_host = nullptr;
}
