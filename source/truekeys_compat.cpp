#include <windows.h>
#include <intrin.h>
#include <MinHook.h>
#include <vise.hpp>

#include <atomic>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>

namespace {

using RawInput = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using Connect = BOOL(WINAPI*)();
using Disconnect = void(WINAPI*)();
using Mouse = LONG(WINAPI*)(LONG, LONG);
using Stick = LONG64(WINAPI*)();
using FilterAction = float(*)(const void*, float, uint32_t);
using ResolveAction = const BYTE*(*)(const BYTE*, uint8_t, uint16_t, uint8_t);

constexpr uint64_t kActionFilterRva = 0x04DB86A0;
constexpr uint8_t kActionFilterStart[] = {0x0F, 0xB6, 0x51, 0x46, 0x44, 0x89, 0xC0, 0xC5, 0xF8, 0x57, 0xC0};
constexpr uint64_t kResolveActionRva = 0x0501BDD0;
constexpr uint8_t kResolveActionStart[] = {0x66, 0x45, 0x85, 0xC0, 0x48, 0x89, 0xC8, 0x0F, 0x95, 0xC1};
constexpr uint64_t kPlayerPadRva = 0x0AB778D0;
constexpr size_t kBindingOffset = 0x2A50;
constexpr size_t kBindingStride = 4;
constexpr size_t kActionStateOffset = 0xD0;
constexpr std::array<uint16_t, 4> kAxes = {0x0DA, 0x0E0, 0x0DD, 0x0E3}; // aircraft roll/pitch, then plane roll/pitch
constexpr uint64_t kPadRequiredEnd = kPlayerPadRva + kBindingOffset + (kAxes.back() + 1) * kBindingStride;
constexpr char kGameBuild[] = "1.0.2.1";

vise::Host g_host{nullptr};
vise_handle_t g_tick{}, g_action_hook{};
RawInput g_raw_original{};
FilterAction g_action_original{};
Mouse g_mouse{};
Stick g_stick{};
Disconnect g_disconnect{};
uintptr_t g_truekeys_start{}, g_truekeys_end{}, g_game_base{};
std::array<std::atomic<const void*>, kAxes.size()> g_axis_states{};
std::atomic<bool> g_axes_read{false};
bool g_axes_reported{};
std::atomic<bool> g_enabled{false};
bool g_raw_hook{};
bool g_finished{};

struct Motion { LONG x, y; };

constexpr Motion camera_motion(LONG ownership, LONG x, LONG y) {
    if (ownership == 1) return {0, 0};
    if (ownership == 2) return {x, 0};
    return {x, y};
}

constexpr bool active_stick(uint64_t packed) { return (packed & (uint64_t{1} << 32)) != 0; }
constexpr float stick_axis(uint16_t axis) { return static_cast<int16_t>(axis) / 32767.0f; }

bool supported_image(const vise_target_image_info_v1& image) {
    // VISE matches the game build even if the runner exposes different PE metadata.
    // register_hook also checks the actual writer instructions before installing.
    return image.base_address && image.image_size >= kPadRequiredEnd &&
           image.build.data && image.build.len == sizeof(kGameBuild) - 1 &&
           std::memcmp(image.build.data, kGameBuild, sizeof(kGameBuild) - 1) == 0;
}

bool from_truekeys(uintptr_t address) {
    return address >= g_truekeys_start && address < g_truekeys_end;
}

UINT WINAPI on_raw_mouse(HRAWINPUT input, UINT command, LPVOID data, PUINT size, UINT header_size) {
    constexpr UINT packet_size = sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE);
    const UINT got = g_raw_original(input, command, data, size, header_size);
    if (command != RID_INPUT || !data || got == UINT(-1) || got < packet_size ||
        !g_enabled.load(std::memory_order_acquire) ||
        !from_truekeys(reinterpret_cast<uintptr_t>(_ReturnAddress()))) return got;

    RAWINPUT mouse{};
    std::memcpy(&mouse, data, packet_size);
    if (mouse.header.dwType != RIM_TYPEMOUSE || (mouse.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return got;
    auto& motion = mouse.data.mouse;
    if (motion.lLastX == 0 && motion.lLastY == 0) return got;
    const LONG ownership = g_mouse(motion.lLastX, motion.lLastY);
    if (ownership) {
        const auto remaining = camera_motion(ownership, motion.lLastX, motion.lLastY);
        motion.lLastX = remaining.x;
        motion.lLastY = remaining.y;
        std::memcpy(data, &mouse, packet_size);
    }
    return got;
}

float on_filter_action(const void* state, float value, uint32_t flags) {
    if (state && g_enabled.load(std::memory_order_acquire)) {
        for (size_t index = 0; index < g_axis_states.size(); ++index) {
            if (state != g_axis_states[index].load(std::memory_order_relaxed)) continue;
            const auto packed = static_cast<uint64_t>(g_stick());
            if (active_stick(packed)) {
                const auto axis = stick_axis(static_cast<uint16_t>(packed >> ((index % 2) * 16)));
                if (std::abs(axis) > std::abs(value)) {
                    value = axis;
                    g_axes_read.store(true, std::memory_order_relaxed);
                }
            }
            break;
        }
    }
    // Keep the game's own action enablement and scaling.
    return g_action_original(state, value, flags);
}

template <typename T>
T read_field(const BYTE* object, size_t offset) {
    T value{};
    std::memcpy(&value, object + offset, sizeof(value));
    return value;
}

void update_axis_states() {
    if (!active_stick(static_cast<uint64_t>(g_stick()))) return;

    const auto pad = reinterpret_cast<const BYTE*>(g_game_base + kPlayerPadRva);
    const auto actions = read_field<const BYTE*>(pad, 0x308);
    const auto scheme = read_field<uint8_t>(pad, 0x2A45);
    const auto resolve = reinterpret_cast<ResolveAction>(g_game_base + kResolveActionRva);
    for (size_t index = 0; index < kAxes.size(); ++index) {
        const auto binding = kBindingOffset + kBindingStride * kAxes[index];
        const auto entry = read_field<uint16_t>(pad, binding);
        const auto binding_scheme = read_field<uint8_t>(pad, binding + 2);
        const auto action = actions && entry && binding_scheme ? resolve(actions, scheme, entry, binding_scheme) : nullptr;
        g_axis_states[index].store(action ? action + kActionStateOffset : nullptr, std::memory_order_relaxed);
    }
}

template <typename Function>
Function symbol(HMODULE module, const char* name) {
    return reinterpret_cast<Function>(GetProcAddress(module, name));
}

bool hook_raw_mouse() {
    if (g_raw_hook) return true;
    const auto target = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetRawInputData"));
    if (!target || MH_Initialize() != MH_OK) return false;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&on_raw_mouse),
                      reinterpret_cast<void**>(&g_raw_original)) != MH_OK ||
        MH_EnableHook(target) != MH_OK) {
        MH_Uninitialize();
        return false;
    }
    // Keep this passive hook and its trampoline resident until the process exits.
    g_raw_hook = true;
    return true;
}

void VISE_CALL on_tick(void*, double) {
    if (g_enabled.load(std::memory_order_acquire)) {
        update_axis_states();
        if (!g_axes_reported && g_axes_read.load(std::memory_order_relaxed)) {
            g_axes_reported = true;
            g_host.log(VISE_LOG_INFO, "MouseFly TrueKeys: game read a MouseFly aircraft axis.");
        }
        return;
    }
    if (g_finished) return;
    const HMODULE truekeys = GetModuleHandleW(L"amd_fidelityfx_loader_xbox.dll");
    const HMODULE mousefly = GetModuleHandleW(L"MouseFly.dll");
    if (!truekeys || !mousefly || !GetProcAddress(truekeys, "truekeys_dll_main")) return;
    const auto connect = symbol<Connect>(mousefly, "mousefly_truekeys_connect_v1");
    g_disconnect = symbol<Disconnect>(mousefly, "mousefly_truekeys_disconnect_v1");
    g_mouse = symbol<Mouse>(mousefly, "mousefly_truekeys_mouse_v1");
    g_stick = symbol<Stick>(mousefly, "mousefly_truekeys_stick_v1");
    if (!connect || !g_disconnect || !g_mouse || !g_stick) {
        g_finished = true;
        g_host.log(VISE_LOG_WARN, "MouseFly TrueKeys: install the MouseFly.dll supplied with this add-on.");
        return;
    }

    if (g_action_hook.id == 0) {
        vise_target_image_info_v1 image{};
        if (g_host.target_image(&image) != VISE_OK) return;
        g_finished = true;
        if (!supported_image(image)) {
            g_host.log(VISE_LOG_WARN, "MouseFly TrueKeys: unsupported game image.");
            return;
        }
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(truekeys);
        const auto pe = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(truekeys) + dos->e_lfanew);
        g_truekeys_start = reinterpret_cast<uintptr_t>(truekeys);
        g_truekeys_end = g_truekeys_start + pe->OptionalHeader.SizeOfImage;
        g_game_base = image.base_address;
        std::array<uint8_t, sizeof(kResolveActionStart)> resolver_bytes{};
        SIZE_T read{};
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(g_game_base + kResolveActionRva),
                               resolver_bytes.data(), resolver_bytes.size(), &read) ||
            read != resolver_bytes.size() ||
            std::memcmp(resolver_bytes.data(), kResolveActionStart, resolver_bytes.size()) != 0) {
            g_host.log(VISE_LOG_WARN, "MouseFly TrueKeys: unexpected game action resolver.");
            return;
        }

        const auto status = g_host.register_hook(kActionFilterRva, &on_filter_action, &g_action_original, &g_action_hook, kActionFilterStart);
        if (status != VISE_OK) {
            char msg[110];
            std::snprintf(msg, sizeof(msg), "MouseFly TrueKeys: the flight action hook is unavailable (VISE status %d).", static_cast<int>(status));
            g_host.log(VISE_LOG_WARN, msg);
            return;
        }
        if (!hook_raw_mouse()) {
            (void)g_host.unregister_hook(g_action_hook);
            g_action_hook = {};
            g_host.log(VISE_LOG_WARN, "MouseFly TrueKeys: Windows raw input hook is unavailable.");
            return;
        }
        g_finished = false;
    }

    if (!connect()) return;
    g_enabled.store(true, std::memory_order_release);
    g_finished = true;
    g_host.log(VISE_LOG_INFO, "MouseFly TrueKeys: add-on connected (airplanes and helicopters).");
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    const vise::Host api(host);
    if (const auto status = api.check(); status != VISE_OK) return status;
    if (const auto status = vise::fill_info(info, "mousefly-truekeys", "0.1.2", "MouseFly");
        status != VISE_OK) return status;
    if (!GetModuleHandleW(L"tequila_native.dll") || !api.has_hooks()) return VISE_OK;

    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&on_raw_mouse), &self)) return VISE_ERR_UNAVAILABLE;
    g_host = api;
    g_finished = false;
    g_axes_read.store(false, std::memory_order_relaxed);
    g_axes_reported = false;
    return api.register_tick(&on_tick, nullptr, &g_tick);
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (g_host.get() != host) return;
    g_enabled.store(false, std::memory_order_release);
    if (g_disconnect) g_disconnect();
    for (auto& state : g_axis_states) state.store(nullptr, std::memory_order_relaxed);
    g_action_hook = {};
    g_tick = {};
    g_host = vise::Host(nullptr);
}

static_assert(camera_motion(0, 23, -10).y == -10);
static_assert(camera_motion(1, 23, -10).x == 0 && camera_motion(1, 23, -10).y == 0);
static_assert(camera_motion(2, 23, -10).x == 23 && camera_motion(2, 23, -10).y == 0);
static_assert(active_stick(0x100000000ull) && !active_stick(0));
static_assert(stick_axis(0x8001) == -1.0f && stick_axis(0x7fff) == 1.0f);
