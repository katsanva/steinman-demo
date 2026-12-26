# SteinmanDemo

A plugin DLL for BioShock Remastered that puts Dr. Steinman on any map.
It loads his model and animations from the Medical Pavilion map as single objects, spawns him in front of the player, and can make him walk and run along with the player.
There is no AI, no voice and no combat: he is a model that plays animations.

## Requirements

- BioShock Remastered, `BioshockHD.exe` with md5 `2fa2b8826c28b7b186013acd918630d1`.
  The plugin checks the first bytes of the main engine functions it uses before it hooks anything, and on another build it logs the mismatch and does nothing.
- A DLL plugin loader.
  The BioShock: Legacy Edition plugin loader (https://github.com/SnowTempest/BioShock-Legacy-Edition-Plugins) is a `dxgi.dll` that loads every `.dll` in `BioPlugins\` beside the exe.
  An ASI loader works too, with the DLL renamed to `SteinmanDemo.asi`.

## Build

On macOS, with Homebrew `llvm`, `lld`, `ninja` and `cmake`, and the MSVC CRT and Windows SDK from xwin in `~/.xwin`:

```sh
git clone --recursive <this repository>
./build.sh            # Debug, the tested build; ./build.sh Release for an optimised one
```

The result is `build/SteinmanDemo.dll`, a 32-bit DLL with the static CRT.
On Windows, configure with Visual Studio for Win32 (`cmake -S . -B build -A Win32`) and build.

## Install and run

```sh
scripts/install.sh "<game>/Build/Final" "<the loader's dxgi.dll>"
```

On Windows, start the game as usual.
In a CrossOver bottle on macOS, start it with the script, which sets the DLL overrides the plugin needs:

```sh
BOTTLE=MyBottle EXE='C:\Games\BioShock Remastered\Build\Final\BioshockHD.exe' scripts/run.sh -nointro -loadsave=MySave
```

## Use

| Key (game window in front) | Line in `SteinmanDemo.cmd` | What it does |
|---|---|---|
| F6 | `spawn` | Loads the model if needed and spawns him 200 units in front of the player |
| F7 | `follow` | Turns following on or off: he stays 150 units ahead and walks, runs or idles with the player's speed |
| F8 | `despawn` | Removes him |

`SteinmanDemo.cmd` beside the DLL is read every half second, run line by line and deleted, so a script can drive the plugin without the keyboard.

`-loadsave=<name>` on the game's command line loads the saved game `<name>` (its file name without `.bsb`) on the first frame, which skips the menu and the intro.

Everything the plugin does goes to `SteinmanDemo.log` beside the DLL.

## Limits

- A skeleton takes its clips from the animation package of that name the map has already loaded.
  On a map with its own, smaller copy of his package (6-Resi is one), the clips only the Medical copy has do not start.
- He has no collision: it is switched off so that he cannot block the player.
- He is not saved.
  Loading a save or changing maps removes him, and F6 spawns him again.
- Under CrossOver, a bottle with the DirectX June 2010 redist has Microsoft's `xinput1_3.dll`, and a bottle that prefers a native `xinput1_3` makes the game load it and run at a few frames a second.
  `scripts/run.sh` makes the game use Wine's own XInput.

## License

MIT, see `LICENSE`.
MinHook (`third_party/minhook`) is BSD-2-Clause, see `third_party/minhook/LICENSE.txt`.
No game files are part of this repository: the plugin reads the model and animations from the player's own installed game.
