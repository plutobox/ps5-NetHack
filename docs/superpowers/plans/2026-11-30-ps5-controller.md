# PS5 Controller Rework Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the native title's homemade DualSense layer with a bindings-driven module under `sys/ps5/pad/` whose L1/R1 layer radials label every slice with the chord that fires it.

**Architecture:** Pure C logic (bindings parser, chord tracker, context stack, slot layout, dispatch) is host-built and host-tested. A game-linked glue file (`pad.c`) owns the one global `struct ps5_pad`, reads SDL joystick events, turns bindings into keys pushed to PDCurses, and draws radials and the hint bar into an overlay the presenter composites. `win/curses` keeps only thin hooks; `src/cmd.c` gains a pad-only trim of `#herecmdmenu`.

**Tech Stack:** C99, SDL2 (ps5-opengl), PDCursesMod SDL2 backend, NetHack 5.0 curses interface, OpenGL 4.6 presenter in `sys/ps5/ps5main.c`; host tests with the system `cc`.

**Spec:** `docs/superpowers/specs/2026-11-30-ps5-controller-design.md`

## Global Constraints

- The Create button (SDL joystick button 5, `B_SHARE`) is never read, bound, hinted, scripted or used as a fallback; `create` in the bindings file is a load error.
- No virtual/pointer cursor. NetHack's getpos stays, with every current binding.
- Upstream files (`win/curses/*`, `src/cmd.c`) change only inside `#ifdef PS5_CONTROLLER`, as little as possible.
- Names: `ps5_pad_<subsystem>_<verb>[_<object>]`; constants `PS5_PAD_*`.
- Timings as named constants in `pad_types.h`: `PS5_PAD_RADIAL_DELAY_MS 250`, `PS5_PAD_REPEAT_DELAY_MS 350`, `PS5_PAD_REPEAT_RATE_MS 110`, `PS5_PAD_STICK_DEADZONE 16000`.
- No `exit()`, `abort()` or bare `assert()` in title code; bad data is logged (`printf("pad: ...")`) and refused.
- Input lag must not regress from `fe2c005f7`: radials and hints are drawn only while the game waits for input; the pad is still read every 4 ms during `PDC_napms`.
- Commands are named by NetHack extended-command name and resolved at run time (`cmd_from_func`), never by hard-coded letters.
- Host test command, used by every task: `make -C sys/ps5/pad test` → last line `verdict=PASS cases=<n>`.
- Console build: `cd sys/ps5 && make -f Makefile.native && bash package-native.sh --build`.

## Review Focus

1. **A layer tapped and released alone, or released with the stick centred** (L1 down/up, no other press, before or after 250 ms) must fire nothing on the map; one released after a shortcut press (L1+□ then let go with the stick pushed) must not fire a second action; in menus the same tap must still page. → Task 3, `test_chord_layer_tap_fires_nothing`, `test_chord_release_after_shortcut`; Task 6, `test_dispatch_menu_l1_pages`.
2. **A held button carried across a screen change** (✕ held while `>>` closes, stick held as a menu opens) must not repeat or fire in the new screen until released. → Task 3, `test_chord_latch_swallows_until_release`.
3. **Controller switched off mid-hold** (L1 or the stick held) must leave nothing held: no endless walking, no stuck layer. → Task 3, `test_chord_reset_clears_layer`; Task 7, console check step.
4. **A broken or missing bindings file** must leave the built-in table in force whole, never half of a broken file. → Task 1, `test_bindings_parse_error_leaves_table_empty`; Task 2, `test_bindings_fallback_is_valid`.
5. **A menu or question at the radial limit** (a context menu of exactly 8 vs 9 entries; a question with Escape or `#` among its choices) must radial at 8, list at 9, and never put `#` or Escape on a slice. → Task 5, `test_slots_menu_limit`, `test_slots_question_skips_hash`.

---

## File Structure

```
sys/ps5/pad/
  pad_types.h        enums, struct ps5_pad_binding, constants        (Task 1)
  pad_bindings.[ch]  parse/find bindings                             (Task 1)
  padbindings.txt    default table; also compiled in                 (Task 2)
  pad_chord.[ch]     layers, chords, repeat, rearm latches           (Task 3)
  pad_context.[ch]   context stack + resolution                      (Task 4)
  pad_slots.[ch]     radial slot layout, chord labels, question/menu slots (Task 5)
  pad_dispatch.[ch]  binding -> key string                           (Task 6)
  pad.[ch]           game glue: global state, SDL events, hooks      (Task 7, 8)
  pad_draw.c         radial + hint bar into the overlay surface      (Task 9)
  test/pad_test.c    one host test binary, CHECK macro, case list    (Task 1+)
  test/known_cmds.sh extracts extended-command names from src/cmd.c  (Task 2)
  Makefile           `test` target (host cc)                         (Task 1)
sys/ps5/ps5main.c    loses button tables, input_filter, repeat, hint tables; calls ps5_pad_* (Task 7, 9)
sys/ps5/Makefile.native  compiles pad/*.c, embeds padbindings.txt   (Task 7)
sys/ps5/package-native.sh copies padbindings.txt to /app0           (Task 7)
sys/ps5/nethackrc    `!extmenu`; drop `BIND=^Q:herecmdmenu`         (Task 7)
win/curses/cursmisc.c  remove ps5_pad_key / ps5_curses_context      (Task 7)
win/curses/cursdial.[ch] hooks; remove button dialog                (Task 8)
win/curses/cursmesg.c  `>>` hook                                    (Task 8)
src/cmd.c            pad trim of there_cmd_menu_self + radial marker (Task 8)
sys/ps5/README.md    controls table and porting notes               (Task 10)
```

---

### Task 1: Types, bindings parser, host test harness

**Files:**
- Create: `sys/ps5/pad/pad_types.h`, `sys/ps5/pad/pad_bindings.h`, `sys/ps5/pad/pad_bindings.c`, `sys/ps5/pad/test/pad_test.c`, `sys/ps5/pad/Makefile`

**Interfaces:**
- Produces:
  - `enum ps5_pad_button { PS5_PAD_CROSS, PS5_PAD_CIRCLE, PS5_PAD_SQUARE, PS5_PAD_TRIANGLE, PS5_PAD_UP, PS5_PAD_DOWN, PS5_PAD_LEFT, PS5_PAD_RIGHT, PS5_PAD_L1, PS5_PAD_R1, PS5_PAD_L2, PS5_PAD_R2, PS5_PAD_L3, PS5_PAD_R3, PS5_PAD_TOUCHPAD, PS5_PAD_OPTIONS, PS5_PAD_BUTTON_COUNT };` — no Create member. The first eight are the radial slots, in that order.
  - `enum ps5_pad_layer { PS5_PAD_LAYER_NONE, PS5_PAD_LAYER_L1, PS5_PAD_LAYER_R1 };`
  - `enum ps5_pad_context { PS5_PAD_CTX_MAP, PS5_PAD_CTX_PAGES, PS5_PAD_CTX_CONTEXT_MENU, PS5_PAD_CTX_MENU_ONE, PS5_PAD_CTX_MENU_ANY, PS5_PAD_CTX_TEXT, PS5_PAD_CTX_QUESTION, PS5_PAD_CTX_PROMPT, PS5_PAD_CTX_DIRECTION, PS5_PAD_CTX_POSITION, PS5_PAD_CTX_MORE, PS5_PAD_CTX_GETLINE, PS5_PAD_CTX_COUNT };` (`PROMPT` = single-key prompts not shown as a question radial.)
  - `enum ps5_pad_action_kind { PS5_PAD_ACT_CMD, PS5_PAD_ACT_KEY, PS5_PAD_ACT_PAD };`
  - `struct ps5_pad_binding { enum ps5_pad_context context; enum ps5_pad_layer layer; enum ps5_pad_button button; enum ps5_pad_action_kind kind; char arg[32]; char label[24]; char group[16]; int page; };` (`page` ≥ 0 only for `pages` rows: the page index in file order of first appearance of `group`; −1 otherwise.)
  - `struct ps5_pad_bindings { struct ps5_pad_binding rows[PS5_PAD_MAX_BINDINGS]; int count; };` with `PS5_PAD_MAX_BINDINGS 256`.
  - `int ps5_pad_bindings_parse(struct ps5_pad_bindings *out, const char *text, char *err, size_t errsize);` → 0, or −1 with `err` = `"line <n>: <reason>"` and `out->count == 0`.
  - `const struct ps5_pad_binding *ps5_pad_bindings_find(const struct ps5_pad_bindings *b, enum ps5_pad_context c, enum ps5_pad_layer l, enum ps5_pad_button btn);` → row or NULL.
  - Name tables used by parser and labels: `const char *ps5_pad_button_name(enum ps5_pad_button)` (file names: `cross circle square triangle up down left right l1 r1 l2 r2 l3 r3 touchpad options`), `const char *ps5_pad_context_name(enum ps5_pad_context)` (`map pages context menu_one menu_any text question prompt direction position more getline`).

File format (from the spec): `context layer button action "label" group`; `#` starts a comment; layer `-`, `L1`, `R1`; action `cmd:<name>`, `key:<keys>` (`\n`, `\e`, `^X` escapes), `pad:<name>`; group `-` allowed.

- [ ] **Step 1: Write failing tests** in `test/pad_test.c` (runner prints `PASS <name>`/`FAIL <name>: <why>` per case, then `verdict=PASS|FAIL cases=<n>`):
  - `test_bindings_parse_basic`: text `map L1 square cmd:eat "Eat" items\n` → count 1, row `{MAP, L1, SQUARE, CMD, "eat", "Eat", "items", -1}`; `find(MAP,L1,SQUARE)` returns it, `find(MAP,NONE,SQUARE)` NULL.
  - `test_bindings_key_escapes`: `menu - triangle key:\n "Done" -` → arg is the 1-byte string `"\n"`; `key:\e` → `"\033"`; `key:^A` → `"\001"`.
  - `test_bindings_rejects_create`: a row with button `create` → −1, err starts `"line 1: "` and contains `create`.
  - `test_bindings_rejects_duplicate`: two rows `map - cross ...` → −1, err `"line 2: ..."`.
  - `test_bindings_rejects_unknown` : unknown context, layer, button, action prefix, each → −1 with its line number.
  - `test_bindings_parse_error_leaves_table_empty`: 3 good rows then a bad one → −1 and `out->count == 0`.
  - `test_bindings_pages_numbered`: `pages` rows with groups `items, items, fight, items` → pages 0,0,1,0.
- [ ] **Step 2:** Write `sys/ps5/pad/Makefile` with target `test`: `cc -std=c99 -Wall -Wextra -Werror -I. -o test/pad_test test/pad_test.c pad_bindings.c` (later tasks append their `.c`), then run `./test/pad_test`. Run `make -C sys/ps5/pad test` → FAIL (undefined symbols / failures).
- [ ] **Step 3:** Implement `pad_types.h`, `pad_bindings.h/.c` with the interfaces above; header comment states the format, what is rejected and why (Create kept for captures by the console).
- [ ] **Step 4:** `make -C sys/ps5/pad test` → `verdict=PASS cases=7`.
- [ ] **Step 5:** Commit `PS5 pad: bindings types and parser with host tests`.

### Task 2: Default bindings table and its checks

**Files:**
- Create: `sys/ps5/pad/padbindings.txt`, `sys/ps5/pad/test/known_cmds.sh`
- Modify: `sys/ps5/pad/Makefile`, `sys/ps5/pad/test/pad_test.c`

**Interfaces:**
- Consumes: Task 1 parser.
- Produces: `padbindings.txt` (the data); Makefile rule `pad_default_bindings.h` = the file as a C string `static const char ps5_pad_default_bindings[]` (generated with `xxd -i` or `od`/sed; plus a NUL), used by tests now and the title in Task 7.

Contents, all from the spec ("Default bindings", "Other contexts"; pages groups Items, Fight & Magic, Interaction, Movement, Information, System):
- `map -`: cross `pad:here` "Act here"; square `cmd:pickup`; circle `cmd:search`; triangle `cmd:inventory`; up/down/left/right `pad:move`; l2 `pad:run` "Run"; r2 `cmd:fire`; l3 `cmd:glance` "Look at"; r3 `cmd:repeat`; touchpad `cmd:prevmsg` "Messages"; options `pad:pages` "Commands".
- `map L1` (group items): cross apply, square eat, circle quaff, triangle read, up wear, down takeoff, left wield, right droptype ("Drop several").
- `map R1` (group fight): cross throw, square zap, circle cast, triangle pray, up kick, down fight, left swap, right engrave.
- `menu_one`/`menu_any`: up/down `pad:menu_up|menu_down`, l1/r1 `pad:page_prev|page_next`, cross `pad:select` (menu_one) / `pad:toggle` (menu_any), triangle `pad:done`, circle `key:\e`, l2/r2 `pad:count_less|count_more`.
- `context`, `question`: circle `key:\e` only (slots are dynamic, Task 5).
- `text`: up/down/l1/r1 paging as menus, cross and circle `key:\e`.
- `more`: cross `key:\n` "Continue", circle `key:\e` "Skip messages".
- `prompt`: cross `key:\n`, square `key:*` "Everything", triangle `key:?` "List", circle `key:\e`.
- `direction`: up/down/left/right `pad:move`, cross `key:.` "Here", l1 `key:<` "Up", r1 `key:>` "Down", circle `key:\e`.
- `position`: up/down/left/right `pad:move`, cross `key:.`, square `key:,`, touchpad `key::`, l3 `key:;`, r3 `key:?`, l1 `key:A`, r1 `key:a`, l2 `key:M`, r2 `key:m`, triangle `key:@`, circle `key:\e`.
- `pages` rows (slots in order cross, square, circle, triangle, up, down, left, right; all names verified in `extcmdlist`):
  - `items`: apply eat quaff read wear takeoff wield droptype
  - `items2`: puton remove quiver adjust dip rub invoke tip
  - `fight`: throw zap cast pray kick fight swap engrave
  - `fight2`: fire enhance turn monster
  - `interact`: open close loot chat force untrap sit offer
  - `move`: travel up down ride jump wait
  - `info`: look terrain overview attributes known showspells seeall prevmsg
  - `system`: save options help annotate
  - `#quit` is deliberately absent (one press from ending a game).

- [ ] **Step 1: Failing tests:**
  - `test_bindings_fallback_is_valid`: parse `ps5_pad_default_bindings` → 0.
  - `test_bindings_no_create_anywhere`: the default text contains no `create` token (case-insensitive).
  - `test_bindings_cmds_exist`: every `cmd:` arg appears in `test/known_cmds.txt` (generated by `known_cmds.sh` from the quoted names in `extcmdlist` in `src/cmd.c`).
  - `test_bindings_layers_full`: `map L1` and `map R1` each bind exactly the 8 slot buttons.
  - `test_bindings_pages_max8`: no page has more than 8 rows, none binds a non-slot button.
- [ ] **Step 2:** `make -C sys/ps5/pad test` → FAIL.
- [ ] **Step 3:** Write `padbindings.txt`, `known_cmds.sh` (`sed -n` over `src/cmd.c` for `{ '...', "name",` lines → one name per line), Makefile rules for `pad_default_bindings.h` and `test/known_cmds.txt`.
- [ ] **Step 4:** `make -C sys/ps5/pad test` → `verdict=PASS`.
- [ ] **Step 5:** Commit `PS5 pad: default bindings table`.

### Task 3: Chord tracker (layers, repeat, rearm latches)

**Files:** Create `sys/ps5/pad/pad_chord.h`, `pad_chord.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces:**
- Consumes: `pad_types.h`.
- Produces:
  - `struct ps5_pad_chord { unsigned held; unsigned latched; enum ps5_pad_layer layer; uint32_t layer_since; int layer_used; enum ps5_pad_button repeat_button; uint32_t repeat_next; int layers_enabled; };` (bitmasks indexed by `ps5_pad_button`).
  - `struct ps5_pad_fire { int fired; enum ps5_pad_layer layer; enum ps5_pad_button button; int repeat; };`
  - `void ps5_pad_chord_reset(struct ps5_pad_chord *c);`
  - `void ps5_pad_chord_set_layers(struct ps5_pad_chord *c, int enabled);` — layers only on the map; elsewhere L1/R1 are plain buttons.
  - `struct ps5_pad_fire ps5_pad_chord_press(struct ps5_pad_chord *c, enum ps5_pad_button b, uint32_t now_ms, int repeats);` (`repeats`: caller says whether this binding repeats when held — moves, menu up/down, count.)
  - `struct ps5_pad_fire ps5_pad_chord_release(struct ps5_pad_chord *c, enum ps5_pad_button b, int aim_dir);` — `aim_dir` is the left stick's direction (0–7 = N, NE, E, SE, S, SW, W, NW; −1 centred). Releasing the held layer with `aim_dir ≥ 0` and `!layer_used` fires `{layer, ps5_pad_dir_button(aim_dir)}`; otherwise nothing.
  - `enum ps5_pad_button ps5_pad_dir_button(int dir);` — the slice↔button map from the spec: N→TRIANGLE, NE→RIGHT, E→CIRCLE, SE→DOWN, S→CROSS, SW→LEFT, W→SQUARE, NW→UP. `int ps5_pad_button_dir(enum ps5_pad_button)` is its inverse (−1 for non-slot buttons).
  - `struct ps5_pad_fire ps5_pad_chord_poll(struct ps5_pad_chord *c, uint32_t now_ms);` — a due repeat, if any.
  - `enum ps5_pad_layer ps5_pad_chord_radial(const struct ps5_pad_chord *c, uint32_t now_ms);` — layer whose radial should show: held ≥ `PS5_PAD_RADIAL_DELAY_MS`, else NONE.
  - `void ps5_pad_chord_latch(struct ps5_pad_chord *c);` — every held button becomes latched (no repeat; its next release swallowed; not fired again until pressed anew).
  - `int ps5_pad_chord_is_held(const struct ps5_pad_chord *c, enum ps5_pad_button b);` (for `pad:run` on L2).

Rules (Amphitere `ChordTracker` + Polypiled latches): with layers enabled, pressing L1 or R1 fires nothing and sets `layer`; a slot button pressed while a layer is held fires `{layer, button}` and marks `layer_used`; releasing the layer clears it and fires only as `ps5_pad_chord_release` says (aimed, unused). Pressing the other shoulder while one is held is ignored. Without layers, L1/R1 fire like any button.

- [ ] **Step 1: Failing tests:**
  - `test_chord_plain_press_fires`: press SQUARE at t=0 → `{1, NONE, SQUARE, 0}`.
  - `test_chord_layer_then_button`: press L1 (no fire), press SQUARE → `{1, L1, SQUARE}`.
  - `test_chord_layer_tap_fires_nothing`: press/release L1 (aim −1) at t=0/100, and at t=0/600 → nothing fired, `layer == NONE`.
  - `test_chord_release_aimed`: press L1, release L1 with aim 6 (W) → `{1, L1, SQUARE}`; with aim 0 (N) → `{1, L1, TRIANGLE}`.
  - `test_chord_release_after_shortcut`: press L1, press/release SQUARE (fires once), release L1 with aim 2 → nothing.
  - `test_chord_dir_button_roundtrip`: for dir 0–7, `ps5_pad_button_dir(ps5_pad_dir_button(dir)) == dir`; `ps5_pad_button_dir(L2) == -1`.
  - `test_chord_radial_delay`: L1 held from t=0 → `radial(249) == NONE`, `radial(250) == L1`; after SQUARE pressed at 100, `radial(300)` still L1 (radial stays while layer held).
  - `test_chord_layers_disabled`: `set_layers(0)`, press L1 → fires `{NONE, L1}`.
  - `test_chord_repeat`: press UP with repeats=1 at 0 → fired; `poll(349)` none; `poll(350)` repeat; `poll(459)` none; `poll(460)` repeat; release → `poll(1000)` none.
  - `test_chord_latch_swallows_until_release`: press CROSS (repeats=1), `latch()`, `poll(1000)` none; release; press CROSS → fires.
  - `test_chord_reset_clears_layer`: hold L1 and UP, `reset()` → `layer == NONE`, `poll(1000)` none, `is_held(L2)` 0.
- [ ] **Step 2:** run → FAIL. **Step 3:** implement. **Step 4:** run → PASS.
- [ ] **Step 5:** Commit `PS5 pad: chord tracker`.

### Task 4: Context stack

**Files:** Create `pad_context.h`, `pad_context.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces:**
- Produces:
  - `enum ps5_pad_input { PS5_PAD_IN_COMMAND, PS5_PAD_IN_GETPOS, PS5_PAD_IN_GETDIR, PS5_PAD_IN_OTHER };` (the glue maps `program_state.input_state`: `commandInp`, `getposInp`, `getdirInp`, else OTHER).
  - `struct ps5_pad_context_stack { enum ps5_pad_context items[16]; int depth; };`
  - `void ps5_pad_context_push(struct ps5_pad_context_stack *s, enum ps5_pad_context c);` (full stack: log and drop.)
  - `void ps5_pad_context_pop(struct ps5_pad_context_stack *s, enum ps5_pad_context expected);` (top ≠ expected: remove the topmost `expected` if present, log the mismatch; absent: log, no-op.)
  - `enum ps5_pad_context ps5_pad_context_current(const struct ps5_pad_context_stack *s, enum ps5_pad_input in);` → top if depth > 0; else COMMAND→MAP, GETPOS→POSITION, GETDIR→DIRECTION, OTHER→PROMPT.
- [ ] **Step 1: Failing tests:** `test_context_from_input` (four mappings), `test_context_stack_top_wins` (push MENU_ONE over COMMAND → MENU_ONE; push QUESTION → QUESTION; pop QUESTION → MENU_ONE), `test_context_pop_mismatch` (push MENU_ONE, MORE; pop MENU_ONE → depth 1, top MORE), `test_context_overflow` (17 pushes → depth 16, no crash).
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: context stack`.

### Task 5: Radial slots and labels

**Files:** Create `pad_slots.h`, `pad_slots.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces:**
- Consumes: Tasks 1, 2.
- Produces:
  - `#define PS5_PAD_SLOTS 8` — slot i is button i (CROSS…RIGHT).
  - `struct ps5_pad_slot { int used; char label[24]; char chord[16]; char key; };` (`key` for dynamic slots: the character to send; 0 for binding slots.)
  - `struct ps5_pad_radial { char title[24]; struct ps5_pad_slot slots[PS5_PAD_SLOTS]; };`
  - `void ps5_pad_slots_layer(const struct ps5_pad_bindings *b, enum ps5_pad_layer l, struct ps5_pad_radial *out);` — title "Items"/"Fight & Magic" from the rows' group; chord `"L1+□"`-style.
  - `int ps5_pad_slots_page(const struct ps5_pad_bindings *b, int page, struct ps5_pad_radial *out);` → 0, or −1 if no such page. Chord = the `map` row with the same `cmd:` arg (`"R1+○"`, or `"□"` for an unlayered one), else `"pages only"`.
  - `int ps5_pad_slots_question(const char *choices, struct ps5_pad_radial *out);` → 0, or −1 if more than 8 usable choices. Placement: `y`→CROSS, `n`→CIRCLE, `q`→TRIANGLE, others in order to SQUARE, UP, RIGHT, DOWN, LEFT. Skipped: `\033`, and `#` with its count meaning. Label = the choice letter's word for y/n/q/a ("Yes", "No", "Quit", "All"), else the letter.
  - `int ps5_pad_slots_menu(const char *const *labels, const char *selectors, int n, struct ps5_pad_radial *out);` → 0 for 1 ≤ n ≤ 8, −1 otherwise. Item i goes to slot order CROSS, SQUARE, TRIANGLE, CIRCLE, UP, RIGHT, DOWN, LEFT (south, west, north, east, then the diagonals); `key` = its selector. No slot is cancel (spec: cancelling is never a slice).
  - Slot i is drawn at direction `ps5_pad_button_dir(i)` (Task 3).
  - Chord strings use button words, since the CP437 hint font has no PlayStation shapes (badges are drawn as shapes in Task 9): `const char *ps5_pad_button_word(enum ps5_pad_button)` → `"Cross" "Circle" "Square" "Triangle" "Up" "Down" "Left" "Right" "L1" "R1" "L2" "R2" "L3" "R3" "Touchpad" "Options"`; a chord reads `"L1+Square"`.

- [ ] **Step 1: Failing tests:**
  - `test_slots_layer_l1`: from defaults, L1 radial slot SQUARE = `{used, "Eat", "L1+Square"}`, title `"Items"` (title = the group's display name: `items`→"Items", `fight`→"Fight & Magic", one table in `pad_slots.c`); all 8 used.
  - `test_slots_page_chord_or_pages_only`: the page holding `eat` shows `"L1+Square"`; the page holding `open` shows `"pages only"`; page 99 → −1.
  - `test_slots_question_ynq`: `"ynq"` → CROSS 'y' "Yes", CIRCLE 'n' "No", TRIANGLE 'q' "Quit".
  - `test_slots_question_skips_hash`: `"yn#q\033"` → 3 slots used, none with key `#` or `\033`.
  - `test_slots_question_too_many`: `"abcdefghi"` → −1.
  - `test_slots_menu_limit`: n = 8 → 0 with all 8 slots used; n = 9 → −1.
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: radial slots and chord labels`.

### Task 6: Dispatch (binding → keys)

**Files:** Create `pad_dispatch.h`, `pad_dispatch.c`; modify `Makefile`, `test/pad_test.c`.

**Interfaces:**
- Consumes: Tasks 1, 3, 5.
- Produces:
  - `typedef int (*ps5_pad_resolve_fn)(const char *ecname, char *key);` → 1 and `*key` = the bound key, or 0 if the command has no key.
  - `enum ps5_pad_menu_op { PS5_PAD_MENU_NONE, PS5_PAD_MENU_UP, PS5_PAD_MENU_DOWN, PS5_PAD_MENU_PAGE_PREV, PS5_PAD_MENU_PAGE_NEXT, PS5_PAD_MENU_SELECT, PS5_PAD_MENU_TOGGLE, PS5_PAD_MENU_DONE, PS5_PAD_MENU_COUNT_LESS, PS5_PAD_MENU_COUNT_MORE };`
  - `struct ps5_pad_out { char keys[48]; int nkeys; enum ps5_pad_menu_op menu_op; int open_pages; int here_trim; };`
  - Directions are `int` 0–7 = N, NE, E, SE, S, SW, W, NW; −1 none. Keys: `k u l n j b h y`, or with `number_pad` `8 9 6 3 2 1 4 7`.
  - `int ps5_pad_dispatch_dir(unsigned held_dpad);` — bitmask of held UP/DOWN/LEFT/RIGHT (bits by `ps5_pad_button`) → direction; two adjacent held → the diagonal (Amphitere `synthDiagonals`); opposite or none → −1.
  - `void ps5_pad_dispatch(const struct ps5_pad_binding *b, int move_dir, int run_held, int aim_dir, ps5_pad_resolve_fn resolve, int number_pad, struct ps5_pad_out *out);` (`move_dir`: from `ps5_pad_dispatch_dir` or the left stick.)
    - `cmd:X` → resolved key, or `"#X\n"` when unresolved (works because `nethackrc` sets `!extmenu`, Task 7).
    - `key:` → its bytes.
    - `pad:move` → the key for `move_dir`; with `run_held`, preceded by the resolved `run` key.
    - `pad:here` → `here_trim = 1` and the `herecmdmenu` command; with `aim_dir` (0–7, −1 none) ≥ 0 → `therecmdmenu` command followed by that direction key, `here_trim = 0`.
    - `pad:pages` → `open_pages = 1`; `pad:run` → nothing (L2 is read as held by the caller).
    - menu `pad:*` → `menu_op`.
- [ ] **Step 1: Failing tests** (stub resolver: `eat`→'e', `herecmdmenu`→0, `run`→'G', `therecmdmenu`→0, `fire`→'f'):
  - `test_dispatch_cmd_resolved`: L1+□ row → keys `"e"`.
  - `test_dispatch_cmd_unresolved`: `pad:here` → keys `"#herecmdmenu\n"`, `here_trim == 1`.
  - `test_dispatch_there_with_aim`: `pad:here`, aim 2 (E) → `"#therecmdmenu\nl"`, `here_trim == 0`.
  - `test_dispatch_move_run`: `pad:move`, dir 6 (W), `run_held` → `"Gh"`; with `number_pad` → `"G4"`.
  - `test_dispatch_diagonal`: held UP|RIGHT → 1; UP|DOWN → −1; LEFT alone → 6.
  - `test_dispatch_menu_l1_pages`: menu_one L1 row → `menu_op == PAGE_PREV`, no keys.
- [ ] **Step 2–4:** FAIL → implement → PASS.
- [ ] **Step 5:** Commit `PS5 pad: dispatch`.

### Task 7: Game glue, wired in; old mapping removed

**Files:**
- Create: `sys/ps5/pad/pad.h`, `sys/ps5/pad/pad.c`
- Modify: `sys/ps5/ps5main.c` (remove `B_*` enum use for the native build, `button_map`/`stick_keys` under `PS5_CONTROLLER`, `is_movement`, repeat functions, `input_filter`'s native branch; keep `push_key`, the wraps, the presenter), `sys/ps5/Makefile.native` (add `$(OUT)/pad/%.o` rule with `-DPS5_CONTROLLER -I$(NH)/include -I$(OUT)/gen` for `pad.c`, plain for pure files; generate `pad_default_bindings.h`), `sys/ps5/package-native.sh` (copy `pad/padbindings.txt` to the app root), `sys/ps5/nethackrc` (`OPTIONS=!extmenu`; remove `BIND=^Q:herecmdmenu`), `win/curses/cursmisc.c` (delete `ps5_pad_key`, `ps5_curses_context`, and the call in `curses_convert_keys`; keep the idle-checkpoint guard, `curses_read_poskey`, the `ch > 255` guard).

**Interfaces:**
- Consumes: Tasks 1–6.
- Produces (`pad.h`, used by `ps5main.c` and curses hooks in Task 8):
  - `void ps5_pad_init(void);` — load `/app0/padbindings.txt`; on any error log `pad: <err>, using built-in bindings` and parse `ps5_pad_default_bindings`.
  - `int ps5_pad_handle_event(const SDL_Event *e);` → 1 if consumed (all joystick events). Maps SDL button index → `ps5_pad_button` with Create (5) and the hat dropped. Left stick: 8-way move presses, except while a layer is held or a radial is open, when it only sets the radial aim (`stick_dir`) and walks nothing. Right stick → `aim_dir` for `pad:here` only.
  - Radial modes, in `pad.c`: a **held** radial (layer; or the context radial when it opens with ✕ still held, `ps5_pad_chord_is_held(CROSS)`) fires the aimed slice on release of its button and does nothing on release centred (context radial: sends `\e`); a **clicked** radial (question, pages, context radial opened after ✕ was released) sends the aimed slice on ✕ (nothing if centred) and `\e` / closes on ○. Pages: L1/R1 change page, an aimed ✕ dispatches the slice's binding as if pressed on the map.
  - `void ps5_pad_poll(uint32_t now_ms);` — repeats and radial timing; called from the `SDL_PollEvent` wrapper and each 4 ms nap step.
  - `void ps5_pad_reset(void);` — on `SDL_JOYDEVICEREMOVED`.
  - `int ps5_pad_overlay_dirty(void);` — radial/hint state changed since last draw (Task 9).
  - Globals for upstream hooks (Task 8): `extern int ps5_pad_here_trim;`, `extern int ps5_pad_context_radial_next;`.
  - Resolver: `pad.c` implements `ps5_pad_resolve_fn` with `cmd_from_func(ext_func_tab entry)` looked up by name in `extcmdlist`.
  - On each context change (`ps5_pad_context_current` differs from last): `ps5_pad_chord_latch`, `ps5_pad_chord_set_layers(ctx == MAP)`, and in debug builds `printf("pad: context %s\n", ...)`.
  - Until Task 8, menus receive their ops as the old function keys (`PS5_PAD_MENU_SELECT` → `KEY_F(1)` etc. via `push_key(SDLK_F1…)`) so the existing menu code keeps working; this mapping lives in `pad.c` as one table.
- [ ] **Step 1:** Host tests still pass: `make -C sys/ps5/pad test` → PASS.
- [ ] **Step 2:** Implement `pad.c` and the edits above.
- [ ] **Step 3:** Build: `cd sys/ps5 && make -f Makefile.native && bash package-native.sh --build` → `build-ps5/app/dist/PPSA92042.zip`, no warnings in `pad/*.c` (`-Wall`).
- [ ] **Step 4:** Static check: `grep -n "B_SHARE\|SDLK_F5\|F5" sys/ps5/ps5main.c sys/ps5/pad/*.c` → no native-build hits.
- [ ] **Step 5: Console check** (ps5-console skill; `EXTRA=-DPS5_SCREENSHOT` build): script walks with the d-pad, L1+□ opens the eat list, ○ cancels, ✕ on the up staircase of level 1 asks to leave the dungeon directly (trim not yet in — expect the full menu here until Task 8), switching the controller off mid-walk stops walking. Verdict from `/data/nethack-ps5.log` `pad: context` lines and `nethack-screen.bmp`.
- [ ] **Step 6:** Commit `PS5 pad: wire the pad module into the native title`.

### Task 8: Curses and cmd.c hooks; button dialog removed

**Files:** Modify `win/curses/cursdial.c`, `win/curses/cursdial.h`, `win/curses/cursmesg.c`, `src/cmd.c`, `sys/ps5/pad/pad.c`, `sys/ps5/pad/pad.h`.

**Interfaces:**
- Consumes: Task 7 globals; Task 5 `ps5_pad_slots_question`, `ps5_pad_slots_menu`.
- Produces (declared in `pad.h`, called from curses under `PS5_CONTROLLER`):
  - `void ps5_pad_hook_push(enum ps5_pad_context c);` / `void ps5_pad_hook_pop(enum ps5_pad_context c);`
  - `int ps5_pad_hook_question(const char *prompt, const char *choices);` → 1 if shown as a radial (curses then reads keys as usual; pad sends slot keys), 0 if not (PROMPT context).
  - `int ps5_pad_hook_menu(const char *const *labels, const char *selectors, int n);` → 1 if shown as the context radial; called only when `ps5_pad_context_radial_next` is set, which it clears.
  - `enum ps5_pad_menu_op ps5_pad_hook_menu_op(int key);` → op for a key read in a menu (the pad pushes a private key per op; one table in `pad.c`, replacing Task 7's F-key table).
- Edits:
  - `cursdial.c`: `curses_character_input_dialog` → `ps5_pad_hook_question` (push QUESTION or PROMPT); `menu_get_selections` → push MENU_ONE/MENU_ANY/TEXT, call `ps5_pad_hook_menu` for PICK_ONE, and drive the highlight from `ps5_pad_hook_menu_op` (keep `ps5_page_item`, `ps5_draw_cursor`, `ps5_step_cursor`, count; rewrite `ps5_menu_key` to switch on `enum ps5_pad_menu_op`); getline → push GETLINE around the existing IME/keyboard code. Delete `ps5_button_dialog`, `ps5_buttons_fit`, `ps5_button_label`, `ps5_offers_list`, `ps5_end_menu`'s dialog bookkeeping, `ps5_curses_dialog` and the `PS5_DIALOG_*`/`PS5_CONTEXT_*` defines in `cursdial.h`.
  - `cursmesg.c` `curses_block`: push/pop MORE instead of setting `ps5_curses_dialog`.
  - `src/cmd.c`, `there_cmd_menu_self`: under `#ifdef PS5_CONTROLLER`, when `ps5_pad_here_trim` is set, skip the inventory/drop and always-present entries (rest, search, look here, pray, engrave, attributes, memories, spells); `there_cmd_menu`: clear `ps5_pad_here_trim` on entry after reading it, and set `ps5_pad_context_radial_next = 1` before `select_menu`.
- [ ] **Step 1:** `make -C sys/ps5/pad test` → PASS (unchanged).
- [ ] **Step 2:** Implement the edits. `git diff origin/NetHack-5.0 -- win/curses src/cmd.c | grep '^+' | grep -v PS5_CONTROLLER` reviewed: every added line sits inside a `PS5_CONTROLLER` block.
- [ ] **Step 3:** Build as Task 7 Step 3 → zip produced.
- [ ] **Step 4: Console check:** ✕ on a staircase takes it in one press; ✕ on a square with an item and a fountain shows a context radial of those two only; ✕ on bare floor does nothing; "Really attack?" shows a question radial, stick down + ✕ answers yes and ○ closes it unanswered; holding ✕ on a two-choice square, aiming at a slice and releasing runs it, releasing centred runs nothing; a 30-item inventory menu still pages with L1/R1; `>>` ✕ continues, ○ skips, d-pad does nothing.
- [ ] **Step 5:** Commit `PS5 pad: curses hooks, trimmed context menu`.

### Task 9: Radials and hint bar drawn in an overlay

**Files:** Create `sys/ps5/pad/pad_draw.c` (declared in `pad.h`); modify `sys/ps5/ps5main.c` (presenter: second persistently mapped RGBA overlay buffer composited by the presenting shader over the frame with alpha; remove `hint_sets` and the per-context hint tables; `present()` calls the draw when `ps5_pad_overlay_dirty()`).

**Interfaces:**
- Consumes: Task 5 radial structs, Task 7 state.
- Produces:
  - `void ps5_pad_draw_overlay(SDL_Surface *overlay, const SDL_Surface *font);` — clears to transparent; draws the hint bar (rows of the current context and layer, in file order, labels from the bindings) in the bottom rows as today; draws the active radial (layer radial when `ps5_pad_chord_radial` ≠ NONE, pages, context, question, or direction) centred: 8 slices, slot i at direction `ps5_pad_button_dir(i)` (△ N, ○ E, ✕ S, □ W, d-pad entries on the diagonals), each with a drawn button badge, the label and the chord line; the slice under the current stick aim highlighted; no cancel slice. The hint bar under a clicked radial shows "○ Close"; under a held one, "Release to choose · centre to cancel".
  - Overlay is only redrawn and presented while the game waits (from the existing `refresh_hints` path), never mid-turn.
- [ ] **Step 1:** `make -C sys/ps5/pad test` → PASS.
- [ ] **Step 2:** Implement.
- [ ] **Step 3:** Build → zip.
- [ ] **Step 4: Console check** (`PS5_SCREENSHOT`): holding L1 300 ms, the screenshot shows the Items radial with "Eat" and "L1+Square"; L1+□ pressed within 100 ms opens the eat list with no radial frame in between; L1 held, stick pushed left, L1 released opens the eat list; L1 held and released with the stick centred does nothing and the hero does not move; `perf: key done` for a d-pad step is within 10% of the `fe2c005f7` figure recorded in the run's log; `verify:` reports 0 differing pixels with no radial shown.
- [ ] **Step 5:** Commit `PS5 pad: radials and hint bar in an overlay`.

### Task 10: Scripted holds, payload Create removal, README

**Files:** Modify `sys/ps5/ps5main.c` (`remote_keys`), `sys/ps5/README.md`.

**Interfaces:**
- Consumes: `ps5_pad_handle_event` (Task 7).
- Produces: script syntax in `/data/nethack-input.txt`: `^X ^O ^S ^T ^P` face/options/touchpad, `^U ^D ^L ^R` d-pad, `^1`–`^6` L1 R1 L2 R2 L3 R3 as press+release; `^{<code>` hold, `^}<code>` release (e.g. `^{1^S^}1` = L1+□); `^C` removed. Scripted input enters through `ps5_pad_handle_event` as synthetic joystick events, so it exercises the same path as the pad.
- [ ] **Step 1:** Implement; payload `button_map` loses its `[B_SHARE]` row.
- [ ] **Step 2:** `grep -n "B_SHARE\]\|'C', SDLK" sys/ps5/ps5main.c` → no hits.
- [ ] **Step 3:** README: replace the native controls table with the layers, context button and radial description; replace "edit the `button_map` table" with `pad/padbindings.txt`; porting notes for `sys/ps5/pad/` and `make -C sys/ps5/pad test`.
- [ ] **Step 4:** Build → zip; console script `^{1^S^}1` reaches the eat list.
- [ ] **Step 5:** Commit `PS5 pad: scripted chords, README`.
