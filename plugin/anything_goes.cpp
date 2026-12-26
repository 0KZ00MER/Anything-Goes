// anything_goes.cpp - Anything Goes: keep the police vehicles and taxis you steal (VISE plugin, game build 1.0.2.1 only).
//
// The game refuses these vehicles in two ways: their mod kit carries tags that Moses' garage and the mod shops turn
// away, and that kit isn't one the collection can keep. For your vehicles only, this plugin answers "no" to those tag
// questions and gives the kit of the civilian version of the same model. The vehicle itself isn't changed.
//
// "Your vehicles" are the one you marked with Page Down (see scripts/anything_goes.luau, same key) and the registered
// ones, which the game links to their inventory entry each time it brings them out. Nothing is written to the save.

#include <windows.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "vise.h"
#include "vehicles.h"

namespace {

constexpr const char* kBuild = "1.0.2.1";
constexpr uint64_t kTagRva = 0x04A80E20;   // VEHICLE::_DOES_VEHICLE_HAVE_ANY_TAG(vehicle, tags)
constexpr uint64_t kItemRva = 0x04A829C0;  // VEHICLE::_GET_CURRENT_VEHICLE_ITEM(vehicle)
constexpr uint64_t kSizeRva = 0x03E867B0;  // MISC::GET_MODEL_DIMENSIONS(model, min, max)
constexpr uint64_t kLinkRva = 0x03E90980;  // INVENTORY::_SET_ITEM_FOR_ENTITY(inventory, entity, entry)

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{}, g_tag_hook{}, g_item_hook{}, g_link_hook{}, g_size_hook{};
bool g_key_down = false;

struct NativeCtx {  // the game's native call frame
    uint64_t* args;
    uint64_t* result;
    int32_t arg_count;
    int32_t reserved;
};
using HandlerFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
HandlerFn g_tag = nullptr, g_item = nullptr, g_link = nullptr, g_size = nullptr;
volatile uint64_t g_truck_model = 0;  // model of the marked vehicle when it's a truck, else 0
volatile LONG g_size_answers = 0;

void logf(vise_log_level_t level, const char* fmt, ...)
{
    if (!g_host) return;
    char buf[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_host->log(g_host->ctx, level, {buf, strlen(buf)});
}

// Vehicles the answers apply to: slot 0 is the marked one, the others are registered vehicles that are out.
constexpr int kMine = 33;
uint64_t g_mine[kMine][2];
int g_next = 1;
SRWLOCK g_lock = SRWLOCK_INIT;

bool is_mine(uint64_t a, uint64_t b)
{
    if (!a && !b) return false;
    bool found = false;
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i < kMine && !found; i++) found = g_mine[i][0] == a && g_mine[i][1] == b;
    ReleaseSRWLockShared(&g_lock);
    return found;
}

bool is_marked(uint64_t a, uint64_t b)
{
    AcquireSRWLockShared(&g_lock);
    const bool m = (a || b) && g_mine[0][0] == a && g_mine[0][1] == b;
    ReleaseSRWLockShared(&g_lock);
    return m;
}

void mark(uint64_t a, uint64_t b)
{
    AcquireSRWLockExclusive(&g_lock);
    g_mine[0][0] = a;
    g_mine[0][1] = b;
    ReleaseSRWLockExclusive(&g_lock);
}

void link_vehicle(uint64_t a, uint64_t b, bool linked)
{
    if (!a && !b) return;
    AcquireSRWLockExclusive(&g_lock);
    int at = 0;
    for (int i = 1; i < kMine; i++)
        if (g_mine[i][0] == a && g_mine[i][1] == b) at = i;
    if (!linked && at) g_mine[at][0] = g_mine[at][1] = 0;
    if (linked && !at) {
        g_mine[g_next][0] = a;
        g_mine[g_next][1] = b;
        g_next = g_next % (kMine - 1) + 1;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

// Script memory: read through the OS so that a bad pointer can't fault inside a native.
bool read_memory(uint64_t from, void* out, size_t n)
{
    SIZE_T got = 0;
    return from >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (const void*)from, out, n, &got) && got == n;
}

bool only_lock_tags(uint64_t array)
{
    // A script array: count at +8, element size (4) at +0x10, the tags from +0x28.
    struct { uint64_t type; uint32_t count, capacity; uint64_t element, flags, data_type; } head{};
    uint32_t tags[12];
    if (!read_memory(array, &head, sizeof head) || head.element != 4 || !head.count || head.count > 12 ||
        !read_memory(array + 0x28, tags, 4 * head.count))
        return false;
    for (uint32_t i = 0; i < head.count; i++) {
        bool lock = false;
        for (uint32_t t : kLockTags) lock |= t == tags[i];
        if (!lock) return false;
    }
    return true;
}

bool usable(const NativeCtx* c, int args) { return c && c->args && c->arg_count >= args && c->arg_count <= 32; }

// Sizes, metres: the game's Stanier G2, a car Moses' door lets in, rounded down.
constexpr float kDoorSize[3] = {2.2f, 5.4f, 1.5f};

// Shrinks a model's bounds to kDoorSize: around the centre for width and length, from the ground for height.
void shrink(float lo[3], float hi[3])
{
    for (int i = 0; i < 3; i++) {
        if (!(hi[i] - lo[i] > kDoorSize[i])) continue;
        if (i < 2) lo[i] = (lo[i] + hi[i] - kDoorSize[i]) / 2;
        hi[i] = lo[i] + kDoorSize[i];
    }
}

// Each detour notes the arguments first (the result may be written over them), then runs the game's own function.
// Test build: what the game asks about the marked truck, each different question once.
void log_question(uint64_t array)
{
    static uint32_t seen[32];
    static volatile LONG count = 0;
    struct { uint64_t type; uint32_t count, capacity; uint64_t element, flags, data_type; } head{};
    uint32_t tags[4] = {};
    if (!read_memory(array, &head, sizeof head) || head.element != 4 || !head.count) return;
    const uint32_t n = head.count < 4 ? head.count : 4;
    if (!read_memory(array + 0x28, tags, 4 * n)) return;
    const uint32_t id = (tags[0] * 31 + tags[1]) * 31 + tags[2] * 7 + tags[3] + head.count;
    for (uint32_t s : seen)
        if (s == id) return;
    const LONG at = InterlockedIncrement(&count) - 1;
    if (at >= 32) return;
    seen[at] = id;
    logf(VISE_LOG_INFO, "AnythingGoes: truck has tag? %u tag(s): %08X %08X %08X %08X", head.count, tags[0], tags[1],
         tags[2], tags[3]);
}

uint64_t tag_detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    auto* ctx = (NativeCtx*)a;
    const bool hide = usable(ctx, 3) && is_mine(ctx->args[0], ctx->args[1]) && only_lock_tags(ctx->args[2]);
    if (g_truck_model && usable(ctx, 3) && is_marked(ctx->args[0], ctx->args[1])) log_question(ctx->args[2]);
    const uint64_t r = g_tag(a, b, c, d);
    if (hide && ctx->result) *ctx->result = 0;
    return r;
}

uint64_t item_detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    auto* ctx = (NativeCtx*)a;
    const bool mine = usable(ctx, 2) && is_mine(ctx->args[0], ctx->args[1]);
    const uint64_t r = g_item(a, b, c, d);
    if (mine && ctx->result) {
        const Vehicle* p = find_vehicle((uint32_t)*ctx->result);
        if (p && p->answer) *ctx->result = (uint64_t)(int64_t)(int32_t)p->answer;
    }
    return r;
}

uint64_t size_detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    auto* ctx = (NativeCtx*)a;
    const bool truck = usable(ctx, 3) && ctx->args[0] && ctx->args[0] == g_truck_model;
    const uint64_t out_lo = truck ? ctx->args[1] : 0, out_hi = truck ? ctx->args[2] : 0;
    const uint64_t r = g_size(a, b, c, d);
    float lo[3], hi[3];
    if (truck && read_memory(out_lo, lo, sizeof lo) && read_memory(out_hi, hi, sizeof hi)) {
        const float was[3] = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
        shrink(lo, hi);
        memcpy((void*)out_lo, lo, sizeof lo);
        memcpy((void*)out_hi, hi, sizeof hi);
        const LONG n = InterlockedIncrement(&g_size_answers);
        if (n == 1 || n == 10 || n == 100 || n == 1000)
            logf(VISE_LOG_INFO, "AnythingGoes: truck size asked %ld time(s), %.2f x %.2f x %.2f answered as %.2f x %.2f x %.2f",
                 n, was[0], was[1], was[2], hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]);
    }
    return r;
}

uint64_t link_detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    auto* ctx = (NativeCtx*)a;
    uint64_t entry[2] = {};
    if (usable(ctx, 4) && read_memory(ctx->args[3], entry, sizeof entry))
        link_vehicle(ctx->args[1], ctx->args[2], entry[0] || entry[1]);  // empty entry = put away
    return g_link(a, b, c, d);
}

bool ask(uint64_t native, const uint64_t* args, uint32_t count, uint64_t out[2])
{
    vise_native_ctx_v1 c{};
    c.size = sizeof c;
    c.arg_count = count;
    for (uint32_t i = 0; i < count; i++) c.args[i] = args[i];
    if (g_host->invoke_native(g_host->ctx, native, &c) != VISE_OK) return false;
    out[0] = c.returns[0];
    out[1] = c.returns[1];
    return true;
}

bool game_in_front()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

bool held(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void VISE_CALL on_tick(void*, double)
{
    const bool down = held(VK_NEXT) && !held(VK_CONTROL) && !held(VK_SHIFT) && game_in_front();
    const bool pressed = down && !g_key_down;
    g_key_down = down;
    if (!pressed) return;
    uint64_t r[2] = {}, v[2] = {};
    if (!ask(0x6471F11FF69D8A77ull, nullptr, 0, r) || (!r[0] && !r[1])) return;  // PLAYER_PED_ID
    const uint64_t who[3] = {r[0], r[1], 0};
    if (!ask(0xE5D157829F6B52FEull, who, 3, v) || (!v[0] && !v[1])) return;  // GET_VEHICLE_PED_IS_USING
    if (!ask(0xDE8970004F3DF5DEull, v, 2, r)) return;                        // _GET_CURRENT_VEHICLE_ITEM
    const Vehicle* p = find_vehicle((uint32_t)r[0]);
    if (!p) return;  // not in the list, or already one of yours
    if (!p->answer) {
        logf(VISE_LOG_INFO, "AnythingGoes: %s can't be kept yet", p->name);
        return;
    }
    uint64_t model[2] = {};
    if (p->truck) ask(0x6DEF2C9A2589560Cull, v, 2, model);  // GET_ENTITY_MODEL
    mark(v[0], v[1]);
    g_truck_model = model[0];
    g_size_answers = 0;
    logf(VISE_LOG_INFO, "AnythingGoes: %s marked", p->name);
}

bool hook(uint64_t rva, HandlerFn detour, HandlerFn* original, vise_handle_t* handle)
{
    vise_hook_desc_v1 desc{};
    desc.size = sizeof desc;
    desc.target_rva = rva;
    desc.detour = (void*)detour;
    desc.original = (void**)original;
    const vise_status_t st = g_host->register_hook(g_host->ctx, &desc, handle);
    if (st == VISE_OK) return true;
    *handle = {};
    logf(VISE_LOG_WARN, "AnythingGoes: hook at %08llX refused (%s)", (unsigned long long)rva, vise_status_name(st));
    return false;
}

void unhook(const vise_host_api_v1* host)
{
    vise_handle_t* const all[] = {&g_size_hook, &g_link_hook, &g_item_hook, &g_tag_hook};
    for (vise_handle_t* h : all) {
        if (vise_handle_valid(*h) && host->unregister_hook) host->unregister_hook(host->ctx, *h);
        *h = {};
    }
}

const char kName[] = "Anything Goes";
const char kVersion[] = "1.2.0-dev1";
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
    if (!hooks || host->target_image(host->ctx, &image) != VISE_OK || image.build.len != strlen(kBuild) ||
        memcmp(image.build.data, kBuild, image.build.len) != 0) {
        logf(VISE_LOG_WARN, "AnythingGoes %s: needs game build %s and VISE hooks, staying off", kVersion, kBuild);
        return VISE_OK;
    }
    // All or nothing: half of them would register a vehicle the garage can't keep.
    if (!hook(kTagRva, &tag_detour, &g_tag, &g_tag_hook) || !hook(kItemRva, &item_detour, &g_item, &g_item_hook) ||
        !hook(kLinkRva, &link_detour, &g_link, &g_link_hook) || !hook(kSizeRva, &size_detour, &g_size, &g_size_hook)) {
        unhook(host);
        logf(VISE_LOG_WARN, "AnythingGoes %s: staying off (is another version of the mod installed?)", kVersion);
        return VISE_OK;
    }
    host->register_tick(host->ctx, &on_tick, nullptr, &g_tick);
    logf(VISE_LOG_INFO, "AnythingGoes %s: on, Page Down in a police vehicle or a taxi to keep it", kVersion);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!host) return;
    if (vise_handle_valid(g_tick)) host->unregister_tick(host->ctx, g_tick);
    unhook(host);
    g_host = nullptr;
}
