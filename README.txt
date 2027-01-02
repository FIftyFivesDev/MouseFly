Mouse Fly for Tequila 1.0.2
===========================

Fly planes and helicopters in GTA VI with your mouse. The mouse is a real analog stick, so
the game itself moves the elevator and ailerons.
Only for the Tequila launcher (native engine), with VISE. It does not work in VODKA,
Vodka Continued or Larp More Better.

CONTROLS
  Mouse                 roll and nose up / down
  Hold RMB              look around, the plane keeps flying
  LMB                   fire, if the aircraft has weapons
  W / S                 throttle up / down
  Hold Tab              weapon wheel, the mouse picks the weapon
  Yaw, landing gear     your keys in Tequila (default Q / E and G)
Drones: moving the mouse left or right turns the drone, up and down tilts it, W and S make
it climb and sink. This works in third person and in first person (drone race).
In helicopters and drones the stick stays where you put it, so you can fly straight without
pushing all the time. Move the mouse back to level out.

REQUIREMENTS
- Tequila, native engine (made for and tested on 0.8.3-rc2)
- VISE (tested on 0.9.10). Tequila does not come with it, so install it first.
- GTA VI build 1.0.2.1
- Single player only

INSTALL
1. Close the game.
2. Copy the "mods" and "scripts" folders into your Tequila folder (the one with tequila.exe),
   so you end up with:
     mods\MouseFly.dll
     scripts\mousefly.luau
3. Start the game, load your save and wait about 30 seconds.
4. Once only: press F4, open Extensions & Custom Menus > Mouse Fly keys and click
   "Use the recommended keys". Then restart the game.
Without step 4 the mouse steers, but LMB is still throttle and RMB still brakes.

SETTINGS (F4 > Extensions & Custom Menus > Mouse Fly)
- Mouse fly in planes            default ON
- Mouse fly in helicopters       default ON   (drones too)
- Invert elevator                default ON   (mouse up = nose down, like pushing a yoke)
- Roll sensitivity               Lowest, Low (default), Medium, High, Very high
- Nose sensitivity               Lowest, Low, Medium (default), High, Very high
- Stick return in planes         Quick, Normal (default), Slow, Stays
- Stick return in helicopters    Quick, Normal, Slow, Stays (default)
- Dead zone in planes            None (default), Small, Medium, Large
- Dead zone in helicopters       None, Small (default), Medium, Large   (drones too)
- Key for looking around         default ON
These apply at once and are saved. Fast jets feel better with a low roll sensitivity.

KEYS (F4 > Extensions & Custom Menus > Mouse Fly keys)
Throttle up, throttle down, fire and look around. Click a line, then press the new key. Esc
cancels. A new key counts after a game restart.
Yaw, roll, nose and landing gear are Tequila's own keys. Change them in Tequila.

KEY CHECK
When you get into an aircraft and your keys are in each other's way, a message tells you
what is wrong. It finds:
- one key used for two things
- keys that Tequila ignores in the air
- missing nose keys (W and S would then not be the throttle)
- yaw keys that also roll the plane
- Tequila's on-foot mode (F5), where the yaw keys roll the plane

GOOD TO KNOW
- Most aircraft have no weapons. In our check the game reported weapons only on the
  P-996 LAZER, the Duster and the DZY 200 drone. In the LAZER pick one with Tab first.
- To yaw with A and D, give "Aircraft Roll Left" and "Aircraft Roll Right" a key in Tequila
  too (for example the Left and Right arrows). Otherwise A and D also roll.
- S lifts the nose a little. The game does that.

KNOWN PROBLEMS
- Rarely the engine stopped in the air although it was not damaged. The cause is not known.
  The mod tries to start it again while you hold W, but that is not proven to help.
- In first person the cockpit can shake a little at high speed. The mod does not touch the
  camera.
- Not tested with a real controller connected.
- Flown so far: P-996 LAZER, Mammatus, Duster, Buzzard and DZY 200. Others should work.
- A Tequila update can break the mod, because it depends on how Tequila reads the mouse.

TROUBLESHOOTING
- A and D roll the plane: press F5 once. That is Tequila's switch for on-foot keys.
- W does nothing: set both nose keys in Tequila (Aircraft Pitch Forward and Back).
- The mouse does nothing: check both files, restart the game, wait 30 seconds after loading.
- Anything else: post the lines that start with "mousefly:" from vise.log (Tequila folder).

UNINSTALL
Close the game and delete mods\MouseFly.dll, scripts\mousefly.luau and
scripts\.data\mousefly.json. Then open data\7952987A\controls.ini in the Tequila folder and
delete the lines flight_fire, flight_throttle_up, flight_throttle_down, flight_roll_left and
flight_roll_right. If you had that file before, your old one is beside it as
controls.ini.before-mousefly.

HOW IT WORKS
- MouseFly.dll counts the mouse movement that Tequila receives. While you fly, it adds a
  virtual gamepad through Tequila's own SDL3.dll, and the mouse moves its left stick. That
  movement is then kept from the camera, except while you look around or use the wheel.
  In a drone's first person view left and right move the right stick instead. When Tequila
  leaves the mouse unread, the DLL reads those messages itself.
- The DLL reads your key files (bindings.ini and controls.ini). It writes only the five lines
  named above to controls.ini, and only when you choose a key in F4 or switch
  "Key for looking around". It presses no keys and makes no network connections.
- mousefly.luau sees when you fly, holds the settings and checks the keys. The only thing it
  does to the aircraft is the engine restart named above.
- Some antivirus programs may be wary of an unsigned DLL. The full source code is in the
  "source" folder. Build: source\build.sh (Zig 0.17.1).
- The code was written almost entirely by an AI assistant.

SOURCE AND UPDATES
https://github.com/FIftyFivesDev/MouseFly

CHANGES
1.0.2  Fixed: in the first person view of a drone race the mouse did nothing. Left and right
       now turn the drone, up and down tilt it.
       To update, close the game and replace both files. Your settings stay.
1.0.1  New: adjustable dead zone, separate for planes and helicopters, with None.
       Very small mouse movements now count too.
       To update, close the game and replace both files. Your settings stay.
1.0.0  First release.

This mod contains:
– No files belonging to Rockstar Games
– No port or files required for a port
– No bypassing of anti-piracy protections
