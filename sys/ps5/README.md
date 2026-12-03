# NetHack for jailbroken PS5

NetHack 5.0 (dev) for the PS5, in two builds that share this directory:

- **The native title** (`PPSA92042`, an `eboot.bin` folder app): installs
  from ShadowMountPlus or the PS5 homebrew catalog, shows on the TV and is
  played with the DualSense. Tested on a PS5 (firmware 13.60).
- **The ELF payload** (`nethack.elf`), launched from the homebrew menu or
  shsrv. Builds and links; not yet tested on hardware.

Both use NetHack's **curses** interface drawn by **PDCursesMod's SDL2
backend**.

## The native title

### Playing with the DualSense

**The reference is GnollHack's
[gamepad controls](https://github.com/hyvanmielenpelit/GnollHack/blob/734245aaf95d323cf73b1bd84cfe6a9c5c66aa32/DEVEL/gamepad_controls.md#control-scheme).**
This port aims to mirror them as closely as possible: the same buttons, layers,
radials, timings and menu behaviour, and, where it can, GnollHack's own code.
The GnollHack build (`make -f Makefile.native gnollhack`) links GnollHack's
own C# into the title
([experiments/gnollhack-radial](experiments/gnollhack-radial/README.md)): its
Aim and Confirm stepper drives play, and its radial selection passes a
self-test at start, though the radials in play are still this port's own.
Where this port still differs from GnollHack's scheme, the difference is
something to fix, unless the console forces it: the Create button, for
instance, is reserved for captures.

GnollHack names buttons after the Steam Deck. On the DualSense, A, B, X and Y
are ✕, ○, □ and △, L1/R1 and L2/R2 keep their names, Menu is Options, and View
has no equivalent because Create is reserved.

The controls follow three projects that had already solved gamepad NetHack:
[GnollHack](https://github.com/hyvanmielenpelit/GnollHack) (shoulder
layers, radials, menus, picking a spot),
[Amphitere](https://github.com/fancypantalons/Amphitere) (bindings by
screen, button combinations, bindings as data) and
[Polypiled](https://github.com/kafuji/Polypiled) (presses never leaking from
one screen into the next, the run button, commands sent by name). Every
binding is a row in [`pad/padbindings.txt`](pad/padbindings.txt). The Create
button is never used: the console keeps it for captures.

**On the map**

| Button | Alone | L1 held: Items | R1 held: Fight & Magic |
|---|---|---|---|
| ✕ | Act here: what is special about your square (stairs, a fountain, things on the floor). One choice runs at once; several open a radial | Apply | Throw |
| □ | Pick up | Eat | Zap |
| ○ | Search | Quaff | Cast |
| △ | Inventory | Read | Pray |
| D-pad ↑ ↓ ← → | Move (two together: a diagonal) | Wear, Take off, Wield, Drop several | Kick, Fight, Swap weapons, Engrave |

- **Left stick:** walk, 8 ways; hold to keep walking. **L2 held** with a
  direction: run.
- **R2:** fire what is quivered. **L3:** open the look cursor. **R3:** open the look
  cursor or inspect the square it is on. **Touchpad:** message history.
- **Right stick pushed + ✕:** act on the square next to you that way (open a
  door, chat, loot).
- **Options:** the command pages: every other command, by group, in a
  radial. L1 and R1 change the page, the stick and ✕ choose, ○ closes.

**Radials teach their own shortcuts.** Hold L1 or R1 for a moment and its
radial appears: eight slices, each where its button sits on the pad (△ at
the top, ✕ at the bottom, □ left, ○ right, the d-pad's on the diagonals),
each with the chord that fires it ("Eat · L1+Square"). Push the stick toward
a slice and let go of L1 to choose it; let go with the stick centred and
nothing happens. Or press the button while holding L1, before the radial has
even appeared. The command pages name the chord for every command that has
one; a command with no shortcut shows its name alone.

**Everywhere else**

| Screen | Controls |
|---|---|
| Menus | Stick or d-pad ↑↓ move the highlight, ←→ page; ✕ selects (or ticks, where you pick several); hold ✕ to set a count; □ OK; △ all or none; L1/R1 previous/next section; L2/R2 first/last row; ○ cancel |
| Text to read | ↑↓ scroll, L1/R1 page, L2/R2 start/end, ✕ or ○ close |
| `>>` (more messages) | ✕ continue, ○ skip the turn's messages; directions do nothing, so walking never dismisses a message unread |
| Questions ("Really attack?") | No radial: each answer is on a button, listed in the bottom strip with the prompt's own word ("Recover [r]" → △ Recover). ✕ yes, ○ no, △ all (Random when picking a character), □ quit, the rest on △ then the d-pad; ○ cancels when no answer has it |
| "In what direction?" | D-pad or stick, ✕ yourself, L1/R1 up/down, ○ cancel. After R2 (fire), keep R2 held, aim, and let go to fire that way |
| Picking a spot | Stick moves the cursor (8 squares at a full push), d-pad one; ✕ select; L1/R1 previous/next thing of interest, L2/R2 previous/next monster; △ back to you; ○ cancel |
| Typing (names, engravings, wishes) | The PS5's own keyboard opens at once; cancelling it cancels the prompt |

The hint strip at the bottom always shows what the buttons do right now.

You play under your PSN name. Saves go to the title's own storage. If you
close the game from the home screen without saving, NetHack offers to
recover it next time. It resumes where you left it: the game checkpoints
whenever it has waited ten seconds for a command (`idlecheckpoint`).

After a character dies and the scores are shown, **Give it another go?**
offers Cross to start a fresh game or Circle to return to the PS5 home
screen. Saving or quitting returns to the home screen automatically.

### Build and install

On Linux or WSL with `clang-18 lld-18 llvm-18 libclang-rt-18-dev cmake
ninja-build`, after setting up the same toolchain as
`.github/workflows/ps5-native.yml` (ps5-native-app-boilerplate, ps5-opengl
and its SDK and SDL2, mihawk-99's platform layer):

The native title requires SDL2 with the PS5 AudioOut driver enabled. In
ps5-opengl 1.0.2, remove `AUDIO` from the disabled feature list in
`integration/SDL2/CMakeLists.txt` before running its native SDL2 build.
The GitHub workflow does this already. If you installed the resulting
SDL2 SDK elsewhere, pass its path as `PS5_SDL2_PREFIX` to the compile and
package steps.

```sh
cd sys/ps5
./setup.sh --native               # PDCursesMod and NetHack's data files
make -f Makefile.native           # -> nethack-native.objs
bash package-native.sh --build    # -> build-ps5/app/dist/PPSA92042{,.zip}
```

Copy the `PPSA92042` folder to `/data/homebrew/` on the PS5 (for example
over FTP), and ShadowMountPlus installs it. `make -f Makefile.native package
deploy` does both steps with PS5_Vulkan's `tools/deploy-title-folder.py`
(console address from its `.env`; it refuses while a title is running, and
skips files already on the console at the same size).

### Options

Open **System → Help → PS5 controls and configuration** for the port
reference. See [nethackrc.template](nethackrc.template) for personal
configuration examples.

Sound effects are enabled by default. Toggle **sounds** under **System →
Options**, or set `OPTIONS=!sounds` in your personal config. The clips
cover melee combat, doors, pickups, potions, stairs and splashes.
The package includes the [sound credits](sfx/CREDITS.txt).

To use image tiles on the native title, open **Options → Commands →
System → Tileset**, then select **tile_file** and choose a sheet. Select
**ascii_map** to return to character graphics. Map symbols and colors are
under **System → Options**.

Put compatible NetHack 5.0 PNG, BMP or GIF sheets in `sys/ps5/tilesets/`.
The native package copies them to `/app0/tilesets/` for the in-game
picker. The default sheet is Vanilla NetHack Tiles. For a custom sheet
with unusual dimensions, set `tile_width` and `tile_height` in the
player config.

The bundled collection uses the original [Polypiled 5.0 sheets](https://github.com/kafuji/Polypiled/tree/main/public/assets/5.0)
where available. Absurdly Evil, DawnHack, DuskHack, NetHack Modern, and
RZTiles come from the [3.6 collection](https://github.com/kafuji/Polypiled/tree/main/public/assets/3.6).
They were reordered into 40 columns by 58 rows using the
[`tileto500.py` mapping](https://github.com/horlogeislux/tileto370/blob/e04e8f0b407ad53ea454d111a2c9b944f57694ff/tileto500.py)
with its redirects for tiles that have no exact 3.6 equivalent.

The title ships its defaults read-only as `/app0/.nethackrc`, built from
`sys/ps5/nethackrc`. Anything changed in NetHack's options menu (Options →
Commands → System → Options) is saved in `/data/nethack-ps5/nethackrc` when
the menu closes. `/data` survives reinstalling, updating and deleting the
title.

At startup the title writes the defaults, minus every option the player file
sets, and then the player file, to `/download0/nethack/nethackrc.merged`.
NetHack reads that file through `NETHACKOPTIONS`. NetHack refuses an option
that is set twice, which is why the matching defaults are removed. Delete the
player file over FTP to go back to the defaults.

A rule that ships with the defaults (a menu colour, a message type, a status
highlight) can't be removed from the menu, because the config format can't
express a removal. Rules you add, and later remove, are kept and dropped
correctly. `/data/nethack-ps5.log` has one `options:` line per startup and
per save. The rules are in `userrc/userrc.h`; `make -C userrc test` runs the
host tests.

### Releasing the title

The homebrew catalog tells consoles an update exists by comparing
`contentVersion` in `/sce_sys/param.json` (`NN.NNN.NNN`), so every release
raises it and is tagged with it. The **PS5 native title** workflow does all of
it: run it by hand on `ps5` (Actions → PS5 native title → Run workflow, or
`gh workflow run ps5-native.yml --ref ps5 -f release=patch`) with `release`
set to `patch`, `minor` or `major`. It raises the version, builds, commits the
bump, tags it and publishes the release with `PPSA92042.zip` as its only
asset. `current` releases the committed value unchanged. Leave `notes` empty
to list the commits since the last release. `content-version.py` holds the
rules, and a tag pushed by hand must match `contentVersion` and be higher than
every earlier version tag. The catalog's update job then picks the release up.

### Porting notes: what a native title may and may not do

- **Title shutdown.** `ps5main.c` wraps `exit()` and asks the shell to
  close the title via `sceSystemServiceLoadExec("exit", NULL)`. Replay
  uses the same service to start a fresh copy of `/app0/eboot.bin`.
- **Missing or refused C library functions.** These are supplied by
  [mihawk-99's platform layer](https://github.com/mihawk-99/PS5_PayloadSDK)
  (`getcwd`, `opendir`, `access`, `mkstemp`, `isatty`, `fork` and others) or
  by `native_shims.c` (`lstat`, `chdir`, `getpwnam`, `setgid`,
  `cfgetospeed`, `fpathconf`, `tmpnam`). `package-native.sh` binds the
  standard names with `--defsym`, because a title must not define libc's own
  names. It doesn't bind `sysconf` or `pthread_exit`: the platform's
  versions call the originals.
- **No chdir.** NetHack's data sits at the title root, `/app0`.
  ps5-opengl's runtime resolves relative `fopen()` paths there, and
  `native_shims.c` does the same for `open()`. Everything written goes to
  `/download0/nethack` (`VAR_PLAYGROUND`).
- **One OpenGL window, no window surface, no keyboard.** PDCurses draws into
  an off-screen surface that `ps5main.c` presents with OpenGL. It wraps
  `SDL_CreateWindow`, `SDL_GetWindowSurface` and
  `SDL_UpdateWindowSurface[Rects]`. Changed rows are copied into a
  persistently mapped buffer that the presenting shader reads directly
  (OpenGL 4.6; a texture upload is the fallback): ps5-opengl uploads
  textures on the CPU at 25-35 ns a pixel, 20 ms for a menu. A frame is
  shown once per turn, when the game next waits, not once per batch of
  rectangles PDCurses hands over; and 30 frames are presented at start-up,
  as ps5-opengl stalls about 170 ms on its 30th.
- **Reading the pad.** The SDL driver reads the pad's current state when
  events are pumped, so a press and release between two reads is lost.
  PDCurses waits for a key in 50 ms naps; `PDC_napms` is wrapped to read
  the pad every 4 ms meanwhile and wake on a key.
- **No fork.** Saves are compressed with zlib (`ZLIB_COMP`) rather than by
  running `compress`. Recovery happens in the game (`SELF_RECOVER`).
- **Locks.** There's no `link()`, and no way to tell whether a lock's
  process is alive. That's why the port uses `NO_FILE_LINKS` and
  `MAXPLAYERS=0` (one game per player name).
- **Input order.** PDCurses's SDL port looks for a window redraw by taking
  the first queued event and pushing it back on at the end, which reorders
  presses that queue up behind a slow frame. `ps5main.c` wraps
  `PDC_pump_and_peep` with a version that only peeks.
- **The controller module.** `pad/` holds the DualSense code, one job a
  file: the bindings table and its parser, the stick normalizer, the chord
  tracker (layers, repeat, long press, latches), the context stack, radial
  slices, and dispatch (a binding into NetHack keys) are plain C with host
  tests (`make -C pad test`, a verdict per case). `pad.c` wires them to
  SDL's joystick events, `pad_draw.c` draws the hint strip and radials into
  an overlay the presenter lays over the frame, and `pad_nethack.c` reads
  the game's state. `win/curses` and `src/cmd.c` carry only thin hooks
  (`PS5_CONTROLLER`, `pad/pad_hooks.h`): curses reports each menu, question,
  `>>` and text prompt it opens and closes. Commands are sent by name: the
  key they are bound to, or `#name` and Return (so `extmenu` is off).
- **The system keyboard.** A title isn't given libSceImeDialog, and once
  it's loaded `sceKernelDlsym` finds none of its functions (`0x80020003`).
  What works is to link them as ordinary imports, through the SDK's
  `libSceImeDialog.so` stub, and load
  `/<sandbox word>/common/lib/libSceImeDialog.sprx` before the first call:
  the console binds an import at its first call, from the modules loaded by
  then. Until then the import's address reads 0, so `ps5main.c` calls the
  functions directly, never through a pointer. This is
  [PS5_DevilutionX](https://github.com/griches/PS5_DevilutionX)'s method for
  the mouse library. If it cannot open, the prompt is cancelled with a
  message.
- **Debugging.** `make -f Makefile.native EXTRA=-DPS5_SCREENSHOT` builds a
  title that plays as `perftest` (never the player's game), plays the
  script in `/data/nethack-input.txt` through the controller module (codes
  in `ps5main.c`: `^X` Cross, `^{1^S^}1` L1+Square, `^a6` the stick left,
  `^w` a wait; other text is typed), saves the screen and its overlay to
  `/data/nethack-screen.bmp` whenever the game waits (at most once a
  second), and logs `perf:` lines: per key, the time until the game waits
  again, its frames, upload and swap; and gaps in reading the pad. It also
  checks once that the GPU shows the frame pixel for pixel (`verify:`). The
  log is `/data/nethack-ps5.log`; release builds write no timing (one line
  there costs about 70 ms).

## The ELF payload

## Requirements

- A jailbroken PS5 that can run ELF payloads (elfldr on port 9021), plus an
  FTP server payload (e.g. ftpsrv on port 2121) to copy files over.
- To launch: either the websrv homebrew launcher, or shsrv (`hbldr`).
- Build host: Linux or WSL2 (tested on Ubuntu 24.04) with
  `clang-18 lld-18 cmake make git wget unzip python3`.

## Build

```sh
cd sys/ps5
./setup.sh          # once: SDK, SDL2 for PS5, PDCursesMod, host data files
make                # -> nethack.elf
make package        # -> pkg/NetHack/
```

## Install and run

Stable payload zips are on the [Releases](../../releases) page under `v*`
tags. Each push to `ps5` builds a nightly, which is kept as an artifact of its
**PS5 release** run (`.github/workflows/ps5-release.yml`).

1. Unzip the release (or use `pkg/NetHack/` from your own build) and copy the
   `NetHack` folder to `/data/NetHack/` on the PS5 over FTP.
2. Launch it in one of two ways:
   - **Homebrew launcher (websrv):** NetHack shows up as a tile, driven by
     `homebrew.js`.
   - **shsrv:** run `telnet <ps5> 2323`, then
     `hbldr /data/NetHack/nethack.elf`.

Saves, the high-score list and `.nethackrc` live in `/data/NetHack/`.

## Controls

A USB keyboard works for every command. On the DualSense:

| Button | Key | Action |
|---|---|---|
| D-pad / left stick | `h j k l` / `y u b n` | Move (the stick does diagonals; hold to keep walking) |
| Cross | Enter | Confirm, continue past --More-- |
| Circle | Esc | Cancel |
| Square | `,` | Pick up |
| Triangle | `i` | Inventory |
| L1 / R1 | `<` / `>` | Go up / down stairs |
| L2 | `s` | Search |
| R2 | `.` | Rest |
| Options | `#` | Extended command |
| Touchpad click | `:` | Look here |
| L3 | `;` | Farlook |
| R3 | `x` | Swap weapons |

To change a mapping in the payload, edit the `button_map` table in
`ps5main.c`. The native title's bindings are `pad/padbindings.txt`.

## Files

| File | Purpose |
|---|---|
| `ps5main.c` | Entry point. Sets up the data directory, preloads a 2× font, presents the screen (native title), feeds the controller module (native title) or maps buttons to keys (payload), then calls NetHack's `main` (compiled as `nethack_main`). |
| `pad/` | The native title's DualSense module and its bindings, `padbindings.txt`; `make -C pad test` runs its host tests. |
| `Makefile` | Cross-compiles NetHack, Lua, and PDCursesMod (pdcurses plus the sdl2 backend) and links them against SDL2. |
| `setup.sh` | One-time setup of the dependencies, into `deps/` (gitignored). |
| `homebrew.js` | Entry for the websrv homebrew launcher. |
| `nethackrc` | Default options (curses, DECgraphics, colour). |
| `mkicon.py` | Generates the 512×512 `@` icon from the built-in font. |

---

## Findings (porting notes)

### Toolchain
- The [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) ships
  `prospero-clang`, `prospero-cmake`, `prospero.mk` and so on. It installs
  without root: just unzip it anywhere. It uses the host's clang-18 and lld.
- The SDK's CMake toolchain sets `CMAKE_INSTALL_PREFIX=/user/homebrew`, which
  is the path on the PS5. Install libraries with
  `DESTDIR=$SDK/target`, otherwise you get
  `file cannot create directory: /user/homebrew/lib`.
- SDL's configure step takes several minutes. That's normal: each feature check
  is a full cross-compile and link (about 1.1 s each, and there are hundreds).
- The sysroot has **no `libm`** and **no `libsamplerate`**, even though
  SDL's generated `sdl2-config` lists `-lsamplerate`. Drop both: the math
  functions are in libc.

### Graphics and input
- The SDL2 port has real PS5 backends: video (`sceVideoOut`), joystick
  (`scePad`), and keyboard (`sceKeyboard`, so USB keyboards work). There is
  no SDL_ttf.
- PDCursesMod's SDL2 backend, built narrow (non-`PDC_WIDE`), needs no TTF. It
  falls back to a built-in 8×16 CP437 bitmap font, `font437`, a 1bpp BMP.
- PDCurses uses `pdc_font` if it is set before `initscr()`. The port preloads
  the font scaled 2× (16×32 cells, 2-entry palette), which gives a 120×33
  grid on 1920×1080.
- `font437` is defined in `pdcscrn.c`. Declare it `extern` rather than
  including `font437.h` a second time, or you get a duplicate-symbol link
  error.
- PS5 SDL's `main()` hides the splash screen, calls `SDL_main`, then calls
  `sceSystemServiceLoadExec("exit")`. The app needs a logged-in user and the
  GUI.
- The DualSense shows up as an SDL joystick: 17 buttons, 6 axes, 1 hat.
  Button numbers: 0 Cross, 1 Circle, 2 Square, 3 Triangle, 4 Touchpad,
  5 Share, 6 Options, 7 L3, 8 R3, 9 L1, 10 R1, 11–14 D-pad (up, down, left,
  right), 15 L2, 16 R2. The D-pad is reported both as buttons and as the hat.
- PDCurses reads printable characters from `SDL_TEXTINPUT`, and
  Enter and Escape from `SDL_KEYDOWN`. An `SDL_SetEventFilter` callback turns
  joystick events into those, and a 30 ms SDL timer handles hold-to-walk.

### Launching GUI homebrew
- GUI SDL apps such as LakeSnes and yquake2 aren't sent to port 9021 the way
  plain payloads are. They are launched as homebrew apps, either through the
  websrv homebrew menu (a folder with the `.elf`, a `homebrew.js` and an
  `sce_sys/icon0.png`) or through shsrv's `hbldr <elf> [args]`.

### NetHack 5.0 specifics
- Lua comes with the source (`nhlua/lua/src`), so there's nothing extra to
  download. PDCursesMod is a git submodule.
- The PS5 build needs no source patches. The config already has opt-out
  switches: `-DNOTTYGRAPHICS -DCURSES_GRAPHICS -DDEFAULT_WINDOW_SYS=\"curses\"
  -DPDCURSES -DNOMAIL -DNOSUSPEND -DNOSHELL -DNOPANICTRACE`.
- `unixmain.c` is compiled with `-Dmain=nethack_main` so that
  `ps5main.c` can own `SDL_main`.
- `src/date.c` isn't in `HOBJ`, because the Unix Makefile builds it separately.
  Leave it out and the link fails with `undefined symbol: nomakedefs`.
- Data files come from a native host build (`hints/linux-minimal`,
  no DLB). Only `include/date.h` is generated as a header.
- At runtime the game reads `NETHACKDIR`. `ps5main.c` sets it, and `HOME`, to
  the directory holding the `.elf`, falling back to `/data/NetHack`. It also
  creates `save/`, `perm`, `record`, `logfile`, `xlogfile` and `livelog`.

### Build-environment gotchas (Windows + WSL)
- If you run `wsl -- bash -lc '... $VAR ...'` from PowerShell, `$VAR`
  is expanded before bash sees it, so it often comes out empty. Put commands
  in a script file instead.
- Likewise, PowerShell expands `~` to the Windows home folder in
  `wsl -- bash ~/x.sh`. `cd` inside a `bash -lc '...'` string instead.

## Credits and licenses
NetHack is under the NetHack General Public License. SDL2 is zlib-licensed.
PDCursesMod is public domain. Lua is MIT-licensed. The PS5 SDK, the SDL
port, and the launcher conventions come from
[ps5-payload-dev](https://github.com/ps5-payload-dev) (John Törnblom et al.).
`homebrew.js` is modeled on LakeSnes's, which is GPLv3+.
