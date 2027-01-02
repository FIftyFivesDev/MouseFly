// MouseFly.dll 1.0.2: the mouse as an analog stick while mousefly.luau says that the player is flying.
// Tequila's native version reads all pads through SDL3.dll. This adds a virtual pad there whose left stick is the mouse, so
// the game moves elevator and ailerons itself. It stands at Tequila's import of GetRawInputData to count the mouse steps, and
// takes them out of the packet while steering, so that the camera stays where it is.
// It also shows the script Tequila's two key files, and changes single aircraft lines in them when the player picks a key in F4.
#include <windows.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char tag[8];                 // "MOUSEFL2"
    volatile LONG x, y, packets; // steps since the start: right and down are positive
    volatile LONG state;         // 0 waiting, 1 counting, 2 the import was not found
    volatile LONG sx, sy;        // the stick in thousandths: right and nose up are positive
    volatile LONG pad;           // 0 none yet, above 0 there, -1 refused
    volatile LONG steering;      // the mouse steers now: 1 both ways, 2 only up and down
    volatile LONG version;       // 7: knows "2", the stick held still for the weapon wheel; 8: the key files and all below; 9: knows "4"
    volatile LONG rev;           // odd while the texts are being changed
    volatile LONG len_b, len_c;  // bindings.ini at +0x1000, controls.ini at +0x7000, TEXT_MAX bytes at the most
    volatile LONG bind_done;     // the number of the last order carried out
    volatile LONG bind_error;    // 0, or Windows' error of it
    volatile LONG restart;       // controls.ini is not what it was when the game started
    volatile LONG blind;         // Tequila left the last mouse message unread: the camera gets nothing now
} Shared;
#define SHARED_ADDR ((LPVOID)(ULONG_PTR)0x4D4600000000ULL)
#define PAGE_BYTES 0x10000
#define TEXT_B 0x1000
#define TEXT_C 0x7000
#define TEXT_MAX 0x5000
#define MOUSE_PACKET ((UINT)(sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE)))
#define SETTLE_MS 20000 // ViewMemory takes the same import once, right after the start: come after it
#define GAME_DEAD 0.205 // the part of a stick that the game ignores (measured)
#define STALE_MS 2500   // the script writes once a second while flying: without it the mouse is the camera's again

typedef UINT (WINAPI *RawData)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
typedef LRESULT (WINAPI *WindowProc)(HWND, UINT, WPARAM, LPARAM);
static RawData g_next;
static WindowProc g_next_proc;
static Shared *g_page;
static wchar_t g_file[MAX_PATH], g_root[MAX_PATH];
static volatile LONG g_fly, g_gain = 3000, g_gain_y = 3000, g_back = 400, g_invert, g_look = 1, g_dead, g_look_key = VK_RBUTTON; // from the script

// The place where a module keeps the address of a function it imports.
static void **import_slot(HMODULE module, const char *dll, const char *fn) {
    const BYTE *m = (const BYTE *)module;
    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(m + ((const IMAGE_DOS_HEADER *)m)->e_lfanew);
    DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!at) return NULL;
    for (const IMAGE_IMPORT_DESCRIPTOR *d = (const IMAGE_IMPORT_DESCRIPTOR *)(m + at); d->Name; d++) {
        if (_stricmp((const char *)(m + d->Name), dll) != 0 || !d->OriginalFirstThunk) continue;
        const IMAGE_THUNK_DATA64 *name = (const IMAGE_THUNK_DATA64 *)(m + d->OriginalFirstThunk);
        void **slot = (void **)(m + d->FirstThunk);
        for (; name->u1.AddressOfData; name++, slot++)
            if (!IMAGE_SNAP_BY_ORDINAL64(name->u1.Ordinal) &&
                strcmp((const char *)((const IMAGE_IMPORT_BY_NAME *)(m + name->u1.AddressOfData))->Name, fn) == 0) return slot;
    }
    return NULL;
}
// Filled in by Windows yet? (A module can be seen while it is still loading.)
static BOOL slot_ready(void **slot) {
    MEMORY_BASIC_INFORMATION mi;
    return slot && VirtualQuery(*slot, &mi, sizeof mi) && mi.State == MEM_COMMIT &&
           (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
static BOOL slot_set(void **slot, void *to) {
    DWORD old, x;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return FALSE;
    InterlockedExchangePointer(slot, to);
    VirtualProtect(slot, sizeof *slot, old, &x);
    return TRUE;
}


// ---------------------------------------------------------------- the virtual pad (SDL 3.4, SDL_joystick.h)
typedef struct {
    UINT version;
    WORD type, padding, vendor, product, naxes, nbuttons, nballs, nhats, ntouchpads, nsensors, padding2[2];
    UINT button_mask, axis_mask;
    const char *name;
    const void *touchpads, *sensors;
    void *userdata;
    void (*update)(void *);
    void *set_player, *rumble, *rumble_triggers, *set_led, *send_effect, *sensors_enabled, *cleanup;
} VirtualDesc;
typedef UINT (*Attach)(const VirtualDesc *);
typedef void *(*OpenJoy)(UINT);
typedef BOOLEAN (*SetAxis)(void *, int, SHORT);
static SetAxis g_set_axis;
static void *volatile g_joy;

// Tequila hides the pointer with SetCursor(NULL): the flag stays set then, only the image is gone.
static BOOL pointer_visible(void) {
    CURSORINFO c = { .cbSize = sizeof c };
    return GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING) && c.hCursor != NULL;
}
static BOOL g_test;
static volatile LONG g_test_rmb;
static BOOL looking(void) { return g_look && (g_test ? g_test_rmb != 0 : (GetAsyncKeyState((int)g_look_key) & 0x8000) != 0); }

// A drone in its own first person view: no camera turns it there, the right stick does (measured: full stick, about 95 degrees a second).
// The stick follows the speed of the mouse and comes back by itself, so the drone stops when the mouse does.
#define TURN_S 0.2    // seconds for the way back
#define TURN_GAIN 2.5 // against the roll sensitivity
static void turn(BOOL on, double step, double dt) {
    static double stick;
    stick = on ? stick * exp(-dt / TURN_S) + step * TURN_GAIN : 0;
    if (stick > 2) stick = 2; // a quick swipe is more than a full stick: what is over is turned afterwards
    if (stick < -2) stick = -2;
    double way = fabs(stick) > 1 ? 1 : fabs(stick), out = way > 0.03 ? GAME_DEAD + (1 - GAME_DEAD) * way : 0;
    g_set_axis(g_joy, 2, (SHORT)lround((stick < 0 ? -out : out) * 32767));
}

// Tequila's SDL thread asks for the pad's state, some hundred times a second.
static void update(void *unused) {
    static double x, y;
    static LONG mx, my;
    static LARGE_INTEGER last;
    static ULONGLONG checked;
    static BOOL menu, checked_in;
    LARGE_INTEGER now, f;
    (void)unused;
    if (!g_joy) return;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    double dt = last.QuadPart ? (double)(now.QuadPart - last.QuadPart) / (double)f.QuadPart : 0;
    last = now;
    if (dt > 0.1) dt = 0.1;
    ULONGLONG t = GetTickCount64();
    if (!g_test && t - checked > 50) { checked = t; menu = pointer_visible(); }
    LONG nx = g_page->x, ny = g_page->y;
    if (!checked_in) { checked_in = TRUE; mx = nx; my = ny; } // first look: the steps made on foot do not count
    double dx = (double)(nx - mx), dy = (double)(ny - my);
    mx = nx; my = ny;
    BOOL hold = g_fly == 2, half = g_fly >= 3, side = g_fly == 4 || (g_fly == 3 && g_page->blind), fly = g_fly && (hold || !menu), steer = fly && !hold && (side || !looking());
    InterlockedExchange(&g_page->steering, steer ? (g_fly == 3 ? 2 : 1) : 0);
    if (!fly) x = y = 0;
    else {
        double keep = g_back > 0 ? exp(-dt * 1000.0 / g_back) : 1; // 0: it stays where it is put
        if (!hold) { x *= keep; y *= keep; }
        if (half) x = 0;
        if (steer) {
            double gain = g_gain / 1e6;
            x += half ? 0 : dx * gain;
            y += (g_invert ? dy : -dy) * g_gain_y / 1e6;
        }
        double r = sqrt(x * x + y * y);
        if (r > 1) { x /= r; y /= r; }
    }
    // The game's dead zone, stepped over.
    double r = sqrt(x * x + y * y), k = r > 0.0005 ? (g_dead / 1000.0 + (1 - g_dead / 1000.0) * r) / r : 0;
    double ox = x * k, oy = y * k;
    g_page->sx = (LONG)lround(ox * 1000);
    g_page->sy = (LONG)lround(oy * 1000);
    g_set_axis(g_joy, 0, (SHORT)lround(ox * 32767));
    g_set_axis(g_joy, 1, (SHORT)lround(oy * 32767)); // SDL's down is the stick pulled back: nose up
    turn(fly && side, steer ? dx * g_gain / 1e6 : 0, dt);
}

static void add_pad(void) {
    HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    Attach attach = sdl ? (Attach)(void *)GetProcAddress(sdl, "SDL_AttachVirtualJoystick") : NULL;
    OpenJoy open = sdl ? (OpenJoy)(void *)GetProcAddress(sdl, "SDL_OpenJoystick") : NULL;
    g_set_axis = sdl ? (SetAxis)(void *)GetProcAddress(sdl, "SDL_SetJoystickVirtualAxis") : NULL;
    if (!attach || !open || !g_set_axis) { g_page->pad = -1; return; }
    VirtualDesc d = { .version = sizeof d, .type = 1, .vendor = 0x045E, .product = 0x028E, .naxes = 6, .nbuttons = 15,
                      .button_mask = 0x7FFF, .axis_mask = 0x3F, .name = "Mouse Fly", .update = update };
    UINT id = attach(&d);
    void *joy = id ? open(id) : NULL;
    if (!joy) { g_page->pad = -1; return; }
    g_set_axis(joy, 4, -32768); // triggers at rest
    g_set_axis(joy, 5, -32768);
    InterlockedExchangePointer(&g_joy, joy);
    g_page->pad = (LONG)id;
}

// ---------------------------------------------------------------- the mouse
static __thread HRAWINPUT t_read; // the message Tequila read, on this thread
static UINT WINAPI counted(HRAWINPUT h, UINT what, LPVOID to, PUINT size, UINT header) {
    UINT got = g_next(h, what, to, size, header);
    if (what == RID_INPUT && to && got != (UINT)-1 && got >= MOUSE_PACKET) {
        RAWINPUT r;
        t_read = h;
        InterlockedExchange(&g_page->blind, 0);
        memcpy(&r, to, MOUSE_PACKET);
        if (r.header.dwType == RIM_TYPEMOUSE && !(r.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            InterlockedExchangeAdd(&g_page->x, r.data.mouse.lLastX);
            InterlockedExchangeAdd(&g_page->y, r.data.mouse.lLastY);
            InterlockedIncrement(&g_page->packets);
            if (g_page->steering) {
                if (g_page->steering == 1) r.data.mouse.lLastX = 0;
                r.data.mouse.lLastY = 0;
                memcpy(to, &r, MOUSE_PACKET);
            }
        }
    }
    return got;
}

// In some of the game's views (a drone race in first person) Tequila lets go of the mouse and leaves its messages unread. They still
// come, and end in DefWindowProcW: count them there. Nothing is registered and nobody loses the mouse.
static LRESULT WINAPI unread(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT) {
        if ((HRAWINPUT)lp != t_read) {
            RAWINPUT r;
            UINT size = sizeof r, got = (g_test ? g_next : GetRawInputData)((HRAWINPUT)lp, RID_INPUT, &r, &size, sizeof(RAWINPUTHEADER));
            if (got != (UINT)-1 && got >= MOUSE_PACKET && r.header.dwType == RIM_TYPEMOUSE && !(r.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                InterlockedExchange(&g_page->blind, 1);
                InterlockedExchangeAdd(&g_page->x, r.data.mouse.lLastX);
                InterlockedExchangeAdd(&g_page->y, r.data.mouse.lLastY);
                InterlockedIncrement(&g_page->packets);
            }
        }
        t_read = NULL; // the next message may get the same number
    }
    return g_next_proc(w, msg, wp, lp);
}

// ---------------------------------------------------------------- Tequila's key files
static DWORD read_text(const wchar_t *path, char *to, DWORD room) {
    DWORD got = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(f, &size) || size.QuadPart >= room || !ReadFile(f, to, room - 1, &got, NULL)) got = 0;
    CloseHandle(f);
    to[got] = 0;
    return got;
}

static BOOL there(const wchar_t *path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }

// Tequila takes the first controls.ini of these (its controls_ini.rs), and the last place if there is none yet.
static void controls_path(wchar_t *to) {
    wchar_t dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LARP_CONTROLS_INI", to, MAX_PATH);
    if (n && n < MAX_PATH && there(to)) return;
    const wchar_t *beside[] = { L"%ls\\native\\controls.ini", L"%ls\\controls.ini", L"%ls\\..\\controls.ini" };
    for (int i = 0; i < 3; i++) { _snwprintf(to, MAX_PATH, beside[i], g_root); to[MAX_PATH - 1] = 0; if (there(to)) return; }
    n = GetEnvironmentVariableW(L"LARP_DATA_DIR", dir, MAX_PATH);
    if (!n || n >= MAX_PATH) { _snwprintf(dir, MAX_PATH, L"%ls\\data", g_root); dir[MAX_PATH - 1] = 0; }
    _snwprintf(to, MAX_PATH, L"%ls\\7952987A\\controls.ini", dir);
    to[MAX_PATH - 1] = 0;
}
static void key_file(char which, wchar_t *to) {
    if (which == 'c') controls_path(to);
    else { _snwprintf(to, MAX_PATH, L"%ls\\bindings.ini", g_root); to[MAX_PATH - 1] = 0; }
}

// Only these lines are ever changed.
static BOOL may_change(char which, const char *line) {
    static const char *b[] = { "AircraftYawLeft", "AircraftYawRight", "AircraftRollLeft", "AircraftRollRight", "AircraftPitchForward", "AircraftPitchBack", "AircraftGear" };
    static const char *k[] = { "flight_fire", "flight_throttle_up", "flight_throttle_down", "flight_roll_left", "flight_roll_right" };
    if (which == 'b') { for (int i = 0; i < 7; i++) if (!strcmp(line, b[i])) return TRUE; }
    else if (which == 'c') { for (int i = 0; i < 5; i++) if (!strcmp(line, k[i])) return TRUE; }
    return FALSE;
}

// Puts "name = value" where the line is now, or at the end. Everything else stays byte for byte.
static BOOL upsert(char *text, size_t room, const char *name, const char *value) {
    size_t len = strlen(text), nl = strlen(name), vl = strlen(value);
    const char *eol = strstr(text, "\r\n") ? "\r\n" : "\n";
    if (len + nl + vl + 8 >= room) return FALSE;
    for (char *at = text; *at;) {
        char *end = at + strcspn(at, "\r\n"), *p = at;
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        if ((size_t)(end - p) > nl && !_strnicmp(p, name, nl)) {
            char *q = p + nl;
            while (q < end && (*q == ' ' || *q == '\t')) q++;
            if (q < end && *q == '=') {
                q++;
                while (q < end && *q == ' ') q++;
                char *stop = q;
                while (stop < end && *stop != ';' && *stop != '#') stop++; // a remark behind it stays
                while (stop > q && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
                memmove(q + vl, stop, strlen(stop) + 1);
                memcpy(q, value, vl);
                return TRUE;
            }
        }
        at = end + strspn(end, "\r\n");
    }
    if (len && text[len - 1] != '\n') strcat(text, eol);
    strcat(text, name); strcat(text, " = "); strcat(text, value); strcat(text, eol);
    return TRUE;
}

static DWORD save_text(const wchar_t *path, const char *text) {
    wchar_t other[MAX_PATH];
    DWORD put = 0, len = (DWORD)strlen(text), why = 0;
    if (wcslen(path) + 24 > MAX_PATH) return ERROR_FILENAME_EXCED_RANGE;
    wcscpy(other, path); wcscat(other, L".before-mousefly");
    if (there(path) && !there(other) && !CopyFileW(path, other, TRUE)) return GetLastError(); // the player's own, once
    wcscpy(other, path); wcscat(other, L".mousefly-new");
    HANDLE f = CreateFileW(other, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return GetLastError();
    if (!WriteFile(f, text, len, &put, NULL) || put != len) why = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
    CloseHandle(f);
    if (!why && !MoveFileExW(other, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) why = GetLastError();
    if (why) DeleteFileW(other);
    return why;
}

// "<number> b:AircraftYawLeft=A c:flight_fire=Mouse1 ...": all of it or nothing of a file.
static DWORD carry_out(const char *order) {
    static char text[2][TEXT_MAX + 512];
    BOOL changed[2] = { FALSE, FALSE };
    wchar_t path[2][MAX_PATH];
    char copy[1024], *next = NULL;
    for (int i = 0; i < 2; i++) {
        key_file(i ? 'c' : 'b', path[i]);
        if (!read_text(path[i], text[i], TEXT_MAX) && there(path[i])) {
            WIN32_FILE_ATTRIBUTE_DATA a;
            if (!GetFileAttributesExW(path[i], GetFileExInfoStandard, &a) || a.nFileSizeLow) return ERROR_READ_FAULT; // never write over what could not be read
        }
    }
    if (strlen(order) >= sizeof copy) return ERROR_INVALID_DATA;
    strcpy(copy, order);
    for (char *t = strtok_s(copy, " ", &next); t; t = strtok_s(NULL, " ", &next)) {
        char *is = strchr(t, '=');
        if (t[1] != ':') continue; // the number
        if (!is || !is[1]) return ERROR_INVALID_DATA;
        *is = 0;
        for (const char *v = is + 1; *v; v++) if (!isalnum((unsigned char)*v) && *v != ',') return ERROR_INVALID_DATA;
        if (!may_change(t[0], t + 2)) return ERROR_ACCESS_DENIED;
        int i = t[0] == 'c';
        if (i == 0 && !text[0][0]) return ERROR_FILE_NOT_FOUND; // bindings.ini is Tequila's to make
        if (!upsert(text[i], sizeof text[i], t + 2, is + 1)) return ERROR_INSUFFICIENT_BUFFER;
        changed[i] = TRUE;
    }
    for (int i = 0; i < 2; i++) if (changed[i]) { DWORD why = save_text(path[i], text[i]); if (why) return why; }
    return 0;
}

// Shows the script both files as they are now.
static void show_files(void) {
    static char now[2][TEXT_MAX], first[TEXT_MAX];
    static BOOL begun;
    static ULONGLONG at;
    ULONGLONG t = GetTickCount64();
    if (at && t - at < (g_test ? 20 : 500)) return;
    at = t;
    char *shown[2] = { (char *)g_page + TEXT_B, (char *)g_page + TEXT_C };
    DWORD len[2];
    wchar_t path[MAX_PATH];
    for (int i = 0; i < 2; i++) { key_file(i ? 'c' : 'b', path); len[i] = read_text(path, now[i], TEXT_MAX); if (!len[i]) now[i][0] = 0; }
    if (!begun) strcpy(first, now[1]);
    if (!begun || strcmp(now[0], shown[0]) || strcmp(now[1], shown[1])) {
        InterlockedIncrement(&g_page->rev);
        for (int i = 0; i < 2; i++) memcpy(shown[i], now[i], len[i] + 1);
        g_page->len_b = (LONG)len[0]; g_page->len_c = (LONG)len[1];
        g_page->restart = strcmp(first, now[1]) != 0;
        InterlockedIncrement(&g_page->rev);
    }
    begun = TRUE;
}

// ---------------------------------------------------------------- what the script says
// scripts\.data\mousefly.json, "fly": "<0 off, 1 on, 2 hold, 3 on, but left and right stay the camera's (a drone turns to it), 4 the same, and left and right are the right stick (its own first person view)> <roll gain> <back> <invert> <look> <dead zone> <beat> <look key> <nose gain>",
// "bind": an order for carry_out
static BOOL string_of(const char *json, const char *name, char *to, size_t room) {
    const char *p = strstr(json, name), *end;
    if (!p || !(p = strchr(p + strlen(name), ':')) || !(p = strchr(p, '"')) || !(end = strchr(++p, '"')) || (size_t)(end - p) >= room) return FALSE;
    memcpy(to, p, (size_t)(end - p));
    to[end - p] = 0;
    return TRUE;
}

static void read_script(void) {
    static char seen[128], order[1024];
    static ULONGLONG changed;
    static BOOL begun;
    static char text[16384];
    char line[1024];
    ULONGLONG now = GetTickCount64();
    BOOL have = read_text(g_file, text, sizeof text) != 0;
    if (have && string_of(text, "\"bind\"", line, sizeof line) && strcmp(line, order)) {
        strcpy(order, line);
        if (begun || g_test) { // (what the last game left there was done then)
            g_page->bind_error = (LONG)carry_out(line);
            g_page->bind_done = atoi(line);
        }
    }
    begun = TRUE;
    if (have && string_of(text, "\"fly\"", line, sizeof seen) && strcmp(line, seen)) {
        int on, gain, back, invert, look, dead, beat, key = VK_RBUTTON, gain_y = 0;
        if (sscanf(line, "%d %d %d %d %d %d %d %d %d", &on, &gain, &back, &invert, &look, &dead, &beat, &key, &gain_y) >= 7) {
            BOOL first = !seen[0]; // left over from the last game: wait for a new one
            strcpy(seen, line);
            if (!first || g_test) {
                changed = now;
                g_gain = gain; g_gain_y = gain_y > 0 ? gain_y : gain; g_back = back; g_invert = invert; g_look = look; g_dead = dead;
                if (key > 0 && key < 255) g_look_key = key;
                if (on && !g_joy && !g_page->pad) add_pad();
                g_fly = on;
            }
        }
    }
    if (g_fly && now - changed > STALE_MS) g_fly = 0;
}

static DWORD WINAPI worker(LPVOID unused) {
    (void)unused;
    g_test = GetEnvironmentVariableW(L"MOUSEFLY_TEST", NULL, 0) != 0;
    g_page = (Shared *)VirtualAlloc(SHARED_ADDR, PAGE_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_page) return 1;
    memcpy(g_page->tag, "MOUSEFL2", 8);
    g_page->version = 9;
    HMODULE host = NULL;
    for (int i = 0; i < 3000 && !(host = GetModuleHandleW(L"tequila_native.dll")); i++) Sleep(100); // 5 minutes
    if (!host) { g_page->state = 2; return 0; } // the classic launcher: not supported
    Sleep(g_test ? 100 : SETTLE_MS);
    void **slot = import_slot(host, "user32.dll", "GetRawInputData");
    for (int i = 0; slot && !slot_ready(slot) && i < 600; i++) Sleep(100);
    if (!slot || !slot_ready(slot)) { g_page->state = 2; return 0; }
    g_next = (RawData)*slot;
    g_page->state = slot_set(slot, (void *)counted) ? 1 : 2;
    void **proc = import_slot(host, "user32.dll", "DefWindowProcW");
    if (g_page->state == 1 && proc && slot_ready(proc)) { g_next_proc = (WindowProc)*proc; slot_set(proc, (void *)unread); }
    while (g_page->state == 1) { read_script(); show_files(); Sleep(g_test ? 10 : 50); }
    return 0;
}

__declspec(dllexport) void mousefly_test_rmb(LONG down) { g_test_rmb = down; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE self;
        DisableThreadLibraryCalls(inst);
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void *)counted, &self); // the import points here: stay
        // <root>\mods\MouseFly.dll -> <root>\scripts\.data\mousefly.json
        DWORD n = GetModuleFileNameW(inst, g_file, MAX_PATH);
        for (int up = 0; up < 2 && n; up++) { wchar_t *s = wcsrchr(g_file, L'\\'); if (s) *s = 0; }
        if (!n || wcslen(g_file) + 40 > MAX_PATH) return TRUE;
        wcscpy(g_root, g_file);
        wcscat(g_file, L"\\scripts\\.data\\mousefly.json");
        HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
