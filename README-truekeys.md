# MouseFly TrueKeys 0.1.2

This optional add-on gives planes and helicopters MouseFly steering while [official Windows truekeys 0.6.3](https://github.com/FiveNine/truekeys/releases/tag/v0.6.3) handles the keyboard and camera. Tested on Tequila Native 1.0.0, VISE 1.2.2 and GTA VI build 1.0.2.1. In-game tests confirmed roll and pitch on the Maverick and Dodo.

## Install

1. Close the game. The Tequila launcher can stay open.
2. Make sure VISE and official truekeys are installed and working with Tequila Native.
3. Back up your existing `mods\MouseFly.dll` and `scripts\mousefly.luau` if you have them. Extract the package and copy its three mod files into the matching folders beside `tequila.exe`.

| File | Destination |
| --- | --- |
| `MouseFly.dll` | `mods\MouseFly.dll` |
| `mousefly.luau` | `scripts\mousefly.luau` |
| `MouseFlyTrueKeys.asi` | `plugins\MouseFlyTrueKeys.asi` |

4. Start the game, load a save and enter the pilot seat of a plane or helicopter. A full game restart is required after installation or an update. VISE hot reload cannot activate the libraries.

Use the MouseFly DLL supplied in the package. The ASI is a Windows DLL loaded by VISE. The package installs into Tequila and uses your existing truekeys installation.

## Controls and verification

Move the mouse to roll and pitch. Hold the right mouse button to look around with the default MouseFly setting. Keyboard bindings stay in truekeys. Adjust sensitivity and the look-around key in **F4 → Extensions & Custom Menus → Mouse Fly**.

Look in `vise.log` beside `tequila.exe` for `MouseFly TrueKeys: add-on connected (airplanes and helicopters).` On entering the pilot seat, look for `mousefly: on: plane (truekeys mouse and stick)` or `mousefly: on: heli (truekeys mouse and stick)`. Move the mouse along both axes. The `check: stick …, game reads …` entries show roll first and pitch second.

## Uninstall

With the game closed, remove `plugins\MouseFlyTrueKeys.asi` and restore your backed-up MouseFly DLL and script if you want to return to the original mod.

## Build

Run this in an x64 Visual Studio developer shell. Use a VISE SDK with the function-hook API and [MinHook v1.3.4](https://github.com/TsudaKageyu/minhook/tree/v1.3.4).

```powershell
./source/build-compat.ps1 -ViseSdk <path-to-sdk-include> -MinHook <path-to-minhook>
```

The command builds the two DLLs in `build` and runs the input and flight-action tests. The add-on intercepts Windows raw mouse reads originating in truekeys and supplies the resulting MouseFly axes to the game's aircraft roll and pitch actions. The game still applies its own action enablement and scaling. VISE checks the game build and function entry before registering the action hook.
