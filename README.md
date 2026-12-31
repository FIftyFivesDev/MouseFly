# Mouse Fly for Tequila

Fly planes and helicopters in GTA VI with your mouse. The mouse is a real analog stick, so the game itself moves the elevator and ailerons. Hold the right mouse button to look around. A script mod for VISE, only for the Tequila launcher (native engine). Single player only.

**Version 1.0.0.** Controls, settings, known problems and troubleshooting are in [README.txt](README.txt).

For official truekeys on Tequila Native, see the [optional MouseFly TrueKeys add-on](README-truekeys.md).

## Install

1. Install VISE in Tequila and close the game.
2. Copy the `mods` and `scripts` folders into your Tequila folder (the one with `tequila.exe`).
3. Start the game, load your save and wait about 30 seconds.
4. Once only: F4, Extensions & Custom Menus, Mouse Fly keys, "Use the recommended keys". Then restart the game.

Made for Tequila 0.8.3-rc2 and VISE 0.9.10. It does not work in VODKA, Vodka Continued or Larp More Better.

## Files

| Path | What it is |
| --- | --- |
| `scripts/mousefly.luau` | Sees when you fly, holds the settings and checks your keys for conflicts |
| `mods/MouseFly.dll` | Counts the mouse movement, turns it into the stick of a virtual gamepad, and saves the mod's five key lines in `controls.ini` |
| `source/mousefly.c` | Source code of that DLL |
| `source/build.sh` | How to build the DLL |

This mod contains:

- No files belonging to Rockstar Games
- No port or files required for a port
- No bypassing of anti-piracy protections

The code was written almost entirely by an AI assistant.
