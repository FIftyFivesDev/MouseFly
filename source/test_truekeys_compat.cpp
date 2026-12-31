#include "truekeys_compat.cpp"
#include <cassert>

namespace {
RAWINPUT packet{};
LONG consumed_x{}, consumed_y{}, ownership{};
uint64_t output{};

UINT WINAPI sample_raw(HRAWINPUT, UINT, LPVOID data, PUINT, UINT) {
    constexpr UINT bytes = sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE);
    if (data) std::memcpy(data, &packet, bytes);
    return bytes;
}

LONG WINAPI consume(LONG x, LONG y) {
    consumed_x = x;
    consumed_y = y;
    return ownership;
}

LONG64 WINAPI sample_stick() { return static_cast<LONG64>(output); }
float filter_sample(const void*, float value, uint32_t flags) { return flags ? value : 0.0f; }
}

int main() {
    vise_target_image_info_v1 image{};
    image.base_address = 0x140000000ull;
    image.image_size = 0x0B06E000;
    image.build = {"1.0.2.1", 7};
    assert(supported_image(image));
    image.build = {"1.0.2.2", 7};
    assert(!supported_image(image));
    image.build = {"1.0.2.1", 7};
    image.image_size = kPadRequiredEnd - 1;
    assert(!supported_image(image));

    g_raw_original = sample_raw;
    g_mouse = consume;
    g_stick = sample_stick;
    g_action_original = filter_sample;
    packet.header.dwType = RIM_TYPEMOUSE;
    packet.data.mouse.lLastX = 29;
    packet.data.mouse.lLastY = -17;
    packet.data.mouse.usButtonFlags = RI_MOUSE_RIGHT_BUTTON_DOWN;
    RAWINPUT result{};
    UINT size = sizeof(result);
    g_truekeys_start = 1;
    g_truekeys_end = UINTPTR_MAX;
    g_enabled.store(true);

    ownership = 1;
    on_raw_mouse(nullptr, RID_INPUT, &result, &size, sizeof(RAWINPUTHEADER));
    assert(consumed_x == 29 && consumed_y == -17);
    assert(result.data.mouse.lLastX == 0 && result.data.mouse.lLastY == 0);
    assert(result.data.mouse.usButtonFlags == RI_MOUSE_RIGHT_BUTTON_DOWN);

    ownership = 2;
    on_raw_mouse(nullptr, RID_INPUT, &result, &size, sizeof(RAWINPUTHEADER));
    assert(result.data.mouse.lLastX == 29 && result.data.mouse.lLastY == 0);
    assert(result.data.mouse.usButtonFlags == RI_MOUSE_RIGHT_BUTTON_DOWN);

    packet.data.mouse.usFlags = MOUSE_MOVE_ABSOLUTE;
    on_raw_mouse(nullptr, RID_INPUT, &result, &size, sizeof(RAWINPUTHEADER));
    assert(result.data.mouse.lLastX == 29 && result.data.mouse.lLastY == -17);
    packet.data.mouse.usFlags = 0;

    int actions[5]{};
    for (size_t i = 0; i < g_axis_states.size(); ++i) g_axis_states[i].store(&actions[i]);
    output = 0x180017fffull;
    assert(on_filter_action(&actions[0], 0.25f, 1) == 1.0f);
    assert(on_filter_action(&actions[1], 0.25f, 1) == -1.0f);
    assert(on_filter_action(&actions[2], 0.25f, 1) == 1.0f);
    assert(on_filter_action(&actions[3], 0.25f, 1) == -1.0f);
    assert(on_filter_action(&actions[4], 0.25f, 1) == 0.25f);
    assert(on_filter_action(&actions[0], 0.25f, 0) == 0.0f);
    output = 0x100000000ull;
    assert(on_filter_action(&actions[0], 0.25f, 1) == 0.25f);
    output = 0;
    assert(on_filter_action(&actions[1], -0.5f, 1) == -0.5f);

    g_truekeys_end = 1; // unrelated Windows callers keep their original data
    on_raw_mouse(nullptr, RID_INPUT, &result, &size, sizeof(RAWINPUTHEADER));
    assert(result.data.mouse.lLastX == 29 && result.data.mouse.lLastY == -17);
    g_truekeys_end = UINTPTR_MAX;
    g_enabled.store(false);
    output = 0x180017fffull;
    assert(on_filter_action(&actions[0], 0.25f, 1) == 0.25f);
    on_raw_mouse(nullptr, RID_INPUT, &result, &size, sizeof(RAWINPUTHEADER));
    assert(result.data.mouse.lLastX == 29 && result.data.mouse.lLastY == -17);

    UINT before_size = 0, after_size = 0;
    const UINT before = GetRawInputData(nullptr, RID_INPUT, nullptr, &before_size, sizeof(RAWINPUTHEADER));
    assert(hook_raw_mouse());
    const UINT after = GetRawInputData(nullptr, RID_INPUT, nullptr, &after_size, sizeof(RAWINPUTHEADER));
    assert(after == before && after_size == before_size);
}
