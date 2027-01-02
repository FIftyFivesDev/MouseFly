--!strict
-- MouseFly 1.0.2: fly planes and helicopters with the mouse. Single-player only.
--   Mouse   is the stick: the game moves elevator and ailerons itself
--   RMB     held: the mouse looks around as usual
--   Tab     held: the mouse is on the weapon wheel
--   LMB     fires the aircraft's own weapons, if the game gave it any
--   Drones  turn to the camera: there left / right stays the camera's, and up / down is the stick
-- The mod's own keys (throttle, fire, look around) can be changed in F4; the DLL writes them to controls.ini. The launcher's keys
-- (nose, roll, yaw, gear in bindings.ini) are only read, to find conflicts.
-- MouseFly.dll (in mods) makes the mouse a pad's left stick. This script only tells it when the player is flying and how he
-- wants it. It never touches the camera or the way the aircraft flies: centring the view is the game's own option.
local VERSION = "1.0.2"
local TAG = "mousefly: "
local SEAT_SIG = "h,i32->h"
local MenuBridge = require("menu_bridge")

local SENS: { { any } } = { { "Lowest", 1000 }, { "Low", 2000 }, { "Medium", 4000 }, { "High", 7000 }, { "Very high", 12000 } } -- millionths of the full stick per mouse step
local BACK: { { any } } = { { "Quick", 400 }, { "Normal", 1500 }, { "Slow", 4000 }, { "Stays", 0 } } -- ms; 400 as the normal one felt cut off after small movements
-- The game itself ignores the first 205 thousandths of the stick (measured, 51 samples). The DLL skips as much as is given here;
-- what is left of the 205 is the dead zone that the player feels: none, 4, 8 or 15 % of the way.
local DEAD: { { any } } = { { "None", 205 }, { "Small", 172 }, { "Medium", 136 }, { "Large", 65 } }

local function log(m: string)
    vise.log(TAG .. m)
end
if not vise.native.available() then
    log("no natives, not running")
    return
end

local reported: { [string]: boolean } = {}
local function call(name: string, sig: string, ...: any): (any, any, any)
    local ok, a, b, c = pcall(vise.native.call, name, sig, ...)
    if ok then
        return a, b, c
    end
    if not reported[name] then
        reported[name] = true
        log("error in " .. name .. ": " .. tostring(a))
    end
    return nil, nil, nil
end
local PAGE = 0x4D4600000000
type Dll = { state: number, x: number, y: number, pad: number, steering: boolean, version: number, rev: number, len_b: number, len_c: number, done: number, failed: number, restart: boolean, blind: boolean }
local function dll(): Dll?
    local ok, b = pcall(vise.memory.read, PAGE, 72)
    if not ok or type(b) ~= "buffer" or buffer.readstring(b, 0, 8) ~= "MOUSEFL2" then
        return nil
    end
    return { state = buffer.readi32(b, 20), x = buffer.readi32(b, 24) / 1000, y = buffer.readi32(b, 28) / 1000,
        pad = buffer.readi32(b, 32), steering = buffer.readi32(b, 36) ~= 0, version = buffer.readi32(b, 40),
        rev = buffer.readi32(b, 44), len_b = buffer.readi32(b, 48), len_c = buffer.readi32(b, 52), done = buffer.readi32(b, 56), failed = buffer.readi32(b, 60), restart = buffer.readi32(b, 64) ~= 0, blind = buffer.readi32(b, 68) ~= 0 }
end

-- Options (F4, Mods) ---------------------------------------------------------------------------
local opt: { [string]: boolean } = { plane = true, heli = true, invert = true, look = true }
for k, default in opt do
    local saved = vise.storage.get(k)
    opt[k] = if type(saved) == "boolean" then saved else default
end
local function level(name: string, list: { any }, default: number): number
    local saved = vise.storage.get(name)
    return if type(saved) == "number" and list[saved] ~= nil then saved else default
end
-- A helicopter levels out as soon as the stick is in the middle, so its stick stays where it is put.
local back, back_heli = level("back", BACK, 2), level("back_heli", BACK, 4)
-- A stick that stays is easier to bring back to the middle with a small dead zone.
local dead, dead_heli = level("dead", DEAD, 1), level("dead_heli", DEAD, 2)
-- Up to 0.11 there was one sensitivity, without Lowest. It becomes the nose's; roll starts one step lower, for that was too much.
local once = vise.storage.get("sens")
local was: number = if type(once) == "number" and SENS[once + 1] ~= nil then once + 1 else 3
local sens_roll, sens_nose = level("sens_roll", SENS, if type(once) == "number" then was - 1 else 2), level("sens_nose", SENS, was)

-- Keys -------------------------------------------------------------------------------------------
-- Windows' code, the name Tequila's files use, and other names it takes.
local KEYS: { { any } } = {
    { 1, "Mouse1", "LMB", "LEFTMOUSE" }, { 2, "Mouse2", "RMB", "RIGHTMOUSE" }, { 4, "Mouse3", "MMB" }, { 5, "Mouse4", "XBUTTON1" }, { 6, "Mouse5", "XBUTTON2" },
    { 8, "Backspace", "BACK" }, { 9, "Tab" }, { 13, "Enter", "RETURN" }, { 0x14, "CapsLock", "CAPS" }, { 32, "Space", "SPACEBAR" },
    { 0xA0, "LShift", "LEFTSHIFT", "LEFT_SHIFT" }, { 0xA1, "RShift", "RIGHTSHIFT", "RIGHT_SHIFT" }, { 0xA2, "LCtrl", "LCONTROL", "LEFTCTRL", "LEFT_CTRL" }, { 0xA3, "RCtrl", "RCONTROL", "RIGHTCTRL", "RIGHT_CTRL" },
    { 0xA4, "LAlt", "LMENU", "LEFTALT", "LEFT_ALT" }, { 0xA5, "RAlt", "RMENU", "RIGHTALT", "RIGHT_ALT" },
    { 0x21, "PageUp", "PGUP" }, { 0x22, "PageDown", "PGDN" }, { 0x23, "End" }, { 0x24, "Home" }, { 37, "Left", "ARROW_LEFT" }, { 38, "Up", "ARROW_UP" }, { 39, "Right", "ARROW_RIGHT" }, { 40, "Down", "ARROW_DOWN" },
    { 0x2D, "Insert", "INS" }, { 0x2E, "Delete", "DEL" }, { 0xBA, "Semicolon" }, { 0xBB, "Equals", "PLUS" }, { 0xBC, "Comma" }, { 0xBD, "Minus" }, { 0xBE, "Period", "DOT" }, { 0xBF, "Slash" },
    { 0xC0, "Grave", "TILDE" }, { 0xDC, "Backslash" }, { 0xDE, "Quote", "APOSTROPHE" },
}
for i = 0, 9 do
    table.insert(KEYS, { 0x30 + i, tostring(i) })
    table.insert(KEYS, { 0x60 + i, "Num" .. i, "NUMPAD" .. i })
end
for i = 65, 90 do
    table.insert(KEYS, { i, string.char(i) })
end
local BOTH: { [string]: { number } } = { SHIFT = { 0xA0, 0xA1 }, CTRL = { 0xA2, 0xA3 }, CONTROL = { 0xA2, 0xA3 }, ALT = { 0xA4, 0xA5 }, MENU = { 0xA4, 0xA5 } }
local code_of: { [string]: number }, name_of: { [number]: string } = {}, {}
for _, k in KEYS do
    name_of[k[1]] = if k[1] == 1 then "LMB" elseif k[1] == 2 then "RMB" else k[2]
    for i = 2, #k do
        code_of[string.upper(k[i])] = k[1]
    end
end
local file_name: { [number]: string } = {}
for _, k in KEYS do
    file_name[k[1]] = k[2]
end

local function codes(value: string?): { number }
    local out: { number } = {}
    for _, part in string.split(value or "", ",") do
        local name = string.upper((string.gsub(part, "%s", "")))
        local hex = string.match(name, "^0X(%x+)$")
        if BOTH[name] ~= nil then
            for _, side in BOTH[name] do
                table.insert(out, side)
            end
        elseif code_of[name] ~= nil then
            table.insert(out, code_of[name])
        elseif hex ~= nil then
            table.insert(out, tonumber(hex, 16) :: number)
        end
    end
    return out
end
local function names(list: { number }): string
    local out: { string } = {}
    for _, k in list do
        table.insert(out, name_of[k] or string.format("0x%02X", k))
    end
    return if #out == 0 then "none" else table.concat(out, ", ")
end
local function share(a: { number }, b: { number }): number?
    for _, k in a do
        if table.find(b, k) ~= nil then
            return k
        end
    end
    return nil
end
local function down(list: { number }): boolean
    for _, k in list do
        if vise.input.is_down(k) then
            return true
        end
    end
    return false
end

-- The flight keys: id, title, file (b: bindings.ini, the launcher's, only read; c: controls.ini, the mod's, from the next game start), line, recommended key.
local FLIGHT: { { string } } = {
    { "throttle_up", "Throttle up", "c", "flight_throttle_up", "W" }, { "throttle_down", "Throttle down / brake", "c", "flight_throttle_down", "S" },
    { "nose_down", "Nose down", "b", "AircraftPitchForward", "LShift" }, { "nose_up", "Nose up", "b", "AircraftPitchBack", "LCtrl" },
    { "roll_left", "Roll left", "b", "AircraftRollLeft", "Left" }, { "roll_right", "Roll right", "b", "AircraftRollRight", "Right" },
    { "yaw_left", "Yaw left", "b", "AircraftYawLeft", "A" }, { "yaw_right", "Yaw right", "b", "AircraftYawRight", "D" },
    { "gear", "Landing gear", "b", "AircraftGear", "G" }, { "fire", "Fire", "c", "flight_fire", "Mouse1" },
}
local LOOK = 2 -- the recommended key for looking around: RMB
local saved_look = vise.storage.get("look_key")
local look_key: number = if type(saved_look) == "number" and name_of[saved_look] ~= nil then saved_look else LOOK

local function lines_of(text: string): { [string]: string }
    local out: { [string]: string } = {}
    for line in string.gmatch(text, "[^\r\n]+") do
        local name, value = string.match((string.gsub(line, "[;#].*$", "")), "([%w_]+)%s*=%s*(.-)%s*$")
        if name ~= nil and value ~= nil then
            local plain = string.gsub(string.lower(name), "_", "")
            out[if string.match(plain, "^yaw") or string.match(plain, "^roll") or string.match(plain, "^pitch") then "aircraft" .. plain else plain] = value
        end
    end
    return out
end
type Set = { [string]: { number } }
local bind_lines: { [string]: string } = {}
local control_lines: { [string]: string } = {}
local flight: Set = {}
local known = false -- the files have been read
local function key_line(name: string): { number }
    return codes(bind_lines[string.lower(name)])
end
local wheel_keys: { number } = { 9 }

local function read_all(at: number, size: number): string?
    local out: string = ""
    while #out < size do
        local part = math.min(size - #out, 4096)
        local ok, b = pcall(vise.memory.read, at + #out, part)
        if not ok or type(b) ~= "buffer" then
            return nil
        end
        out ..= buffer.readstring(b, 0, part)
    end
    return out
end

-- What is wrong with the keys as they are now, by Tequila's own rules (its FlightControls::resolve). The worst comes first.
local function conflicts(): { string }
    local out: { string } = {}
    local function say(text: string)
        if table.find(out, text) == nil then
            table.insert(out, text)
        end
    end
    local look: { number } = if opt.look then { look_key } else {}
    -- One key for two flight actions.
    local all: { { any } } = {}
    for _, f in FLIGHT do
        table.insert(all, { f[2], flight[f[1]] })
    end
    table.insert(all, { "Look around", look })
    for i, a in all do
        for j = i + 1, #all do
            local k = share(a[2], all[j][2])
            if k ~= nil then
                say(string.format("%s is both %s and %s", names({ k }), a[1], all[j][1]))
            end
        end
    end
    -- Keys that Tequila does not give to nose, roll and gear.
    local BUTTONS = { "A", "B", "X", "Y", "LB", "RB", "LS", "RS", "Menu", "View" }
    local AXES = { "LT", "RT", "MoveLeft", "MoveRight", "MoveDown", "MoveUp", "LookLeft", "LookRight", "LookDown", "LookUp", "RightStickMouse", "Focus" }
    local function taken_by(k: number, what: string): string?
        for _, name in AXES do
            if table.find(key_line(name), k) ~= nil then
                return name
            end
        end
        for _, name in BUTTONS do
            local free = (name == "B" and #flight.yaw_right > 0) or (name == "X" and #flight.yaw_left > 0)
                or (what == "gear" and name == "LS")
                or (what == "nose" and name == "A" and (k == 0xA0 or k == 0xA1)) or (what == "nose" and name == "LS" and (k == 0xA2 or k == 0xA3) and #flight.gear > 0)
            if not free and table.find(key_line(name), k) ~= nil then
                return "the button " .. name
            end
        end
        return nil
    end
    local function usable(id: string, title: string, what: string): boolean
        local why: string? = nil
        for _, k in flight[id] do
            local by = taken_by(k, what)
            if by == nil then
                return true
            end
            why = string.format("%s does not work on %s: it is also %s", title, names({ k }), by)
        end
        if why ~= nil then
            say(why)
        end
        return false
    end
    local nose_down, nose_up = usable("nose_down", "Nose down", "nose"), usable("nose_up", "Nose up", "nose")
    if not (nose_down and nose_up) then
        local pilot_gas = #flight.throttle_up > 0 and #flight.throttle_down > 0
        say(if pilot_gas then "Nose up and Nose down both need a working key, or neither works" else "Nose up and Nose down need a working key, or the throttle keys move the nose")
    end
    local rolls = usable("roll_left", "Roll left", "roll")
    rolls = usable("roll_right", "Roll right", "roll") and rolls
    usable("gear", "Landing gear", "gear")
    if not rolls and (share(flight.yaw_left, key_line("MoveLeft")) or share(flight.yaw_left, key_line("MoveRight")) or share(flight.yaw_right, key_line("MoveLeft")) or share(flight.yaw_right, key_line("MoveRight"))) then
        say("Yaw also rolls: give Roll left and Roll right a key")
    end
    -- Keys that are needed for something else in the air.
    for _, a in all do
        for _, n in { { "Y", "getting out" }, { "LB", "the weapon wheel" }, { "Menu", "the pause menu" }, { "RightStickMouse", "Tequila's stick mouse" } } do
            local k = share(a[2], key_line(n[1]))
            if k ~= nil then
                say(string.format("%s is both %s and %s", names({ k }), a[1], n[2]))
            end
        end
    end
    if opt.look and share(look, key_line("LT")) ~= nil and share(look, codes(control_lines.flightrollleft)) == nil then
        say(names(look) .. " also brakes while you look around")
    end
    return out
end

-- The DLL reads this line from the script's own storage file. It has to change once a second, or the mouse goes back to the camera.
local beat, sent, sent_at = math.floor(vise.time.now()) % 1000000, "", -10
-- mode: 0 the mouse is the game's, 1 it is the stick, 2 it is the game's and the stick stays as it is, 3 only up and down are the stick,
-- 4 the same, and left / right are the right stick, which turns a drone in its own view
local function tell(mode: number, kind: string?)
    local now = vise.time.clock()
    local ms = BACK[if kind == "heli" then back_heli else back][2]
    local what = string.format("%d %d %d %d %d %d", mode, SENS[sens_roll][2], ms, if opt.invert then 1 else 0, if opt.look then 1 else 0, DEAD[if kind == "heli" then dead_heli else dead][2])
    what ..= "/" .. look_key .. " " .. SENS[sens_nose][2]
    if what == sent and (mode == 0 or now - sent_at < 1) then
        return
    end
    beat += 1
    sent, sent_at = what, now
    local numbers = string.split(what, "/")
    vise.storage.set("fly", numbers[1] .. " " .. beat .. " " .. numbers[2])
end

local function notice(text: string, ms: number)
    pcall(vise.subtitle.show, text, ms)
end

-- Changing keys: the DLL gets an order, writes the files and says when it is done.
local order = tonumber(string.match(tostring(vise.storage.get("bind") or ""), "^(%d+)")) or 0
local waiting_for, waited = 0, 0
local function send(parts: { string }): boolean
    local d = dll()
    if d == nil or d.version < 8 then
        notice("Mouse Fly: restart the game first, then the keys can be changed", 5000)
        return false
    end
    order += 1
    waiting_for, waited = order, 0
    vise.storage.set("bind", order .. " " .. table.concat(parts, " "))
    log("keys: " .. order .. " " .. table.concat(parts, " "))
    return true
end
local function look_parts(): { string }
    -- One key on both of Tequila's own roll lines cancels out: that takes the key's usual job (RMB: brake) away from it.
    local k = if opt.look then file_name[look_key] else "none"
    return { "c:flight_roll_left=" .. k, "c:flight_roll_right=" .. k }
end

local bridge: any = MenuBridge.new()
local keys_page: any = nil
local problems: { string } = {}
local restart_needed = false
local SETUP = "Mouse Fly, first start: open F4, Mouse Fly keys, click Use the recommended keys, then restart the game"
local function no_keys_yet(): boolean
    return known and #flight.fire == 0 and #flight.throttle_up == 0 and #flight.throttle_down == 0
end
local capture = nil :: { any }? -- id, title, when it gives up, whether all keys were up once
local quiet_until = 0
local function label_of(id: string, title: string): string
    if id == "look" then
        return title .. ": " .. names({ look_key })
    end
    return title .. ": " .. (if known then names(flight[id]) else "(after a game restart)")
end
local function show_labels()
    for _, f in FLIGHT do
        if f[3] == "c" then
            keys_page:set_label("key_" .. f[1], label_of(f[1], f[2]))
        end
    end
    keys_page:set_label("key_look", label_of("look", "Look around (hold)"))
    keys_page:set_label("key_check", "Key check: " .. (if not known then "(after a game restart)" elseif no_keys_yet() then "first start, click to read" elseif #problems == 0 then "no conflicts"
        elseif #problems == 1 then "1 conflict, click to read" else #problems .. " conflicts, click to read") .. (if restart_needed then ", restart needed" else ""))
end

-- Reads the files again when they have changed, whoever changed them.
local seen_rev = -1
local function read_keys(d: Dll): boolean
    if d.version < 8 or d.rev == seen_rev or d.rev % 2 ~= 0 or d.rev == 0 then
        return false
    end
    local b, c = read_all(PAGE + 0x1000, math.min(d.len_b, 0x5000)), read_all(PAGE + 0x7000, math.min(d.len_c, 0x5000))
    local after = dll()
    if b == nil or c == nil or after == nil or after.rev ~= d.rev then
        return false -- it changed meanwhile: next time
    end
    seen_rev = d.rev
    bind_lines = lines_of(b)
    control_lines = lines_of(c)
    for _, f in FLIGHT do
        local plain = string.gsub(string.lower(f[4]), "_", "")
        local from: { [string]: string } = if f[3] == "b" then bind_lines else control_lines
        flight[f[1]] = codes(from[plain])
    end
    wheel_keys = key_line("LB")
    known, restart_needed = true, d.restart
    problems = conflicts()
    log(string.format("keys read, %d conflicts%s%s", #problems, if #problems > 0 then ": " .. table.concat(problems, "; ") else "", if restart_needed then " (restart needed)" else ""))
    show_labels()
    return true
end

local function start_capture(id: string, title: string)
    if vise.time.clock() < quiet_until or capture ~= nil then
        return
    end
    local d = dll()
    if d == nil or d.version < 8 or not known then
        notice("Mouse Fly: restart the game first, then the keys can be changed", 5000)
        return
    end
    capture = { id, title, vise.time.clock() + 10, false }
    keys_page:set_label("key_" .. id, title .. ": press a key (Esc: cancel)")
    notice(title .. ": press the new key. Esc cancels.", 9000)
end
local function finish_capture(k: number?)
    local cap = capture
    if cap == nil then
        return
    end
    capture, quiet_until = nil, vise.time.clock() + 0.6 -- (a mouse button also clicks the menu)
    if k == nil then
        notice(cap[2] .. ": not changed", 2000)
    elseif cap[1] == "look" then
        look_key = k
        vise.storage.set("look_key", k)
        send(look_parts())
    else
        for _, f in FLIGHT do
            if f[1] == cap[1] then
                send({ f[3] .. ":" .. f[4] .. "=" .. file_name[k] })
            end
        end
    end
    if known then
        problems = conflicts()
        show_labels()
    end
end
local function watch_keys(dt: number)
    local d = dll()
    if d ~= nil then
        local changed = read_keys(d)
        if waiting_for > 0 and d.done == waiting_for then
            local failed = d.failed
            waiting_for = 0
            if failed ~= 0 then
                log("keys: could not save, error " .. failed)
                notice("Mouse Fly: the key could not be saved (error " .. failed .. ")", 6000)
            else
                quiet_until = vise.time.clock() + 0.6
                notice(if #problems > 0 then "Key saved. Conflict: " .. problems[1]
                    elseif d.restart then "Key saved, no conflicts. It counts after a game restart." else "Key saved, no conflicts", 6000)
            end
        elseif waiting_for > 0 and not changed then
            waited += dt
            if waited > 5 then
                waiting_for = 0
                log("keys: no answer from the DLL")
                notice("Mouse Fly: the key was not saved, no answer", 5000)
            end
        end
    end
    local cap = capture
    if cap ~= nil then
        local pressed: number? = if vise.input.is_down(27) then 27 else nil
        for _, k in KEYS do
            if pressed == nil and vise.input.is_down(k[1]) then
                pressed = k[1]
            end
        end
        if not cap[4] then
            cap[4] = pressed == nil
        elseif pressed ~= nil then
            finish_capture(if pressed == 27 then nil else pressed)
            return
        end
        if vise.time.clock() > cap[3] then
            finish_capture(nil)
        end
    end
end

do
    local page = bridge:add_menu("mousefly", "Mouse Fly", "Fly planes and helicopters with the mouse. The keys are on the page Mouse Fly keys.")
    local function toggle(k: string, title: string, text: string)
        page:add_toggle(k, title, text, opt[k], function(on: boolean)
            opt[k] = on
            vise.storage.set(k, on)
            log(k .. (if on then " ON" else " OFF"))
            if k == "look" and known then
                send(look_parts())
            end
        end)
    end
    local function cycle(k: string, title: string, text: string, list: { any }, get: () -> number, put: (number) -> ())
        local function label(): string
            return title .. ": " .. list[get()][1]
        end
        page:add_action(k, label(), text, function()
            put(get() % #list + 1)
            vise.storage.set(k, get())
            page:set_label(k, label())
            log(label())
        end)
    end
    toggle("plane", "Mouse fly in planes", "The mouse is the stick in planes. OFF: the game's own controls.")
    toggle("heli", "Mouse fly in helicopters", "The mouse is the stick in helicopters. OFF: the game's own controls.")
    toggle("invert", "Invert elevator", "ON: mouse up lowers the nose, as pushing a real yoke. OFF: mouse up raises it. Default: ON.")
    cycle("sens_roll", "Roll sensitivity", "Click to change how strongly left / right on the mouse rolls. Default: Low.", SENS, function() return sens_roll end, function(n) sens_roll = n end)
    cycle("sens_nose", "Nose sensitivity", "Click to change how strongly up / down on the mouse moves the nose. Default: Medium.", SENS, function() return sens_nose end, function(n) sens_nose = n end)
    cycle("back", "Stick return in planes", "Click to change how fast the stick goes back to the middle. Stays: it remains where you put it. Default: Normal.", BACK, function() return back end, function(n) back = n end)
    cycle("back_heli", "Stick return in helicopters", "Stays: the helicopter keeps flying the way you pushed; move the mouse back to level out. Default: Stays.", BACK, function() return back_heli end, function(n) back_heli = n end)
    cycle("dead", "Dead zone in planes", "Click to change how far the mouse moves from the middle before the plane reacts. Default: None.", DEAD, function() return dead end, function(n) dead = n end)
    cycle("dead_heli", "Dead zone in helicopters", "The same for helicopters and drones. Small makes it easier to find the middle again. Default: Small.", DEAD, function() return dead_heli end, function(n) dead_heli = n end)
    toggle("look", "Key for looking around", "ON: while it is held (RMB, or what you set) the mouse looks instead of steering.")
    keys_page = bridge:add_menu("mouseflykeys", "Mouse Fly keys", "The keys of this mod. Click a line, then press the new key. Yaw, roll, nose and gear are the launcher's: change them in Tequila. The check covers both.")
    keys_page:add_action("key_check", "Key check", "Click to read what is wrong.", function()
        if not known then
            notice("Mouse Fly: the keys can be checked after a game restart", 4000)
        elseif no_keys_yet() then
            notice(SETUP, 9000)
        elseif #problems == 0 then
            notice("Flight keys: no conflicts" .. (if restart_needed then ". Restart the game for the last changes." else ""), 4000)
        else
            notice("Flight keys: " .. table.concat(problems, ".  "), 5000 + 2500 * #problems)
        end
    end)
    for _, f in FLIGHT do
        if f[3] == "c" then
            keys_page:add_action("key_" .. f[1], label_of(f[1], f[2]), "Counts from the next game start. Recommended: " .. (if f[5] == "Mouse1" then "LMB" else f[5]) .. ".", function()
                start_capture(f[1], f[2])
            end)
        end
    end
    keys_page:add_action("key_look", label_of("look", "Look around (hold)"), "Counts from the next game start. Recommended: RMB.", function()
        start_capture("look", "Look around (hold)")
    end)
    keys_page:add_action("key_reset", "Use the recommended keys", "Sets every line above to its recommended key.", function()
        if capture ~= nil or not known then
            return
        end
        look_key = LOOK
        vise.storage.set("look_key", LOOK)
        local parts = look_parts()
        for _, f in FLIGHT do
            if f[3] == "c" then
                table.insert(parts, f[3] .. ":" .. f[4] .. "=" .. f[5])
            end
        end
        send(parts)
    end)
    bridge:sync(true)
end

-- Flying -----------------------------------------------------------------------------------------
local kind_of: { [string]: string } = {}
local ROLL, PITCH = vise.joaat("INPUT_VEH_FLY_ROLL_LR"), vise.joaat("INPUT_VEH_FLY_PITCH_UD")
local active, paused = false, false
vise.events.on("mousefly.pause", function(on: any)
    paused = on == true
end)
local last_timer, frozen, checks, check_in = -1, 0, 0, 0
local flown: string? = nil
local told_in: string?, told: string = nil, ""

local function kind(veh: string): string
    local model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", veh)
    if model == nil then
        return "none"
    end
    local id = tostring(model)
    if kind_of[id] == nil then
        kind_of[id] = if call("VEHICLE::IS_THIS_MODEL_A_PLANE", "u64->b", model) == true then "plane"
            elseif call("VEHICLE::IS_THIS_MODEL_A_HELI", "u64->b", model) == true then "heli" else "none"
    end
    return kind_of[id]
end

local DRONES: { [string]: boolean } = {}
for _, name in { "dzy200", "dzy80" } do
    DRONES[string.upper(tostring(vise.mm3_64(name)))] = true
end
local function is_drone(veh: string): boolean
    return DRONES[string.upper(tostring((call("ENTITY::GET_ENTITY_MODEL", "h->u64", veh))))] == true
end

-- In a drone's own first person view the mouse cannot turn the camera, and so not the drone either.
local eyes = false
local function first_person(): boolean
    local now = call("CAMERA::_IS_IN_FULL_FIRST_PERSON_MODE", "->b") == true or call("CAMERA::IS_GAMEPLAY_CAM_RENDERING", "->b") == false
    if now ~= eyes then
        eyes = now
        log("drone view: " .. if now then "first person" else "third person")
    end
    return now
end

local function pilot(): (string?, string)
    local ped = call("PLAYER::PLAYER_PED_ID", "->h")
    if type(ped) ~= "string" or not vise.native.handle_valid(ped)
        or call("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", ped, false, false, false) ~= true then
        return nil, "none"
    end
    local veh = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    if type(veh) ~= "string" or not vise.native.handle_valid(veh) then
        return nil, "none"
    end
    local k = kind(veh)
    if k == "none" then
        return nil, k
    end
    if SEAT_SIG ~= "" then
        local driver = if SEAT_SIG == "h,i32->h" then call("VEHICLE::GET_PED_IN_VEHICLE_SEAT", SEAT_SIG, veh, -1)
            else call("VEHICLE::GET_PED_IN_VEHICLE_SEAT", SEAT_SIG, veh, -1, false)
        if type(driver) == "string" and vise.native.handle_valid(driver) and driver ~= ped then
            if not reported.passenger then
                reported.passenger = true
                log("somebody else is flying: hands off")
            end
            return nil, "none"
        end
    end
    return veh, k
end

local blind, blind_lines = false, 0 -- for the log: who reads the mouse

-- For the log: what the game does with LMB in this aircraft.
local FIRE, FIRE2, GAS = vise.joaat("INPUT_VEH_FLY_ATTACK"), vise.joaat("INPUT_VEH_PLANE_ATTACK"), vise.joaat("INPUT_VEH_FLY_THROTTLE_UP")
local held_for, presses = 0, 0
local function watch_fire(veh: string, dt: number)
    if not (if known and #flight.fire > 0 then down(flight.fire) else vise.input.is_down("LMB")) then
        held_for = 0
        return
    end
    local before = held_for
    held_for += dt
    if before < 0.3 and held_for >= 0.3 and presses < 20 then
        presses += 1
        local ped = call("PLAYER::PLAYER_PED_ID", "->h")
        local out = buffer.create(8)
        local has = call("WEAPON::GET_CURRENT_PED_VEHICLE_WEAPON", "h,buf->b", ped, out)
        log(string.format("LMB: armed %s, weapon %s 0x%08X, game reads fire %.2f / %.2f, throttle %.2f, W held %s",
            tostring((call("VEHICLE::DOES_VEHICLE_HAVE_WEAPONS", "h->b", veh))), tostring(has), buffer.readu32(out, 0),
            call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, FIRE) or 0, call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, FIRE2) or 0,
            call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, GAS) or 0, tostring(vise.input.is_down("W"))))
    end
end

-- An engine can stop in the air while W still reads as full throttle: say when, and start it again if it is not broken.
local ENGINE_OK = 0.3 -- engine health, 1 is new (measured); below that the game means it to be dead
local engine = { veh = "", state = "", off_for = 0, starts = 0, lines = 0 }
local function watch_engine(veh: string, dt: number)
    if engine.veh ~= veh then
        engine = { veh = veh, state = "", off_for = 0, starts = 0, lines = 0 }
    end
    local running = call("VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING", "h->b", veh)
    local health = call("VEHICLE::GET_VEHICLE_ENGINE_HEALTH", "h->f32", veh)
    if type(running) ~= "boolean" or type(health) ~= "number" then
        return
    end
    local broken = call("VEHICLE::_IS_ANY_PROPELLER_BROKEN", "h->b", veh) == true
    local state = string.format("running %s, health %d0%%, propeller broken %s", tostring(running), math.floor(health * 10), tostring(broken))
    if state ~= engine.state and engine.lines < 25 then
        engine.state = state
        engine.lines += 1
        local pitch = call("ENTITY::GET_ENTITY_ROTATION", "h,i32->v3", veh, 2)
        local _, _, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", veh, true)
        log(string.format("engine: %s (%.2f), speed %.0f, nose %.0f deg, height %.0f, W %s", state, health,
            call("ENTITY::GET_ENTITY_SPEED", "h->f32", veh) or 0, math.deg(pitch or 0), z or 0, tostring(vise.input.is_down("W"))))
    end
    if running or broken or health < ENGINE_OK or (call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, GAS) or 0) < 0.5 then
        engine.off_for = 0
        return
    end
    engine.off_for += dt
    if engine.off_for > 1 and engine.starts < 10 then
        engine.off_for = 0
        engine.starts += 1
        log("engine: started again")
        call("VEHICLE::SET_VEHICLE_ENGINE_ON", "h,b,b,b->", veh, true, true, false)
    end
end

-- For the log: how restless a helicopter is, with the mouse as its stick and without.
local shake = { t = 0, lines = 0, p = 0, r = 0, z = 0, dp = 0, dr = 0, back = 0, p0 = 0, p1 = 0, r0 = 0, r1 = 0, v0 = 0, v1 = 0, s0 = 0, s1 = 0, fresh = true, mode = "" }
local function measure(veh: string, dt: number, mode: string, stick: number)
    if mode ~= shake.mode then
        shake.mode, shake.lines, shake.fresh = mode, 0, true
    end
    if shake.lines >= 30 then
        return
    end
    local pitch, roll = call("ENTITY::GET_ENTITY_ROTATION", "h,i32->v3", veh, 2)
    local _, _, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", veh, true)
    if type(pitch) ~= "number" or type(roll) ~= "number" or type(z) ~= "number" or dt <= 0 then
        return
    end
    local p: number, r: number = math.deg(pitch), math.deg(roll)
    if shake.fresh then
        shake.fresh, shake.t, shake.back, shake.dp, shake.dr = false, 0, 0, 0, 0
        shake.p0, shake.p1, shake.r0, shake.r1, shake.v0, shake.v1, shake.s0, shake.s1 = p, p, r, r, math.huge, -math.huge, stick, stick
    else
        local dp, dr, v = p - shake.p, r - shake.r, (z - shake.z) / dt
        -- A turn that changes direction from one frame to the next is a jerk, not steering.
        if dp * shake.dp < -0.01 or dr * shake.dr < -0.01 then
            shake.back += 1
        end
        shake.dp, shake.dr = dp, dr
        shake.p0, shake.p1, shake.r0, shake.r1 = math.min(shake.p0, p), math.max(shake.p1, p), math.min(shake.r0, r), math.max(shake.r1, r)
        shake.v0, shake.v1, shake.s0, shake.s1 = math.min(shake.v0, v), math.max(shake.v1, v), math.min(shake.s0, stick), math.max(shake.s1, stick)
    end
    shake.p, shake.r, shake.z = p, r, z
    shake.t += dt
    if shake.t >= 2 then
        shake.lines += 1
        shake.fresh = true
        log(string.format("heli, mouse %s: nose %.0f..%.0f roll %.0f..%.0f deg, jerks %d, climb %.1f..%.1f m/s, stick %.2f..%.2f", mode,
            shake.p0, shake.p1, shake.r0, shake.r1, shake.back, shake.v0, shake.v1, shake.s0, shake.s1))
    end
end

-- F5 is Tequila's switch "keys act as on foot". Then the yaw keys walk, which rolls an aircraft. No file shows it, only what arrives.
local YAW_LEFT, YAW_RIGHT = vise.joaat("INPUT_VEH_FLY_YAW_LEFT"), vise.joaat("INPUT_VEH_FLY_YAW_RIGHT")
local walking_for, walking_told = 0, -100
local function watch_walking(dt: number)
    local left, right = known and down(flight.yaw_left), known and down(flight.yaw_right)
    local function reads(hash: number): number
        return call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, hash) or 0
    end
    if left == right or #problems > 0 or down(wheel_keys) or down(key_line("RightStickMouse")) or down(flight.roll_left) or down(flight.roll_right)
        or reads(if left then YAW_LEFT else YAW_RIGHT) > 0.1 or reads(ROLL) * (if left then -1 else 1) < 0.5 then
        walking_for = 0
        return
    end
    walking_for += dt
    if walking_for > 0.5 and vise.time.clock() - walking_told > 30 then
        walking_told = vise.time.clock()
        log("told him: on-foot keys (F5) are on")
        notice("Yaw keys roll the aircraft: Tequila's on-foot keys are on. Press F5 once to switch them off.", 8000)
    end
end

local function stop(why: string)
    if active then
        active = false
        log("off (" .. why .. ")")
    end
    tell(0)
end

vise.on_unload(function(_reason: string)
    pcall(tell, 0, nil)
end)

local ready = false
vise.on_tick(function(dt: number)
    if not ready then
        ready = true
        log("ready " .. VERSION)
    end
    bridge:poll()
    if bridge:is_dirty() then
        bridge:sync()
    end

    watch_keys(dt)

    local timer = call("MISC::GET_GAME_TIMER", "->i32")
    frozen = if timer == last_timer then frozen + dt else 0
    last_timer = timer
    if frozen > 0.1 then
        tell(0) -- paused: the mouse is the menu's
        return
    end

    local veh, k = pilot()
    if veh == nil then
        told_in = nil
        stop("not flying")
        return
    end
    -- Getting in: say it if the keys are in each other's way, and again if that changes in the air.
    local wrong = if no_keys_yet() then SETUP else table.concat(problems, ".  ")
    if known and (veh ~= told_in or wrong ~= told) then
        told_in, told = veh, wrong
        if wrong ~= "" and capture == nil and waiting_for == 0 then
            log("told him: " .. wrong)
            notice(if wrong == SETUP then SETUP else "Flight keys, " .. (if #problems == 1 then "1 conflict: " else #problems .. " conflicts: ") .. problems[1] .. ".  Throttle, fire, look: F4, Mouse Fly keys. Others: Tequila's key settings.", 9000)
        end
    end
    if k == "heli" and not opt.heli then
        measure(veh, dt, "off", 0)
    end
    if paused or not opt[k] then
        stop("switched off")
        return
    end
    local d = dll()
    if d == nil or d.state ~= 1 or d.pad < 0 then
        local why = if d == nil then "MouseFly.dll is not loaded: it belongs in mods, and needs a game start" elseif d.pad < 0 then "SDL refused the pad"
            elseif d.state == 0 then "MouseFly.dll is still starting" else "the mouse was not found"
        if not reported[why] then
            reported[why] = true
            log(why)
        end
        stop(why)
        return
    end
    if not active or veh ~= flown then
        active, checks, check_in, flown = true, 0, 0, veh
        log("on: " .. k)
    end
    -- The weapon wheel needs the mouse. (DLLs before 7 cannot hold the stick meanwhile: there it goes to the middle.)
    local wheel = down(wheel_keys)
    -- A drone turns to where the camera looks (measured), so it needs left and right there.
    tell(if wheel then (if d.version >= 7 then 2 else 0) elseif d.version >= 8 and is_drone(veh) then (if d.version >= 9 and first_person() then 4 else 3) else 1, k)
    if d.blind ~= blind and blind_lines < 30 then
        blind, blind_lines = d.blind, blind_lines + 1
        log(if blind then "Tequila let go of the mouse, the DLL reads it alone" else "Tequila has the mouse")
    end
    watch_fire(veh, dt)
    watch_engine(veh, dt)
    watch_walking(dt)
    if k == "heli" then
        measure(veh, dt, "on", d.y)
    end

    -- For the log: the stick, what the game reads of it, and how the aircraft lies.
    check_in -= dt
    if checks < 60 and check_in <= 0 and d.steering and math.abs(d.x) + math.abs(d.y) > 0.12 then
        checks += 1
        check_in = 1
        local pitch, roll = call("ENTITY::GET_ENTITY_ROTATION", "h,i32->v3", veh, 2)
        local speed = call("ENTITY::GET_ENTITY_SPEED", "h->f32", veh)
        log(string.format("check: stick %.2f %.2f, game reads %.2f %.2f, nose %.0f roll %.0f deg, speed %.0f, W %s throttle %.2f", d.x, d.y,
            call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, ROLL) or 0, call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, PITCH) or 0,
            math.deg(pitch or 0), math.deg(roll or 0), speed or 0, tostring(vise.input.is_down("W")), call("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, GAS) or 0))
    end
end)
