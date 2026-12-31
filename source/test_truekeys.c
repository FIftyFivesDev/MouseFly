#include <assert.h>
#include "mousefly.c"

int main(void) {
    Shared page = {0};
    Stick stick = {0};
    g_page = &page;
    g_test = TRUE;
    g_gain = g_gain_y = 4000;
    g_back = 0;
    assert(mousefly_truekeys_connect_v1());
    assert(!mousefly_truekeys_mouse_v1(100, 100));

    g_use_truekeys = 1;
    g_fly = 1;
    update_stick(&stick, 0, 0, g_fly, TRUE);
    assert(mousefly_truekeys_stick_v1() == ((LONG64)1 << 32));
    assert(mousefly_truekeys_mouse_v1(100, -50) == 1);
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    LONG64 axes = mousefly_truekeys_stick_v1();
    assert((SHORT)axes == 13107);
    assert((SHORT)(axes >> 16) == 6553);

    mousefly_test_rmb(1);
    assert(!mousefly_truekeys_mouse_v1(-30, 30));
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    assert(mousefly_truekeys_stick_v1() == axes);
    mousefly_test_rmb(0);

    g_fly = 2;
    assert(!mousefly_truekeys_mouse_v1(-30, 30));
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    assert(mousefly_truekeys_stick_v1() == axes);

    // The plane's finite return time moves the stick back toward center.
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_fly = 1;
    g_back = 100;
    stick.last.QuadPart -= frequency.QuadPart / 10;
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    const LONG64 returning = mousefly_truekeys_stick_v1();
    assert((SHORT)returning > 0 && (SHORT)returning < (SHORT)axes);
    assert((SHORT)(returning >> 16) > 0 && (SHORT)(returning >> 16) < (SHORT)(axes >> 16));

    // The drone leaves horizontal movement to the camera and reports pitch only.
    g_fly = 3;
    g_back = 0;
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    const LONG previous_x = g_bridge_x;
    const LONG previous_y = g_bridge_y;
    assert(mousefly_truekeys_mouse_v1(100, -50) == 2);
    assert(g_bridge_x == previous_x && g_bridge_y == previous_y - 50);
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    const LONG64 drone = mousefly_truekeys_stick_v1();
    assert((SHORT)drone == 0 && (SHORT)(drone >> 16) > 0);

    g_fly = 0;
    update_stick(&stick, g_bridge_x, g_bridge_y, g_fly, TRUE);
    assert(mousefly_truekeys_stick_v1() == 0);

    g_fly = 1;
    g_use_truekeys = 0;
    assert(!mousefly_truekeys_mouse_v1(100, 100));
    assert(mousefly_truekeys_stick_v1() == 0);
    mousefly_truekeys_disconnect_v1();
    assert(!page.truekeys);
    return 0;
}
