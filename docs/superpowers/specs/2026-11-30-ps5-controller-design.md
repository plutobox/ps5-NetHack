# PS5 controller: radials that teach their own shortcuts

Status: design, awaiting approval. Branch `ps5-polypiled-controller`.
Applies to the native title (`PPSA92042`, built with `-DPS5_CONTROLLER`).

## Intent and why

The DualSense support in the native title was written from scratch and is
wrong: too many menus, many bugs, and controller logic tangled through ~800
lines of patches in `win/curses`. Other NetHack front ends have already solved
gamepad play. This work replaces the homemade scheme with one taken from them,
in its own module under `sys/ps5/pad/`.

The core idea is **a radial and its shortcut are the same thing**. Holding a
layer button (L1 or R1) shows, after a short delay, a radial whose slices are
the buttons that fire them, each labelled ("Eat: L1+□"). A beginner holds L1,
reads, presses □. Later they press L1+□ without waiting and the radial never
appears. Nobody has to unlearn a menu path.

## References and what is taken from each

None of the three references has controller code that can be copied: their
gamepad code is TypeScript (Polypiled), C# (GnollHack) and Java (Amphitere),
in their GUI layers, not in the C core. What carries over is design, ported
faithfully into C.

| Reference | Path | Taken |
|---|---|---|
| Polypiled ("Polyfill") | `~/projects/Polypiled/src/game/controller-bindings.ts`, `src/game/engine/input/controller-gameplay.ts` | Named actions decoupled from buttons; per-poll pressed/released/held snapshot; **rearm latches** (a press that closes a dialog is swallowed until released, so it cannot leak into the next screen); L2 held as a run modifier |
| GnollHack | `~/GnollHack/DEVEL/gamepad_controls.md` ("On the Map", "Direction radial", "Choosing a position", "Hint badges") | Shoulder buttons as hold layers; a context button that runs the single action or offers several; direction radial; getpos mapping; button badges drawn in radials and the hint strip |
| Amphitere | `~/Amphitere/sys/android/forkfront/lib/src/com/tbd/forkfront/gamepad/` (`ChordTracker`, `KeyBindingMap`, `UiContext`, `UiContextArbiter`), `app/assets/default_keybindings/generic.json`, `context/CmdRegistry.java` | Code organisation: per-context binding tables, chord tracker, context stack, default bindings as a data file; command groups (Movement, Combat, Items, Magic, Interaction, Information, System) |

NetHack's own commands are the vocabulary: the Guidebook
(https://nethack.org/v500/Guidebook.html) and `extcmdlist` in `src/cmd.c`.

## Goals

1. Every common action on the map is one press or one layer chord.
2. Layer radials (L1, R1) and the command pages (Options) label every slice
   with the chord that fires it directly, or "pages only" when it has none.
3. `#herecmdmenu` is the context button (✕). NetHack 5 already runs the
   single choice at once (`there_cmd_menu`, `src/cmd.c`); several choices
   appear as a **context radial**. Right stick + ✕ acts on the adjacent
   square through `#therecmdmenu`.
4. Bindings live in one data file. Radials, hint bar and dispatch all read it,
   so a label can never disagree with what a button does.
5. Controller code lives in small files under `sys/ps5/pad/` with one job
   each; `ps5main.c` keeps only the platform and the presenter.
6. The pure logic (chords, bindings, context, radial layout) is built and
   tested on the PC with a command that prints PASS/FAIL.

## Non-goals (this round)

- Rebinding in the game (a follow-up; the data file is shaped for it).
- Any virtual or pointer cursor (Polypiled's stick-driven pointer, touchpad
  as a mouse). NetHack's own "pick a spot" prompt (getpos) is **not** this; it
  stays and is driven by the d-pad and stick as now.
- Polypiled's aim-and-confirm movement, camera, zoom, minimap.
- Tiles or a graphical interface; replacing curses (approach C, below).
- The ELF payload's controls beyond removing Create (it keeps its simple
  key table; the new module is native-only).

## Anti-goals (failure even if it works)

- **The Create button is used for anything**, in any context, table, hint,
  test script or fallback. It is not even read.
- A common action takes more presses or menus than in the current build.
- Input lag returns: the presenter work in `fe2c005f7` (one frame per turn,
  the pad read every 4 ms during naps) must hold. Radials must not present
  frames while the game is mid-turn.
- A slice, hint or label that disagrees with what the button actually does.
- A press leaking from one screen into the next (closing `>>` then walking).

## Constraints

- **The references take precedence over the port (owner's rule).** The
  existing PS5 controller code (`ps5main.c`'s button tables, repeat and stick
  code, hint tables; every `PS5_CONTROLLER` block in `win/curses`) is hacky
  and fragile: it is deleted, never reused or used as a model. Every
  controller behaviour, value and structure comes from Polypiled, GnollHack or
  Amphitere, and the plan cites the source for each. What stays is platform
  plumbing that has nothing to do with controller design: the OpenGL
  presenter, reading the pad during PDCurses's naps, the peek-only
  `PDC_pump_and_peep`, and the system-keyboard loader.
- Values taken from the references: repeat 400 ms then every 90 ms and long
  press 500 ms (GnollHack); left stick enters a direction at magnitude 0.40,
  leaves at 0.25, keeps its octant within π/24 of the boundary, and settles
  50 ms on first push before committing (Amphitere `AxisNormalizer`,
  `GamepadDispatcher`); right stick dead zone 0.30 (Amphitere); bindings fire
  on press, and a held repeat re-fires the binding captured at the press
  (Amphitere `ChordTracker`). The radial delay of 250 ms is the owner's.

- PDCurses (SDL2 backend) draws into an off-screen surface that `ps5main.c`
  presents with OpenGL through a persistently mapped buffer; the hint bar is
  drawn into rows below the curses area (`draw_hints`, `ps5main.c`).
- Pad events come from SDL's PS5 joystick driver: 17 buttons, 6 axes, 1 hat
  (indices in `sys/ps5/README.md`, "Graphics and input"). Create is
  `B_SHARE` (index 5); the console keeps it for captures.
- Keys reach NetHack as SDL events PDCurses reads (`push_key`); `PDC_napms`
  and `SDL_PollEvent` are wrapped so the pad is read every 4 ms. Keep this.
- Upstream files (`win/curses`, `src`) change as little as possible, guarded
  by `PS5_CONTROLLER`; PS5 logic goes in our files that upstream calls.
- A title may not `exit()` or `abort()`; bad data is reported and refused.

## Approaches considered

**A. Separate controller module under `sys/ps5/pad/`, radials drawn by the
PS5 presenter over the curses screen. (Chosen.)** Bindings become keys
NetHack already understands. The context comes from
`program_state.input_state` plus a small hook from curses. Most of the
`win/curses` patches come out. Costs: the radial renderer is new code.

**B. Keep the logic in `win/curses` and draw radials with curses.** Fewer
files, but radials become text boxes on a 120×33 grid, and it keeps the
controller tangled into curses, where the current bugs live. Rejected.

**C. A dedicated PS5 window port replacing curses.** Full control, but
reimplements every window procedure; many times the job. Rejected for now;
the right step only if tiles or a graphical interface are wanted later.

## The design

### Module layout

```
sys/ps5/pad/
  pad.h              public API used by ps5main.c and win/curses hooks
  pad_types.h        button, context, layer enums; struct binding
  pad_read.c         SDL joystick -> button down/up, stick and d-pad to 8-way,
                     d-pad pairs -> diagonals, hold-to-repeat timing
  pad_chord.c        layer and chord tracking, rearm latches       [host-tested]
  pad_bindings.c     parse padbindings.txt; lookup(context, layer, button)
                                                                   [host-tested]
  pad_context.c      current context from input_state + curses hook [host-tested]
  pad_dispatch.c     binding -> keys or command sent to NetHack
  pad_radial.c       radial layout (pure) and drawing              [layout host-tested]
  pad_hints.c        hint bar built from the bindings
  padbindings.txt    the default bindings (installed at /app0)
  test/              host tests; `make -C sys/ps5/pad test` -> PASS/FAIL
```

Names follow `ps5_pad_<subsystem>_<verb>` (`ps5_pad_chord_press`,
`ps5_pad_bindings_load`, `ps5_pad_radial_draw`). State lives in structs passed
as arguments; each `.c` file's header comment states what it owns and why.
`ps5main.c` loses the button tables, `input_filter`, repeat code and hint
tables; it calls `ps5_pad_*` from its event filter, its `SDL_PollEvent` and
`PDC_napms` wrappers, and `present()`.

### Contexts

Taken from Amphitere's `UiContext`, reduced to what curses shows:

| Context | Source |
|---|---|
| map | `input_state == commandInp`, nothing open |
| layer radial | L1 or R1 held past the delay (drawn; context stays map) |
| command pages | Options pressed on the map |
| context radial | `#herecmdmenu`/`#therecmdmenu` menu open (curses hook) |
| menu (pick one / pick any / read-only text) | curses `select_menu` hook |
| question | `yn_function` hook (few answers) |
| direction | `input_state == getdirInp` |
| position | `input_state == getposInp` |
| more | `>>` in `curses_block` |
| text entry | getline (system keyboard; in-game keyboard fallback) |

Curses keeps a context **stack** (Amphitere's `UiContextArbiter`): opening a
menu pushes, closing pops, so a question raised inside a menu returns
correctly. Every context change is logged as one line in debug builds.

### Default bindings (the map)

Layers: nothing held, **L1 held: Items**, **R1 held: Fight & Magic**.
Create is never bound.

| Button | Alone | L1 · Items | R1 · Fight & Magic |
|---|---|---|---|
| ✕ | Act here (`#herecmdmenu`); with right stick pushed, act on that square (`#therecmdmenu` + direction) | Apply | Throw |
| □ | Pick up | Eat | Zap |
| ○ | Search | Quaff | Cast |
| △ | Inventory | Read | Pray |
| D-pad ↑ | Move | Wear | Kick |
| D-pad ↓ | Move | Take off | Fight (`F` prefix) |
| D-pad ← | Move | Wield | Swap weapons |
| D-pad → | Move | Drop (several) | Engrave |
| Left stick | Move, 8-way, repeats while held | — | — |
| L2 (held) | Run: next direction runs (Polypiled `run_modifier`) | | |
| R2 | Fire quiver | | |
| L3 | Look at (`;`) | | |
| R3 | Repeat last command (`^A`) | | |
| Touchpad | Message history (`^P`) | | |
| Options | Command pages | | |

Stairs need no buttons: ✕ on a staircase runs it at once (see "The context
button"). The rest of NetHack's commands
are on the command pages.

### The context button

`#herecmdmenu` on your own square (`there_cmd_menu_self`, `src/cmd.c`) always
lists Rest, Search, Look here, Pray, Engrave, Attributes and Access memories,
and Inventory and Drop when carrying anything: at least 7 entries, so its
"one choice runs at once" branch is never taken for ✕ as it stands.

**Decided by the owner:** when the pad sends ✕, the menu lists only what is
special about the square: quaff/dip (fountain, sink), sit (throne), offer
(altar), up/down (stairs, ladders), dismount, monster ability, pick up, loot,
tip, eat. The always-present entries (inventory, drop, rest, search, look
here, pray, engrave, attributes, memories, spells) are left out; they have
their own buttons or command-page slots. Then NetHack's own rules apply: one
entry runs at once (stairs are one press), several show the context radial,
none does nothing. Implemented as a small `PS5_CONTROLLER` change in
`there_cmd_menu_self` (`src/cmd.c`), active only for a pad-sent ✕, so
`#herecmdmenu` typed or bound elsewhere is unchanged.

### Item prompts

"What do you want to eat? [fg or ?*]" and the like open their item menu at
once, as today (`OPTIONS=force_invmenu` in `sys/ps5/nethackrc`), so L1+□ goes
straight to the list of edible items. They are the list menu, not a radial
(an inventory changes too much for slot positions to be learnt). *Builder's
call, made in review.*

### Radials

**Slices and choosing (decided by the owner).** Every radial has 8 slices
at the 8 left-stick directions, and the stick chooses. No slice is ever
"cancel"; cancelling is never drawn as a slice. Slice positions follow the
buttons: △ north, ○ east, ✕ south, □ west, and the d-pad entries on the
diagonals, rotated clockwise: ↑ north-west, → north-east, ↓ south-east,
← south-west. So a layer slice sits where its shortcut button sits on the pad.

- **Held radials** (L1, R1; and the context radial while ✕ is still held):
  hold the button, push the stick toward a slice, release the button → that
  slice fires. Released with the stick centred → cancelled, nothing happens.
  While a layer is held the left stick aims and does not walk.
- **Clicked radials** (questions, command pages, and a context radial whose
  ✕ was released before it appeared): aim with the stick, ✕ chooses, ○
  closes. ○ appears in the hint bar, not as a slice.

- **Layer radial:** L1 or R1 held 250 ms shows its radial; each slice has a
  button badge, the action name and its chord. Pressing a slice's button
  (L1+□) fires it at once, with or without the radial showing; that is the
  shortcut the radial teaches. Releasing the layer with no press and no aim
  does nothing.
- **Command pages:** Options opens a radial of pages, one per group (Items,
  Fight & Magic, Interaction, Movement, Information, System), 8 slices each,
  L1/R1 changing page. A slice with a chord shows it; one without says
  "pages only".
- **Context radial:** a `#herecmdmenu`/`#therecmdmenu` menu of up to 8
  entries shows as a radial; more than 8 falls back to the list menu. Only
  these two commands' menus become radials, never other small menus: the
  command marks its menu for the pad (a `PS5_CONTROLLER` line in
  `there_cmd_menu`), since curses cannot otherwise tell where a menu came
  from and matching prompt text is fragile. *Made in review.*
- **Question radial:** `yn_function` prompts with up to 8 answers show as a
  radial (clicked). Following GnollHack's y/n rule (Y answers Yes, X answers
  No, focus starts on the default) and Amphitere's `NH_Question` (Y = the
  default): y sits north (△'s place) and △ answers it directly, n sits west
  (□'s place) and □ answers it directly, others fill south, east, then the
  diagonals; ✕ with the stick centred answers the default; ○ is Escape.
  Escape and `#` never get a slice.
- **Direction radial:** shown for "In what direction?". D-pad and left stick
  answer at once, ✕ is self (`.`), L1/R1 up/down (`<`/`>`), ○ cancels. As
  in GnollHack's direction radial, when a trigger's command (R2 Fire) raised
  the prompt and the trigger is still held, it is a held radial: aim and
  release the trigger to fire that way; release centred cancels.

Radials are drawn by the presenter over the presented frame, never into
PDCurses's pixels, and appear only while the game waits for input.

### Other contexts

Each row follows a reference, not the current port (owner's rule: the
existing PS5 controller code is hacky and fragile and is not a source).

| Context | Controls | Source |
|---|---|---|
| Menu | Left stick / d-pad ↑↓ move the focus (repeat); d-pad ←→ page; ✕ select (pick one) or toggle (pick any); **hold ✕ 0.5 s** on a row to set its count (↑↓ change, ✕ set, ○ cancel); □ OK (accept the selection); △ All/None (pick any); L1/R1 previous/next section heading; L2/R2 first/last row; ○ cancel | GnollHack "Menus, Dialogs and Text Windows"; Amphitere `MenuFragment` (L2/R2 ends, count on a row) |
| Text to read | Left stick / d-pad ↑↓ scroll, L1/R1 page, L2/R2 start/end, ✕ or ○ close | GnollHack "Text viewer" |
| `>>` | ✕ continue, ○ skip the turn's messages; directions ignored | Amphitere `MORE_PROMPT` context |
| Position | Left stick moves the cursor, 8 squares at a time at full push; d-pad moves 1; ✕ select, ○ cancel, L1/R1 previous/next interesting spot, L2/R2 previous/next monster, △ cursor to the hero | GnollHack "Choosing a position" |
| Text entry | The system keyboard opens as soon as the prompt appears; its OK submits, its cancel cancels the prompt; if it cannot open, the prompt is cancelled and a message says why (no keyboard drawn in the game) | GnollHack "Text fields" (getline opens the keyboard at once) |

All of these are rows in `padbindings.txt`, not code.

### The bindings file

One binding per line, whitespace-separated, `#` comments:

```
# context   layer  button    action             label            group
map         -      cross     cmd:herecmdmenu    "Act here"       interaction
map         L1     square    cmd:eat            "Eat"            items
map         -      l2        pad:run            "Run"            movement
menu        -      triangle  key:\n             "Done"           -
```

Actions: `cmd:<extended command name>`, `key:<keys>`, `pad:<pad action>`
(run, page, layer, …). Rejected on load, with the line number logged: an
unknown context, button, layer or command; `create` as a button; the same
(context, layer, button) twice. The command pages are rows with context
`pages`. Shipped at `/app0/padbindings.txt` and compiled in as a fallback
from the same file, so a missing or broken file still leaves a working pad.

### Dispatch

`cmd:` actions are resolved through NetHack's command table, not hard-coded
keys: `cmd_from_func` on the `extcmdlist` entry gives the key currently bound,
so it works whatever `number_pad` or `BIND` says. Commands with no key must
still work with `extmenu` on (the `#` prompt would open a menu); the builder
picks the mechanism (see "Left to the builder").

### What leaves `win/curses`

Every existing `PS5_CONTROLLER` block is removed: `ps5_pad_key`'s tables
(`cursmisc.c`), the button-row dialog, the menu highlight and count code,
the drawn keyboard, the hint numbering in `cursdial.h`. Added fresh, as thin
hooks calling `ps5_pad_*`: context push/pop at menu, question, `>>` and
getline; a menu focus written to the GnollHack/Amphitere menu rules above
(curses menus only take letters otherwise); handing a small `PICK_ONE` menu
or question to the radial; the system keyboard call.
Unrelated fixes in those patches (the idle-checkpoint guard,
`curses_read_poskey`, the `ret > 255` guard in `curses_block`) stay.

## Verification

- `make -C sys/ps5/pad test` on the PC: chord tracking (layer then button,
  release order, rearm latch, repeat), bindings parsing and rejection
  (including `create`), context resolution, radial slot placement. Prints a
  verdict per case and PASS/FAIL overall.
- A table check: every `cmd:` in `padbindings.txt` names a real extended
  command (run against `extcmdlist` in a host build).
- On the console, the `PS5_SCREENSHOT` build's scripted input
  (`/data/nethack-input.txt`) gains held buttons (`^{1` … `^}1` hold/release
  L1) so a run can drive L1+□ and capture the radial; the `^C` Create escape
  is removed. `perf:` lines confirm key-to-frame time is no worse than
  `fe2c005f7`.

## Decided in conversation

- Approach A.
- Radial and chord are one mechanism; slices show their chord.
- Similar actions grouped by layer and page.
- Bindings stored as data; rebinding later.
- `#herecmdmenu` as the context button, trimmed to the square's own actions
  when sent by the pad.
- No Create, no cursor (as defined above).
- Radial slices at the 8 stick directions; held radials fire on release
  toward a slice and cancel on release centred; no cancel slice anywhere.

## Left to the builder

- How keyless commands are sent (NetHack's command queue, `cmdq_add_ec`, or
  a key bound at start-up).
- Radial drawing method (a second overlay buffer composited by the presenting
  shader is suggested), sizes, colours, badge art.
- Nothing on timing: the values are fixed from the references (see
  Constraints).
- Command-page contents beyond the groups named.
