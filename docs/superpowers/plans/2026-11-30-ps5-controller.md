# PS5 Controller Rework Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the native title's homemade DualSense layer with a bindings-driven module under `sys/ps5/pad/`, built from Polypiled, GnollHack and Amphitere, whose L1/R1 layer radials label every slice with the chord that fires it.

**Architecture:** Pure C logic (bindings, stick normalizer, chord tracker, context stack, radial slots, dispatch) is host-built and host-tested. A game-linked glue file (`pad.c`) owns the one global `struct ps5_pad`, turns SDL joystick events into bindings and bindings into keys for PDCurses, and draws radials and the hint strip into an overlay the presenter composites. Every existing `PS5_CONTROLLER` controller block is deleted; `win/curses` gets fresh thin hooks; `src/cmd.c` gains a pad-only trim of `#herecmdmenu`.

**Tech Stack:** C99, SDL2 (ps5-opengl), PDCursesMod SDL2 backend, NetHack 5.0 curses interface, OpenGL 4.6 presenter in `sys/ps5/ps5main.c`; host tests with the system `cc`.

**Spec:** `docs/superpowers/specs/2026-11-30-ps5-controller-design.md`

## Global Constraints

- **References take precedence over the port.** The existing PS5 controller code is hacky and fragile: it is deleted, not reused, refactored or imitated. Each task names the reference it ports; when a reference and the old port disagree, the reference wins. Kept platform plumbing only: the OpenGL presenter, `__wrap_PDC_napms` reading the pad every 4 ms, the peek-only `__wrap_PDC_pump_and_peep`, `push_key`, `ps5_text_input` (system keyboard loader).
- Reference paths: GnollHack `~/GnollHack/DEVEL/gamepad_controls.md`; Amphitere `~/Amphitere/sys/android/forkfront/lib/src/com/tbd/forkfront/gamepad/` and `.../window/menu/MenuFragment.java`, `.../dialog/NH_Question.java`, `~/Amphitere/sys/android/app/assets/default_keybindings/generic.json`; Polypiled `~/projects/Polypiled/src/game/controller-bindings.ts`, `src/game/engine/input/controller-gameplay.ts`, `src/game/engine/input/input-commands.ts`.
- The Create button (SDL joystick button 5) is never read, bound, hinted, scripted or used as a fallback; `create` in the bindings file is a load error.
- No virtual/pointer cursor. NetHack's getpos stays, with GnollHack's controls.
- Upstream files (`win/curses/*`, `src/cmd.c`) change only inside `#ifdef PS5_CONTROLLER`, as little as possible.
- Names: `ps5_pad_<subsystem>_<verb>[_<object>]`; constants `PS5_PAD_*`.
- Constants in `pad_types.h`, with their source in a comment: `PS5_PAD_RADIAL_DELAY_MS 250` (owner), `PS5_PAD_REPEAT_DELAY_MS 400`, `PS5_PAD_REPEAT_RATE_MS 90`, `PS5_PAD_LONG_PRESS_MS 500` (GnollHack), `PS5_PAD_STICK_ENTER 0.40f`, `PS5_PAD_STICK_EXIT 0.25f`, `PS5_PAD_STICK_HYSTERESIS (M_PI / 24.0)`, `PS5_PAD_STICK_SETTLE_MS 50`, `PS5_PAD_RSTICK_DEADZONE 0.30f` (Amphitere), `PS5_PAD_STICK_FULL 0.90f` (plan's call: GnollHack says "full push" without a number).
- No `exit()`, `abort()` or bare `assert()` in title code; bad data is logged (`printf("pad: ...")`) and refused.
- Input lag must not regress from `fe2c005f7`: the overlay is drawn only while the game waits for input.
- Commands are named by extended-command name and resolved at run time (`cmd_from_func`); a command without a key is sent as `#name` + Enter (Polypiled `executeExtendedCommand`), which needs `OPTIONS=!extmenu`.
- Host tests: `make -C sys/ps5/pad test` → last line `verdict=PASS cases=<n>`.
- Console build: `cd sys/ps5 && make -f Makefile.native && bash package-native.sh --build`.

## Review Focus

1. **A layer tapped, or released with the stick centred**, fires nothing on the map; released after a shortcut (L1+□, then let go with the stick pushed) it does not fire a second action; in menus L1/R1 still jump sections. → Task 4 `test_chord_layer_tap_fires_nothing`, `test_chord_release_after_shortcut`; Task 7 `test_dispatch_menu_l1_section`.
2. **A held button carried across a screen change** (✕ held as `>>` closes; stick held as a menu opens) must not repeat or fire in the new screen until released. → Task 4 `test_chord_latch_swallows_until_release`.
3. **The stick swept through octants on first push** (from centre to north-east passing north) must give one move, north-east, not two. → Task 3 `test_stick_settle_commits_final_octant`.
4. **A broken or missing bindings file** leaves the built-in table in force whole, never half a file. → Task 1 `test_bindings_parse_error_leaves_table_empty`; Task 2 `test_bindings_fallback_is_valid`.
5. **A context menu or question at the radial limit** (8 vs 9 entries; Escape or `#` among the choices) radials at 8, lists at 9, never puts `#` or Escape on a slice. → Task 6 `test_slots_menu_limit`, `test_slots_question_skips_hash`.

---

## File Structure

```
sys/ps5/pad/
  pad_types.h        enums, struct ps5_pad_binding, constants           (Task 1)
  pad_bindings.[ch]  parse/find bindings            (Amphitere KeyBindingMap)  (Task 1)
  padbindings.txt    default table, also compiled in (Amphitere generic.json)  (Task 2)
  pad_stick.[ch]     stick -> octant, settle, full push (Amphitere AxisNormalizer) (Task 3)
  pad_chord.[ch]     layers, chords, repeat, long press, latches (Amphitere ChordTracker, Polypiled latches) (Task 4)
  pad_context.[ch]   context stack + resolution     (Amphitere UiContextArbiter)  (Task 5)
  pad_slots.[ch]     radial slices and labels       (GnollHack radials)          (Task 6)
  pad_dispatch.[ch]  binding -> keys / menu op      (Polypiled input-commands)   (Task 7)
  pad.[ch]           game glue: state, SDL events, hooks, menu-op queue        (Task 8)
  pad_draw.c         radials + hint strip into the overlay (GnollHack hint badges) (Task 9)
  test/pad_test.c    one host test binary                                     (Task 1+)
  test/known_cmds.sh extended-command names from src/cmd.c                    (Task 2)
  Makefile           `test` target                                            (Task 1)
sys/ps5/ps5main.c    controller code deleted; calls ps5_pad_*                 (Task 8, 9)
sys/ps5/Makefile.native, package-native.sh, nethackrc                         (Task 8)
win/curses/cursmisc.c, cursdial.[ch], cursmesg.c: old blocks deleted, hooks added (Task 8)
src/cmd.c            pad trim of there_cmd_menu_self + radial marker          (Task 8)
sys/ps5/README.md                                                             (Task 10)
```

---

### Task 1: Types, bindings parser, host test harness

Ports Amphitere `KeyBinding`, `KeyBindingMap` (per-context lookup) and the parsing half of `KeyBindingDefaultsLoader`, with Polypiled's normalisation rule (a bad entry never half-applies).

**Files:** Create `sys/ps5/pad/pad_types.h`, `pad_bindings.h`, `pad_bindings.c`, `test/pad_test.c`, `Makefile`.

**Interfaces — Produces:**
- `enum ps5_pad_button { PS5_PAD_CROSS, PS5_PAD_CIRCLE, PS5_PAD_SQUARE, PS5_PAD_TRIANGLE, PS5_PAD_UP, PS5_PAD_DOWN, PS5_PAD_LEFT, PS5_PAD_RIGHT, PS5_PAD_L1, PS5_PAD_R1, PS5_PAD_L2, PS5_PAD_R2, PS5_PAD_L3, PS5_PAD_R3, PS5_PAD_TOUCHPAD, PS5_PAD_OPTIONS, PS5_PAD_BUTTON_COUNT };` — no Create member; the first eight are the radial slots.
- `enum ps5_pad_layer { PS5_PAD_LAYER_NONE, PS5_PAD_LAYER_L1, PS5_PAD_LAYER_R1 };`
- `enum ps5_pad_context { PS5_PAD_CTX_MAP, PS5_PAD_CTX_PAGES, PS5_PAD_CTX_CONTEXT_MENU, PS5_PAD_CTX_MENU_ONE, PS5_PAD_CTX_MENU_ANY, PS5_PAD_CTX_TEXT, PS5_PAD_CTX_QUESTION, PS5_PAD_CTX_PROMPT, PS5_PAD_CTX_DIRECTION, PS5_PAD_CTX_POSITION, PS5_PAD_CTX_MORE, PS5_PAD_CTX_GETLINE, PS5_PAD_CTX_COUNT };` (Amphitere `UiContext`, reduced; `PROMPT` = a single-key prompt not shown as a question radial.)
- `enum ps5_pad_action_kind { PS5_PAD_ACT_CMD, PS5_PAD_ACT_KEY, PS5_PAD_ACT_PAD };`
- `struct ps5_pad_action { enum ps5_pad_action_kind kind; char arg[32]; };`
- `struct ps5_pad_binding { enum ps5_pad_context context; enum ps5_pad_layer layer; enum ps5_pad_button button; struct ps5_pad_action action; struct ps5_pad_action long_action; int has_long; char label[24]; char group[16]; int page; };` (`long_action`: fires at `PS5_PAD_LONG_PRESS_MS` instead of `action`, GnollHack "hold A on a menu row"; `page` ≥ 0 only for `pages` rows, numbered by first appearance of `group`.)
- `struct ps5_pad_bindings { struct ps5_pad_binding rows[PS5_PAD_MAX_BINDINGS]; int count; };`, `PS5_PAD_MAX_BINDINGS 256`.
- `int ps5_pad_bindings_parse(struct ps5_pad_bindings *out, const char *text, char *err, size_t errsize);` → 0, or −1 with `err` = `"line <n>: <reason>"` and `out->count == 0`.
- `const struct ps5_pad_binding *ps5_pad_bindings_find(const struct ps5_pad_bindings *b, enum ps5_pad_context c, enum ps5_pad_layer l, enum ps5_pad_button btn);`
- `const char *ps5_pad_button_name(enum ps5_pad_button)` (`cross circle square triangle up down left right l1 r1 l2 r2 l3 r3 touchpad options`), `const char *ps5_pad_context_name(enum ps5_pad_context)` (`map pages context menu_one menu_any text question prompt direction position more getline`).

Format: `context layer button action "label" group [long:<action>]`; `#` comments; layer `-`/`L1`/`R1`; action `cmd:<name>`, `key:<keys>` (`\n`, `\e`, `^X` escapes), `pad:<name>`.

- [ ] **Step 1: Failing tests** (runner prints `PASS <name>` / `FAIL <name>: <why>`, then `verdict=PASS|FAIL cases=<n>`):
  - `test_bindings_parse_basic`: `map L1 square cmd:eat "Eat" items` → one row `{MAP, L1, SQUARE, {CMD,"eat"}, has_long 0, "Eat", "items", -1}`; `find(MAP,L1,SQUARE)` returns it; `find(MAP,NONE,SQUARE)` NULL.
  - `test_bindings_long_action`: `menu_one - cross pad:select "Select" - long:pad:count` → `has_long 1`, `long_action {PAD,"count"}`.
  - `test_bindings_key_escapes`: `key:\n` → `"\n"`, `key:\e` → `"\033"`, `key:^A` → `"\001"`.
  - `test_bindings_rejects_create`: button `create` → −1, err starts `"line 1: "` and contains `create`.
  - `test_bindings_rejects_duplicate`: two `map - cross` rows → −1, `"line 2: ..."`.
  - `test_bindings_rejects_unknown`: unknown context, layer, button, action prefix → −1 each, with its line.
  - `test_bindings_parse_error_leaves_table_empty`: 3 good rows then a bad one → −1, `count == 0`.
  - `test_bindings_pages_numbered`: `pages` groups `items, items, fight, items` → pages 0,0,1,0.
- [ ] **Step 2:** `Makefile` target `test`: `cc -std=c99 -Wall -Wextra -Werror -I. -o test/pad_test test/pad_test.c <pad sources> -lm && ./test/pad_test`. Run → FAIL.
- [ ] **Step 3:** Implement; header comment cites Amphitere `KeyBindingMap` and states why Create is refused.
- [ ] **Step 4:** Run → `verdict=PASS cases=8`.
- [ ] **Step 5:** Commit `PS5 pad: bindings types and parser (after Amphitere)`.

### Task 2: Default bindings table

Ports the shape of Amphitere `generic.json` (one row per chord) with GnollHack's and the spec's assignments.

**Files:** Create `sys/ps5/pad/padbindings.txt`, `test/known_cmds.sh`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Produces:** `padbindings.txt`; Makefile-generated `pad_default_bindings.h` with `static const char ps5_pad_default_bindings[]` (the file plus NUL, via `xxd -i`), used by tests now and the title in Task 8.

Rows (spec "Default bindings" and "Other contexts"):
- `map -`: cross `pad:here` "Act here"; square `cmd:pickup`; circle `cmd:search`; triangle `cmd:inventory`; up/down/left/right `pad:move`; l2 `pad:run` "Run"; r2 `cmd:fire`; l3 `cmd:glance` "Look at"; r3 `cmd:repeat`; touchpad `cmd:prevmsg` "Messages"; options `pad:pages` "Commands".
- `map L1` (group `items`): cross apply, square eat, circle quaff, triangle read, up wear, down takeoff, left wield, right droptype "Drop several".
- `map R1` (group `fight`): cross throw, square zap, circle cast, triangle pray, up kick, down fight, left swap, right engrave.
- `menu_one` / `menu_any` (GnollHack menus; Amphitere `MenuFragment` L2/R2): up/down `pad:focus_up|focus_down`; left/right `pad:page_prev|page_next`; cross `pad:select` (menu_one) / `pad:toggle` (menu_any), both `long:pad:count`; square `pad:ok` "OK"; triangle `pad:all_none` "All/None" (menu_any only); l1/r1 `pad:section_prev|section_next`; l2/r2 `pad:first|last`; circle `key:\e` "Cancel".
- `text` (GnollHack text viewer): up/down `pad:focus_up|focus_down` "Scroll"; l1/r1 `pad:page_prev|page_next`; l2/r2 `pad:first|last`; cross and circle `key:\e` "Close".
- `more` (Amphitere `MORE_PROMPT`): cross `key:\n` "Continue"; circle `key:\e` "Skip messages".
- `prompt`: cross `key:\n`, square `key:*` "Everything", triangle `key:?` "List", circle `key:\e`.
- `direction`: up/down/left/right `pad:move`; cross `key:.` "Here"; l1 `key:<` "Up"; r1 `key:>` "Down"; circle `key:\e`.
- `position` (GnollHack "Choosing a position"): up/down/left/right `pad:move`; cross `key:.` "Select"; l1 `key:A` / r1 `key:a` "Interesting"; l2 `key:M` / r2 `key:m` "Monsters"; triangle `key:@` "Hero"; circle `key:\e`.
- `context`, `question`: circle `key:\e` "Close" (slices are dynamic, Task 6).
- `pages` (slots in order cross, square, circle, triangle, up, down, left, right):
  - `items`: apply eat quaff read wear takeoff wield droptype
  - `items2`: puton remove quiver adjust dip rub invoke tip
  - `fight`: throw zap cast pray kick fight swap engrave
  - `fight2`: fire enhance turn monster
  - `interact`: open close loot chat force untrap sit offer
  - `move`: travel up down ride jump wait
  - `info`: look terrain overview attributes known showspells seeall prevmsg
  - `system`: save options help annotate — `#quit` deliberately absent.

- [ ] **Step 1: Failing tests:** `test_bindings_fallback_is_valid` (parse → 0); `test_bindings_no_create_anywhere` (no `create` token, case-insensitive); `test_bindings_cmds_exist` (every `cmd:` arg is in `test/known_cmds.txt`, generated by `known_cmds.sh` from the quoted names of `extcmdlist` entries in `src/cmd.c`); `test_bindings_layers_full` (`map L1`, `map R1` each bind exactly the 8 slot buttons); `test_bindings_pages_max8` (≤ 8 rows per page, slot buttons only).
- [ ] **Step 2:** Run → FAIL. **Step 3:** Write the table, script and Makefile rules. **Step 4:** Run → PASS.
- [ ] **Step 5:** Commit `PS5 pad: default bindings table`.

### Task 3: Stick normalizer

Ports Amphitere `AxisNormalizer.processLeftStick` (magnitude enter/exit, octant hysteresis) and `GamepadDispatcher`'s 50 ms settle; adds GnollHack's full-push flag for getpos.

**Files:** Create `pad_stick.h`, `pad_stick.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Produces:**
- `struct ps5_pad_stick { int octant; int pending; uint32_t settle_until; int committed; };` (octant 0–7 = N, NE, E, SE, S, SW, W, NW; −1 none.)
- `struct ps5_pad_stick_event { int changed; int octant; int full; };` (`full`: magnitude ≥ `PS5_PAD_STICK_FULL`.)
- `void ps5_pad_stick_reset(struct ps5_pad_stick *s);`
- `struct ps5_pad_stick_event ps5_pad_stick_update(struct ps5_pad_stick *s, float x, float y, uint32_t now_ms);` — x, y in −1…1, y down positive (SDL). Enter at magnitude ≥ 0.40, leave below 0.25; change octant only when the angle is more than π/24 past the boundary; first push from centre waits 50 ms and commits the octant current then; later octant changes are immediate.
- `struct ps5_pad_stick_event ps5_pad_stick_poll(struct ps5_pad_stick *s, uint32_t now_ms);` — commits a pending first push when its settle time passes.
- `int ps5_pad_rstick_dir(float x, float y);` — octant, or −1 below `PS5_PAD_RSTICK_DEADZONE`.

- [ ] **Step 1: Failing tests:** `test_stick_deadzone` (0.39 → none; 0.41 then settle → committed N for (0,−0.41)); `test_stick_exit_hysteresis` (committed at 0.5, drop to 0.3 → still N, 0.2 → none); `test_stick_octant_hysteresis` (committed E; angle 22.5°+5° toward NE → still E; +10° → NE); `test_stick_settle_commits_final_octant` (t0 N at 0.5, t20 NE → nothing yet; `poll(50)` → NE, once); `test_stick_full_push` (0.95 → `full 1`; 0.6 → 0); `test_rstick_dir` (0.29 → −1; (1,0) → 2).
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: stick normalizer (after Amphitere)`.

### Task 4: Chord tracker

Ports Amphitere `ChordTracker` (fire on press; pure modifiers swallowed; repeat re-fires the binding captured at the press), GnollHack's shoulder layers, repeat 400/90 ms and 500 ms long press, and Polypiled's rearm latches (`applyControllerConfirmRearmLatch`).

**Files:** Create `pad_chord.h`, `pad_chord.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Produces:**
- `struct ps5_pad_chord { unsigned held; unsigned latched; enum ps5_pad_layer layer; uint32_t layer_since; int layer_used; enum ps5_pad_button repeat_button; enum ps5_pad_layer repeat_layer; uint32_t repeat_next; enum ps5_pad_button long_button; uint32_t long_at; int layers_enabled; };`
- `struct ps5_pad_fire { int fired; enum ps5_pad_layer layer; enum ps5_pad_button button; int repeat; int is_long; };`
- `enum ps5_pad_press_mode { PS5_PAD_PRESS_ONCE, PS5_PAD_PRESS_REPEAT, PS5_PAD_PRESS_LONG };` — the caller passes the mode of the binding found for the press (`REPEAT` for moves, focus, page, scroll; `LONG` when the binding `has_long`).
- `void ps5_pad_chord_reset(struct ps5_pad_chord *c);`
- `void ps5_pad_chord_set_layers(struct ps5_pad_chord *c, int enabled);` — on in MAP only; elsewhere L1/R1 are plain buttons.
- `struct ps5_pad_fire ps5_pad_chord_press(struct ps5_pad_chord *c, enum ps5_pad_button b, enum ps5_pad_press_mode mode, uint32_t now_ms);` — `LONG` buttons fire nothing on press.
- `struct ps5_pad_fire ps5_pad_chord_release(struct ps5_pad_chord *c, enum ps5_pad_button b, int aim_dir, uint32_t now_ms);` — a `LONG` button released before 500 ms fires its short action; the held layer released with `aim_dir ≥ 0` and `!layer_used` fires `{layer, ps5_pad_dir_button(aim_dir)}`; otherwise nothing.
- `struct ps5_pad_fire ps5_pad_chord_poll(struct ps5_pad_chord *c, uint32_t now_ms);` — a due repeat (same layer and button as the press), or a long press reaching 500 ms (`is_long 1`).
- `enum ps5_pad_layer ps5_pad_chord_radial(const struct ps5_pad_chord *c, uint32_t now_ms);` — layer held ≥ 250 ms, else NONE.
- `void ps5_pad_chord_latch(struct ps5_pad_chord *c);` — held buttons stop repeating, their next release is swallowed, and they fire again only on a new press.
- `int ps5_pad_chord_is_held(const struct ps5_pad_chord *c, enum ps5_pad_button b);`
- `enum ps5_pad_button ps5_pad_dir_button(int dir);` (N→TRIANGLE, NE→RIGHT, E→CIRCLE, SE→DOWN, S→CROSS, SW→LEFT, W→SQUARE, NW→UP) and its inverse `int ps5_pad_button_dir(enum ps5_pad_button b)` (−1 for non-slot buttons).

- [ ] **Step 1: Failing tests:**
  - `test_chord_plain_press_fires`: SQUARE ONCE → `{1, NONE, SQUARE}`.
  - `test_chord_layer_then_button`: L1 (nothing), SQUARE → `{1, L1, SQUARE}`.
  - `test_chord_layer_tap_fires_nothing`: L1 down/up (aim −1) at 0/100 and 0/600 → nothing; `layer == NONE`.
  - `test_chord_release_aimed`: L1, release aim 6 → `{1, L1, SQUARE}`; aim 0 → TRIANGLE.
  - `test_chord_release_after_shortcut`: L1, SQUARE down/up (fires once), L1 up aim 2 → nothing.
  - `test_chord_radial_delay`: L1 from 0 → `radial(249)` NONE, `radial(250)` L1.
  - `test_chord_layers_disabled`: `set_layers(0)`, L1 → `{1, NONE, L1}`.
  - `test_chord_repeat`: UP REPEAT at 0 → fired; `poll(399)` none; `poll(400)` repeat; `poll(489)` none; `poll(490)` repeat; release → `poll(2000)` none.
  - `test_chord_repeat_keeps_layer`: L1 held, UP REPEAT, release L1, `poll(400)` → `{L1, UP, repeat}` (Amphitere `activeBindings`).
  - `test_chord_long_press`: CROSS LONG at 0 → nothing; release at 300 → `{CROSS, is_long 0}`; again at 1000, `poll(1500)` → `{CROSS, is_long 1}`, release at 1600 → nothing.
  - `test_chord_latch_swallows_until_release`: CROSS REPEAT, `latch()`, `poll(2000)` none; release → nothing; press → fires.
  - `test_chord_reset_clears_layer`: hold L1 and UP, `reset()` → layer NONE, `poll(2000)` none.
  - `test_chord_dir_button_roundtrip`: dir 0–7 round-trips; `button_dir(L2) == -1`.
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: chord tracker (after Amphitere, GnollHack, Polypiled)`.

### Task 5: Context stack

Ports Amphitere `UiContextArbiter`: base context never popped, `pop(expected)` tolerant of mismatch, implicit override from the game's state when only the base is on the stack.

**Files:** Create `pad_context.h`, `pad_context.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Produces:**
- `enum ps5_pad_input { PS5_PAD_IN_COMMAND, PS5_PAD_IN_GETPOS, PS5_PAD_IN_GETDIR, PS5_PAD_IN_OTHER };`
- `struct ps5_pad_context_stack { enum ps5_pad_context items[16]; int depth; };`
- `void ps5_pad_context_push(struct ps5_pad_context_stack *s, enum ps5_pad_context c);` (full: log, drop)
- `void ps5_pad_context_pop(struct ps5_pad_context_stack *s, enum ps5_pad_context expected);` (top ≠ expected: remove the topmost `expected` if present, as Amphitere `remove`, and log; absent: log, no-op)
- `enum ps5_pad_context ps5_pad_context_current(const struct ps5_pad_context_stack *s, enum ps5_pad_input in);` → top if depth > 0; else COMMAND→MAP, GETPOS→POSITION, GETDIR→DIRECTION, OTHER→PROMPT.
- [ ] **Step 1: Failing tests:** `test_context_from_input` (4 mappings); `test_context_stack_top_wins` (MENU_ONE over COMMAND, then QUESTION, pop QUESTION → MENU_ONE); `test_context_pop_mismatch` (push MENU_ONE, MORE; pop MENU_ONE → depth 1, top MORE); `test_context_overflow` (17 pushes → depth 16).
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: context stack (after Amphitere)`.

### Task 6: Radial slices and labels

Ports GnollHack's radials (slices with button badges and the command's name; hub names the radial) and its y/n rule, with Amphitere `NH_Question` (Y = default) and the spec's slice placement.

**Files:** Create `pad_slots.h`, `pad_slots.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Consumes:** Task 1, Task 4 `ps5_pad_button_dir`. **Produces:**
- `#define PS5_PAD_SLOTS 8` — slot i is button i (CROSS…RIGHT), drawn at direction `ps5_pad_button_dir(i)`.
- `struct ps5_pad_slot { int used; char label[24]; char chord[24]; char key; };` (`key`: the character a dynamic slice sends.)
- `struct ps5_pad_radial { char title[24]; struct ps5_pad_slot slots[PS5_PAD_SLOTS]; char default_key; };`
- `const char *ps5_pad_button_word(enum ps5_pad_button)` → `"Cross" "Circle" "Square" "Triangle" "Up" "Down" "Left" "Right" "L1" "R1" "L2" "R2" "L3" "R3" "Touchpad" "Options"` (the CP437 font has no PlayStation shapes; badges are drawn in Task 9). A chord reads `"L1+Square"`.
- `void ps5_pad_slots_layer(const struct ps5_pad_bindings *b, enum ps5_pad_layer l, struct ps5_pad_radial *out);` — title from the group (`items`→"Items", `fight`→"Fight & Magic"; one table here).
- `int ps5_pad_slots_page(const struct ps5_pad_bindings *b, int page, struct ps5_pad_radial *out);` → 0, or −1 for no such page. Chord = the `map` row with the same `cmd:` arg (`"R1+Circle"`, or `"Square"` unlayered), else `"pages only"`.
- `int ps5_pad_slots_question(const char *choices, char def, struct ps5_pad_radial *out);` → 0, or −1 for more than 8 usable choices. `y`→TRIANGLE (N), `n`→SQUARE (W), the rest in order CROSS (S), CIRCLE (E), UP, RIGHT, DOWN, LEFT; `\033` and `#` skipped; labels "Yes" "No" "Quit" "All" for y n q a, else the letter; `default_key = def`.
- `int ps5_pad_slots_menu(const char *const *labels, const char *selectors, int n, struct ps5_pad_radial *out);` → 0 for 1 ≤ n ≤ 8, else −1; items in slot order CROSS, SQUARE, TRIANGLE, CIRCLE, UP, RIGHT, DOWN, LEFT; `key` = selector.
- [ ] **Step 1: Failing tests:** `test_slots_layer_l1` (SQUARE = `{used, "Eat", "L1+Square"}`, title "Items", 8 used); `test_slots_page_chord_or_pages_only` (`eat` → "L1+Square"; `open` → "pages only"; page 99 → −1); `test_slots_question_ynq` (`"ynq"`, def `'n'` → TRIANGLE 'y' "Yes", SQUARE 'n' "No", CROSS 'q' "Quit", `default_key 'n'`); `test_slots_question_skips_hash` (`"yn#q\033"` → 3 used, none `#` or `\033`); `test_slots_question_too_many` (`"abcdefghi"` → −1); `test_slots_menu_limit` (n = 8 → 0, all used; n = 9 → −1).
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: radial slices and chord labels (after GnollHack)`.

### Task 7: Dispatch

Ports Polypiled `input-commands.ts` `executeExtendedCommand` (bound key, else `#` + name + Enter), its `run_modifier`, Amphitere `synthDiagonals` and `pseudoToNhDir`, and GnollHack's getpos full-push jump.

**Files:** Create `pad_dispatch.h`, `pad_dispatch.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces — Consumes:** Tasks 1, 3, 4. **Produces:**
- Directions are 0–7 = N, NE, E, SE, S, SW, W, NW; keys `k u l n j b h y`, or with `number_pad` `8 9 6 3 2 1 4 7`.
- `typedef int (*ps5_pad_resolve_fn)(const char *ecname, char *key);` → 1 and the bound key, or 0.
- `enum ps5_pad_menu_op { PS5_PAD_MENU_NONE, PS5_PAD_MENU_FOCUS_UP, PS5_PAD_MENU_FOCUS_DOWN, PS5_PAD_MENU_PAGE_PREV, PS5_PAD_MENU_PAGE_NEXT, PS5_PAD_MENU_SECTION_PREV, PS5_PAD_MENU_SECTION_NEXT, PS5_PAD_MENU_FIRST, PS5_PAD_MENU_LAST, PS5_PAD_MENU_SELECT, PS5_PAD_MENU_TOGGLE, PS5_PAD_MENU_COUNT, PS5_PAD_MENU_OK, PS5_PAD_MENU_ALL_NONE };`
- `struct ps5_pad_out { char keys[48]; int nkeys; enum ps5_pad_menu_op menu_op; int open_pages; int here_trim; };`
- `int ps5_pad_dispatch_dir(unsigned held_dpad);` — held UP/DOWN/LEFT/RIGHT bitmask → direction; two adjacent → diagonal; opposite or none → −1.
- `void ps5_pad_dispatch(const struct ps5_pad_action *a, enum ps5_pad_context ctx, int move_dir, int full_push, int run_held, int aim_dir, ps5_pad_resolve_fn resolve, int number_pad, struct ps5_pad_out *out);`
  - `cmd:X` → resolved key, else `"#X\n"`. `key:` → its bytes.
  - `pad:move` → key for `move_dir`; in POSITION with `full_push`, the capital letter (getpos moves 8); on the map with `run_held`, preceded by the resolved `run` key.
  - `pad:here` → `here_trim = 1` + the `herecmdmenu` command; with `aim_dir ≥ 0` → the `therecmdmenu` command + that direction key, `here_trim = 0`.
  - `pad:pages` → `open_pages = 1`; `pad:run` → nothing; menu/text `pad:*` → `menu_op`.
- [ ] **Step 1: Failing tests** (stub resolver: eat→'e', run→'G', fire→'f'; herecmdmenu, therecmdmenu → 0): `test_dispatch_cmd_resolved` (`"e"`); `test_dispatch_cmd_unresolved` (`pad:here` → `"#herecmdmenu\n"`, `here_trim 1`); `test_dispatch_there_with_aim` (aim 2 → `"#therecmdmenu\nl"`, `here_trim 0`); `test_dispatch_move_run` (dir 6, run → `"Gh"`; number_pad → `"G4"`); `test_dispatch_getpos_jump` (POSITION, dir 0, full → `"K"`; not full → `"k"`); `test_dispatch_diagonal` (UP|RIGHT → 1; UP|DOWN → −1; LEFT → 6); `test_dispatch_menu_l1_section` (menu_one L1 row → `SECTION_PREV`, no keys).
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: dispatch (after Polypiled, Amphitere)`.

### Task 8: Wire in; delete the old controller code; curses and cmd.c hooks

One task because the old mapping and the new hooks must swap at once: with only half done, every button means two things.

**Files:**
- Create: `sys/ps5/pad/pad.h`, `sys/ps5/pad/pad.c`.
- Modify: `sys/ps5/ps5main.c` — delete the native build's `button_map`, `stick_keys`, `is_movement`, `cancel_repeat`/`start_repeat`/`stop_repeat`/`repeat_due`, `stick_direction`, `input_filter`'s joystick handling, and every `ps5_curses_context` use; keep the presenter, `push_key`, the wraps (calling `ps5_pad_poll`). `sys/ps5/Makefile.native` — `$(OUT)/pad/%.o` rules (`pad.c` with `-DPS5_CONTROLLER $(NHINC)`), `pad_default_bindings.h` generation. `sys/ps5/package-native.sh` — copy `pad/padbindings.txt` to the app root. `sys/ps5/nethackrc` — `OPTIONS=!extmenu`, remove `BIND=^Q:herecmdmenu`.
- Modify upstream, deleting every existing `PS5_CONTROLLER` controller block: `win/curses/cursmisc.c` (`ps5_pad_key`, `ps5_curses_context`, the call in `curses_convert_keys`), `win/curses/cursdial.c` (`ps5_page_item`, `ps5_draw_cursor`, `ps5_step_cursor`, `ps5_menu_key`, `ps5_show_count`, `ps5_select_counted`, `ps5_keyboard_dialog`, `ps5_keys`, `ps5_end_menu`, `ps5_offers_list`, `ps5_buttons_fit`, `ps5_button_label`, `ps5_button_dialog`, `ps5_count`, `ps5_curses_dialog`), `win/curses/cursdial.h` (`PS5_DIALOG_*`, `PS5_CONTEXT_*`), `win/curses/cursmesg.c` (`ps5_curses_dialog` use). Keep the non-controller fixes: the idle-checkpoint guard, `curses_read_poskey`, the `ret > 255` guard.
- Add fresh hooks (all inside `#ifdef PS5_CONTROLLER`): `cursdial.c`, `cursmesg.c`, `src/cmd.c`.

**Interfaces — Consumes:** Tasks 1–7. **Produces (`pad.h`):**
- `void ps5_pad_init(void);` — parse `/app0/padbindings.txt`; on error log `pad: <err>, using built-in bindings` and parse `ps5_pad_default_bindings`.
- `int ps5_pad_handle_event(const SDL_Event *e);` — consumes all joystick events: SDL button → `ps5_pad_button` (Create and the hat dropped); left stick through `ps5_pad_stick_update` (walks only when no layer is held and no radial is open; otherwise sets the radial aim); right stick through `ps5_pad_rstick_dir`.
- `void ps5_pad_poll(uint32_t now_ms);` — `ps5_pad_stick_poll`, `ps5_pad_chord_poll`, radial timing.
- `void ps5_pad_reset(void);` — on `SDL_JOYDEVICEREMOVED`: chord, stick and radial state cleared.
- `int ps5_pad_overlay_dirty(void);`
- Context change (current ≠ last): `ps5_pad_chord_latch`, `ps5_pad_chord_set_layers(ctx == MAP)`, debug builds log `pad: context <name>`.
- Radial modes (spec "Radials"): held (layer; context radial opened with ✕ held; direction radial opened with R2 held) fire the aimed slice on release of that button, nothing when centred (context/direction radial: send `\e`); clicked (question, pages, context radial after ✕ was released) send the aimed slice on ✕ — the question's `default_key` when centred — and `\e`/close on ○; a question's △ and □ answer y and n directly. Pages: L1/R1 change page; an aimed ✕ dispatches the slice's `map` binding.
- Menu ops reach curses through a FIFO in `pad.c`: `enum ps5_pad_menu_op ps5_pad_menu_op_take(void);` and one wake key, `PS5_PAD_WAKE_KEY` (`KEY_F(1)`, pushed as `SDLK_F1`), pushed once per queued op. No other function key carries meaning.
- Upstream hooks:
  - `void ps5_pad_hook_push(enum ps5_pad_context c);`, `void ps5_pad_hook_pop(enum ps5_pad_context c);`
  - `int ps5_pad_hook_question(const char *prompt, const char *choices, char def);` → 1 shown as radial (QUESTION), 0 not (PROMPT).
  - `int ps5_pad_hook_menu(const char *const *labels, const char *selectors, int n);` → 1 shown as the context radial; only when `ps5_pad_context_radial_next` is set (cleared here).
  - Globals: `int ps5_pad_here_trim;`, `int ps5_pad_context_radial_next;`.
- Curses hooks: `curses_character_input_dialog` → `ps5_pad_hook_question`; `menu_get_selections` → push MENU_ONE / MENU_ANY / TEXT, offer PICK_ONE menus to `ps5_pad_hook_menu`, and on `PS5_PAD_WAKE_KEY` apply `ps5_pad_menu_op_take()` with a new focus implementation following GnollHack's menu rules (focus row drawn reversed; count mode on `MENU_COUNT`: ↑↓ change, SELECT sets, `\e` cancels); `curses_block` push/pop MORE; getline push GETLINE and call `ps5_text_input` at once (cancel or unavailable → the prompt is cancelled with `pline("No keyboard available.")` when unavailable).
- `src/cmd.c`: `there_cmd_menu_self` skips inventory/drop and the always-present entries (rest, search, look here, pray, engrave, attributes, memories, spells) when `ps5_pad_here_trim`; `there_cmd_menu` reads and clears it on entry and sets `ps5_pad_context_radial_next = 1` before `select_menu`.

- [ ] **Step 1:** `make -C sys/ps5/pad test` → PASS.
- [ ] **Step 2:** Implement `pad.c`, the deletions and the hooks.
- [ ] **Step 3:** Deletion check: `git diff origin/NetHack-5.0 -- win/curses | grep -c 'ps5_curses_dialog\|ps5_menu_key\|ps5_button_dialog\|ps5_keyboard_dialog\|ps5_pad_key'` → `0`; `grep -n "button_map\|stick_keys\|repeat_due" sys/ps5/ps5main.c` → only the ELF payload's `#else` branch.
- [ ] **Step 4:** Upstream check: every `+` line of `git diff origin/NetHack-5.0 -- win/curses src/cmd.c` is inside a `PS5_CONTROLLER` block (or is one of the three kept fixes).
- [ ] **Step 5:** Build → `build-ps5/app/dist/PPSA92042.zip`, no warnings in `pad/*.c`.
- [ ] **Step 6: Console check** (ps5-console skill, `EXTRA=-DPS5_SCREENSHOT`), each with a `pad: context` log line and a screenshot as evidence: walking with d-pad and stick (one step per tap; diagonal by two d-pad buttons); L1+□ opens the eat list; ✕ on a staircase takes it in one press; ✕ on bare floor does nothing; a 30-item inventory pages with d-pad ←→, jumps ends with L2/R2; holding ✕ 0.5 s on a stack opens its count; `>>` ✕ continues and the d-pad does nothing; R2 held, aimed, released fires that way; controller switched off mid-walk stops walking.
- [ ] **Step 7:** Commit `PS5 pad: wire in, remove the old controller code`.

### Task 9: Radials and hint strip in an overlay

Ports GnollHack's hint strip (shows the held layer, held modifier badge in gold) and radial badges (PlayStation shapes drawn, not letters).

**Files:** Create `sys/ps5/pad/pad_draw.c` (declared in `pad.h`); modify `sys/ps5/ps5main.c` (second persistently mapped RGBA overlay buffer, composited with alpha by the presenting shader; delete `hint_sets`, the per-context hint tables, `draw_hints`, `hint_context`; `present()` redraws the overlay when `ps5_pad_overlay_dirty()`).

**Interfaces — Produces:** `void ps5_pad_draw_overlay(SDL_Surface *overlay, const SDL_Surface *font);` — clears to transparent; hint strip at the bottom from the current context's rows (layer rows while a layer is held, its badge in gold), in file order; the active radial centred: 8 slices at their directions, each with a drawn badge (circle, cross, square, triangle, d-pad arrow), label and chord line; the aimed slice highlighted; title in the hub. Under a clicked radial the strip says "Circle Close"; under a held one "Release to choose, centre to cancel".

- [ ] **Step 1:** `make -C sys/ps5/pad test` → PASS.
- [ ] **Step 2:** Implement.
- [ ] **Step 3:** Build → zip.
- [ ] **Step 4: Console check:** L1 held 300 ms → screenshot shows the Items radial with "Eat" and "L1+Square" on the west slice; L1+□ within 100 ms opens the eat list with no radial frame between; L1 held, stick left, L1 released → eat list; L1 released centred → nothing, hero still; "Really attack?" → △ answers yes; `perf: key done` for a d-pad step within 10% of `fe2c005f7`'s; `verify:` 0 differing pixels with no radial shown.
- [ ] **Step 5:** Commit `PS5 pad: radials and hint strip (after GnollHack)`.

### Task 10: Scripted chords, payload Create removal, README

**Files:** Modify `sys/ps5/ps5main.c` (`remote_keys`, payload `button_map`), `sys/ps5/README.md`.

**Interfaces — Consumes:** `ps5_pad_handle_event`. **Produces:** script syntax for `/data/nethack-input.txt`: `^X ^O ^S ^T ^P` cross, options, square, triangle, touchpad; `^U ^D ^L ^R` d-pad; `^1`–`^6` L1 R1 L2 R2 L3 R3 (press + release); `^{<code>` hold, `^}<code>` release (`^{1^S^}1` = L1+□); `^C` removed. Scripted input becomes synthetic SDL joystick events through `ps5_pad_handle_event`, the same path as the pad.

- [ ] **Step 1:** Implement; delete the payload's `[B_SHARE]` row.
- [ ] **Step 2:** `grep -n "B_SHARE\]\|{ 'C', SDLK" sys/ps5/ps5main.c` → no hits.
- [ ] **Step 3:** README: controls section rewritten from `padbindings.txt` (layers, ✕, radials, menus, getpos), crediting Polypiled, GnollHack and Amphitere; `pad/padbindings.txt` replaces "edit `button_map`"; porting notes for `sys/ps5/pad/` and `make -C sys/ps5/pad test`.
- [ ] **Step 4:** Build → zip; console: `^{1^S^}1` reaches the eat list.
- [ ] **Step 5:** Commit `PS5 pad: scripted chords, README`.
