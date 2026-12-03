/* Host tests for sys/ps5/pad: the pure controller logic, built with the
 * PC's cc.  `make -C sys/ps5/pad test` prints PASS or FAIL per case and a
 * final verdict line, verdict=PASS|FAIL cases=<n>. */
#include <stdio.h>
#include <string.h>

#include "pad_bindings.h"

static int case_failed;
static char case_why[256];

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond) && !case_failed) {                                     \
            case_failed = 1;                                               \
            snprintf(case_why, sizeof case_why, "line %d: %s", __LINE__,   \
                     #cond);                                               \
        }                                                                  \
    } while (0)

/* ---- bindings (Task 1) ---------------------------------------------- */

static struct ps5_pad_bindings b;
static char err[128];

static void test_bindings_parse_basic(void)
{
    const struct ps5_pad_binding *r;

    CHECK(ps5_pad_bindings_parse(&b, "map L1 square cmd:eat \"Eat\" items\n",
                                 err, sizeof err) == 0);
    CHECK(b.count == 1);
    r = ps5_pad_bindings_find(&b, PS5_PAD_CTX_MAP, PS5_PAD_LAYER_L1,
                              PS5_PAD_SQUARE);
    CHECK(r != NULL);
    if (!r)
        return;
    CHECK(r->action.kind == PS5_PAD_ACT_CMD);
    CHECK(strcmp(r->action.arg, "eat") == 0);
    CHECK(r->has_long == 0);
    CHECK(strcmp(r->label, "Eat") == 0);
    CHECK(strcmp(r->group, "items") == 0);
    CHECK(r->page == -1);
    CHECK(ps5_pad_bindings_find(&b, PS5_PAD_CTX_MAP, PS5_PAD_LAYER_NONE,
                                PS5_PAD_SQUARE) == NULL);
}

static void test_bindings_long_action(void)
{
    const struct ps5_pad_binding *r;

    CHECK(ps5_pad_bindings_parse(
              &b, "menu_one - cross pad:select \"Select\" - long:pad:count\n",
              err, sizeof err) == 0);
    r = ps5_pad_bindings_find(&b, PS5_PAD_CTX_MENU_ONE, PS5_PAD_LAYER_NONE,
                              PS5_PAD_CROSS);
    CHECK(r != NULL);
    if (!r)
        return;
    CHECK(r->has_long == 1);
    CHECK(r->long_action.kind == PS5_PAD_ACT_PAD);
    CHECK(strcmp(r->long_action.arg, "count") == 0);
    CHECK(r->action.kind == PS5_PAD_ACT_PAD);
    CHECK(strcmp(r->action.arg, "select") == 0);
}

static void test_bindings_key_escapes(void)
{
    CHECK(ps5_pad_bindings_parse(&b,
                                 "more - cross key:\\n \"Continue\" -\n"
                                 "more - circle key:\\e \"Skip\" -\n"
                                 "map - r3 key:^A \"Again\" -\n",
                                 err, sizeof err) == 0);
    CHECK(b.count == 3);
    CHECK(strcmp(b.rows[0].action.arg, "\n") == 0);
    CHECK(strcmp(b.rows[1].action.arg, "\033") == 0);
    CHECK(strcmp(b.rows[2].action.arg, "\001") == 0);
}

static void test_bindings_rejects_create(void)
{
    CHECK(ps5_pad_bindings_parse(&b, "map - create cmd:save \"Save\" -\n",
                                 err, sizeof err) == -1);
    CHECK(strncmp(err, "line 1: ", 8) == 0);
    CHECK(strstr(err, "create") != NULL);
}

static void test_bindings_rejects_duplicate(void)
{
    CHECK(ps5_pad_bindings_parse(&b,
                                 "map - cross cmd:apply \"A\" -\n"
                                 "map - cross cmd:eat \"B\" -\n",
                                 err, sizeof err) == -1);
    CHECK(strncmp(err, "line 2: ", 8) == 0);
}

static void test_bindings_rejects_unknown(void)
{
    static const char *const bad[] = {
        "maps - cross cmd:eat \"E\" -\n",  /* context */
        "map L2 cross cmd:eat \"E\" -\n",  /* layer */
        "map - share cmd:eat \"E\" -\n",   /* button */
        "map - cross run:eat \"E\" -\n",   /* action prefix */
    };
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char text[128];

        snprintf(text, sizeof text, "# comment\n\n%s", bad[i]);
        CHECK(ps5_pad_bindings_parse(&b, text, err, sizeof err) == -1);
        CHECK(strncmp(err, "line 3: ", 8) == 0);
    }
}

static void test_bindings_parse_error_leaves_table_empty(void)
{
    CHECK(ps5_pad_bindings_parse(&b,
                                 "map - cross cmd:apply \"A\" -\n"
                                 "map - square cmd:eat \"B\" -\n"
                                 "map - circle cmd:quaff \"C\" -\n"
                                 "map - nope cmd:read \"D\" -\n",
                                 err, sizeof err) == -1);
    CHECK(b.count == 0);
}

static void test_bindings_pages_numbered(void)
{
    CHECK(ps5_pad_bindings_parse(&b,
                                 "pages - cross cmd:apply \"Apply\" items\n"
                                 "pages - square cmd:eat \"Eat\" items\n"
                                 "pages - cross cmd:zap \"Zap\" fight\n"
                                 "pages - circle cmd:quaff \"Quaff\" items\n",
                                 err, sizeof err) == 0);
    CHECK(b.count == 4);
    CHECK(b.rows[0].page == 0);
    CHECK(b.rows[1].page == 0);
    CHECK(b.rows[2].page == 1);
    CHECK(b.rows[3].page == 0);
}

/* ---- the default table (Task 2) ------------------------------------- */

#include <ctype.h>

#include "pad_default_bindings.h"

static void test_bindings_fallback_is_valid(void)
{
    int status = ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                        sizeof err);

    if (status != 0)
        snprintf(case_why, sizeof case_why, "%s", err);
    CHECK(status == 0);
    CHECK(b.count > 0);
}

static void test_bindings_no_create_anywhere(void)
{
    const char *p;

    for (p = ps5_pad_default_bindings; *p; p++) {
        static const char word[] = "create";
        size_t i;

        for (i = 0; word[i] && tolower((unsigned char) p[i]) == word[i]; i++)
            ;
        CHECK(word[i] != '\0');
    }
}

/* Every cmd: names a real extended command: test/known_cmds.txt holds the
 * names in extcmdlist (src/cmd.c), one per line, made by known_cmds.sh. */
static void test_bindings_cmds_exist(void)
{
    static char known[8192];
    FILE *fp = fopen("test/known_cmds.txt", "r");
    size_t n;
    int i;

    CHECK(fp != NULL);
    if (!fp)
        return;
    n = fread(known + 1, 1, sizeof known - 3, fp);
    fclose(fp);
    known[0] = '\n';
    known[n + 1] = '\0';
    CHECK(n > 1000); /* the real list, not an empty file */
    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    for (i = 0; i < b.count; i++) {
        char needle[48];

        if (b.rows[i].action.kind != PS5_PAD_ACT_CMD)
            continue;
        snprintf(needle, sizeof needle, "\n%s\n", b.rows[i].action.arg);
        if (!strstr(known, needle) && !case_failed) {
            case_failed = 1;
            snprintf(case_why, sizeof case_why, "unknown command '%s'",
                     b.rows[i].action.arg);
        }
    }
}

static void test_bindings_layers_full(void)
{
    int layer, slot;

    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    for (layer = PS5_PAD_LAYER_L1; layer <= PS5_PAD_LAYER_R1; layer++) {
        int count = 0, i;

        for (slot = 0; slot < 8; slot++)
            CHECK(ps5_pad_bindings_find(&b, PS5_PAD_CTX_MAP,
                                        (enum ps5_pad_layer) layer,
                                        (enum ps5_pad_button) slot) != NULL);
        for (i = 0; i < b.count; i++)
            count += b.rows[i].context == PS5_PAD_CTX_MAP
                     && b.rows[i].layer == (enum ps5_pad_layer) layer;
        CHECK(count == 9);
    }
}

static void test_bindings_pages_max8(void)
{
    int per_page[PS5_PAD_MAX_BINDINGS] = { 0 };
    int i, pages = 0;

    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    for (i = 0; i < b.count; i++) {
        if (b.rows[i].context != PS5_PAD_CTX_PAGES)
            continue;
        CHECK(b.rows[i].button < 8);
        CHECK(b.rows[i].page >= 0);
        per_page[b.rows[i].page]++;
        if (b.rows[i].page + 1 > pages)
            pages = b.rows[i].page + 1;
    }
    CHECK(pages == 8);
    for (i = 0; i < pages; i++)
        CHECK(per_page[i] >= 1 && per_page[i] <= 8);
}

/* ---- the stick normalizer (Task 3) ---------------------------------- */

#include <math.h>

#include "pad_stick.h"

/* A stick position at a compass angle (degrees, 0 north, clockwise) and a
 * magnitude, in SDL's axes (y down). */
static float stick_x(double deg, double mag)
{
    return (float) (mag * sin(deg * 3.14159265358979323846 / 180.0));
}

static float stick_y(double deg, double mag)
{
    return (float) (-mag * cos(deg * 3.14159265358979323846 / 180.0));
}

static struct ps5_pad_stick st;

/* Push to (deg, mag) at t and let the first-push settle pass. */
static void stick_commit(double deg, double mag, uint32_t t)
{
    ps5_pad_stick_reset(&st);
    (void) ps5_pad_stick_update(&st, stick_x(deg, mag), stick_y(deg, mag), t);
    (void) ps5_pad_stick_poll(&st, t + PS5_PAD_STICK_SETTLE_MS);
}

static void test_stick_deadzone(void)
{
    struct ps5_pad_stick_event e;

    ps5_pad_stick_reset(&st);
    e = ps5_pad_stick_update(&st, 0.0f, -0.39f, 0);
    CHECK(!e.changed);
    e = ps5_pad_stick_poll(&st, 100);
    CHECK(!e.changed);
    e = ps5_pad_stick_update(&st, 0.0f, -0.41f, 200);
    CHECK(!e.changed); /* settling */
    e = ps5_pad_stick_poll(&st, 250);
    CHECK(e.changed);
    CHECK(e.octant == 0);
}

static void test_stick_exit_hysteresis(void)
{
    struct ps5_pad_stick_event e;

    stick_commit(0, 0.5, 0);
    CHECK(st.octant == 0);
    e = ps5_pad_stick_update(&st, 0.0f, -0.3f, 100);
    CHECK(!e.changed);
    CHECK(st.octant == 0);
    e = ps5_pad_stick_update(&st, 0.0f, -0.2f, 110);
    CHECK(e.changed);
    CHECK(e.octant == -1);
}

static void test_stick_octant_hysteresis(void)
{
    struct ps5_pad_stick_event e;

    stick_commit(90, 0.8, 0); /* east */
    CHECK(st.octant == 2);
    /* 5 degrees past the E/NE boundary (67.5): kept by the pi/24 margin */
    e = ps5_pad_stick_update(&st, stick_x(62.5, 0.8), stick_y(62.5, 0.8), 100);
    CHECK(!e.changed);
    CHECK(st.octant == 2);
    /* 10 degrees past: north-east */
    e = ps5_pad_stick_update(&st, stick_x(57.5, 0.8), stick_y(57.5, 0.8), 110);
    CHECK(e.changed);
    CHECK(e.octant == 1);
}

static void test_stick_settle_commits_final_octant(void)
{
    struct ps5_pad_stick_event e;

    ps5_pad_stick_reset(&st);
    e = ps5_pad_stick_update(&st, stick_x(0, 0.5), stick_y(0, 0.5), 0);
    CHECK(!e.changed);
    e = ps5_pad_stick_update(&st, stick_x(45, 0.5), stick_y(45, 0.5), 20);
    CHECK(!e.changed);
    e = ps5_pad_stick_poll(&st, 49);
    CHECK(!e.changed);
    e = ps5_pad_stick_poll(&st, 50);
    CHECK(e.changed);
    CHECK(e.octant == 1);
    e = ps5_pad_stick_poll(&st, 60);
    CHECK(!e.changed);
}

static void test_stick_full_push(void)
{
    struct ps5_pad_stick_event e;

    ps5_pad_stick_reset(&st);
    (void) ps5_pad_stick_update(&st, 0.0f, -0.95f, 0);
    e = ps5_pad_stick_poll(&st, 50);
    CHECK(e.changed && e.full == 1);
    ps5_pad_stick_reset(&st);
    (void) ps5_pad_stick_update(&st, 0.0f, -0.6f, 0);
    e = ps5_pad_stick_poll(&st, 50);
    CHECK(e.changed && e.full == 0);
}

static void test_rstick_dir(void)
{
    CHECK(ps5_pad_rstick_dir(0.29f, 0.0f) == -1);
    CHECK(ps5_pad_rstick_dir(1.0f, 0.0f) == 2);
    CHECK(ps5_pad_rstick_dir(0.0f, 1.0f) == 4);
    CHECK(ps5_pad_rstick_dir(-0.7f, -0.7f) == 7);
}

/* ---- the chord tracker (Task 4) ------------------------------------- */

#include "pad_chord.h"

static struct ps5_pad_chord ch;
static struct ps5_pad_fire f;

static void chord_fresh(void)
{
    ps5_pad_chord_reset(&ch);
    ps5_pad_chord_set_layers(&ch, 1);
}

#define FIRED(fire, lay, btn)                                              \
    ((fire).fired && (fire).layer == (lay) && (fire).button == (btn))

static void test_chord_plain_press_fires(void)
{
    chord_fresh();
    f = ps5_pad_chord_press(&ch, PS5_PAD_SQUARE, PS5_PAD_PRESS_ONCE, 0);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_SQUARE));
    CHECK(!f.repeat && !f.is_long);
}

static void test_chord_layer_then_button(void)
{
    chord_fresh();
    f = ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    CHECK(!f.fired);
    f = ps5_pad_chord_press(&ch, PS5_PAD_SQUARE, PS5_PAD_PRESS_ONCE, 10);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_SQUARE));
}

static void test_chord_layer_tap_fires_nothing(void)
{
    uint32_t up[2] = { 100, 600 };
    int i;

    for (i = 0; i < 2; i++) {
        chord_fresh();
        f = ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
        CHECK(!f.fired);
        f = ps5_pad_chord_release(&ch, PS5_PAD_L1, -1, up[i]);
        CHECK(!f.fired);
        CHECK(ch.layer == PS5_PAD_LAYER_NONE);
        f = ps5_pad_chord_poll(&ch, up[i] + 1000);
        CHECK(!f.fired);
    }
}

static void test_chord_release_aimed(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_release(&ch, PS5_PAD_L1, 6, 300);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_SQUARE));
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_R1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_release(&ch, PS5_PAD_R1, 0, 300);
    CHECK(FIRED(f, PS5_PAD_LAYER_R1, PS5_PAD_TRIANGLE));
}

static void test_chord_release_after_shortcut(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press(&ch, PS5_PAD_SQUARE, PS5_PAD_PRESS_ONCE, 50);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_SQUARE));
    f = ps5_pad_chord_release(&ch, PS5_PAD_SQUARE, -1, 80);
    CHECK(!f.fired);
    f = ps5_pad_chord_release(&ch, PS5_PAD_L1, 2, 120);
    CHECK(!f.fired);
}

/* With the radial showing, Cross picks the highlighted slice (E: Circle),
 * not the layer's Cross; letting go of L1 then fires nothing more.  Before
 * the radial shows, or with the stick centred, Cross is L1+Cross. */
static void test_chord_cross_picks_aimed_slice(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press_aimed(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_ONCE, 2,
                                  300);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_CIRCLE));
    f = ps5_pad_chord_release(&ch, PS5_PAD_CROSS, 2, 350);
    CHECK(!f.fired);
    f = ps5_pad_chord_release(&ch, PS5_PAD_L1, 2, 400);
    CHECK(!f.fired);

    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press_aimed(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_ONCE, 2,
                                  100); /* radial not shown yet */
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_CROSS));

    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press_aimed(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_ONCE, -1,
                                  300); /* centred */
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_CROSS));

    chord_fresh(); /* other buttons keep their own slice */
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press_aimed(&ch, PS5_PAD_SQUARE, PS5_PAD_PRESS_ONCE, 2,
                                  300);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_SQUARE));
}

static void test_chord_radial_delay(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    CHECK(ps5_pad_chord_radial(&ch, 249) == PS5_PAD_LAYER_NONE);
    CHECK(ps5_pad_chord_radial(&ch, 250) == PS5_PAD_LAYER_L1);
    (void) ps5_pad_chord_press(&ch, PS5_PAD_SQUARE, PS5_PAD_PRESS_ONCE, 260);
    CHECK(ps5_pad_chord_radial(&ch, 300) == PS5_PAD_LAYER_L1);
}

static void test_chord_layers_disabled(void)
{
    ps5_pad_chord_reset(&ch);
    ps5_pad_chord_set_layers(&ch, 0);
    f = ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_L1));
}

static void test_chord_repeat(void)
{
    chord_fresh();
    f = ps5_pad_chord_press(&ch, PS5_PAD_UP, PS5_PAD_PRESS_REPEAT, 0);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_UP) && !f.repeat);
    CHECK(!ps5_pad_chord_poll(&ch, 399).fired);
    f = ps5_pad_chord_poll(&ch, 400);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_UP) && f.repeat);
    CHECK(!ps5_pad_chord_poll(&ch, 489).fired);
    f = ps5_pad_chord_poll(&ch, 490);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_UP) && f.repeat);
    (void) ps5_pad_chord_release(&ch, PS5_PAD_UP, -1, 500);
    CHECK(!ps5_pad_chord_poll(&ch, 2000).fired);
}

static void test_chord_repeat_keeps_layer(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    f = ps5_pad_chord_press(&ch, PS5_PAD_UP, PS5_PAD_PRESS_REPEAT, 0);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_UP));
    f = ps5_pad_chord_release(&ch, PS5_PAD_L1, -1, 100);
    CHECK(!f.fired);
    f = ps5_pad_chord_poll(&ch, 400);
    CHECK(FIRED(f, PS5_PAD_LAYER_L1, PS5_PAD_UP) && f.repeat);
}

static void test_chord_long_press(void)
{
    chord_fresh();
    f = ps5_pad_chord_press(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_LONG, 0);
    CHECK(!f.fired);
    f = ps5_pad_chord_release(&ch, PS5_PAD_CROSS, -1, 300);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_CROSS) && !f.is_long);
    f = ps5_pad_chord_press(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_LONG, 1000);
    CHECK(!f.fired);
    CHECK(!ps5_pad_chord_poll(&ch, 1499).fired);
    f = ps5_pad_chord_poll(&ch, 1500);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_CROSS) && f.is_long);
    f = ps5_pad_chord_release(&ch, PS5_PAD_CROSS, -1, 1600);
    CHECK(!f.fired);
}

static void test_chord_latch_swallows_until_release(void)
{
    chord_fresh();
    f = ps5_pad_chord_press(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_REPEAT, 0);
    CHECK(f.fired);
    ps5_pad_chord_latch(&ch);
    CHECK(!ps5_pad_chord_poll(&ch, 2000).fired);
    f = ps5_pad_chord_release(&ch, PS5_PAD_CROSS, -1, 2100);
    CHECK(!f.fired);
    f = ps5_pad_chord_press(&ch, PS5_PAD_CROSS, PS5_PAD_PRESS_ONCE, 2200);
    CHECK(FIRED(f, PS5_PAD_LAYER_NONE, PS5_PAD_CROSS));
}

static void test_chord_reset_clears_layer(void)
{
    chord_fresh();
    (void) ps5_pad_chord_press(&ch, PS5_PAD_L1, PS5_PAD_PRESS_ONCE, 0);
    (void) ps5_pad_chord_press(&ch, PS5_PAD_UP, PS5_PAD_PRESS_REPEAT, 0);
    ps5_pad_chord_reset(&ch);
    CHECK(ch.layer == PS5_PAD_LAYER_NONE);
    CHECK(!ps5_pad_chord_poll(&ch, 2000).fired);
    CHECK(!ps5_pad_chord_is_held(&ch, PS5_PAD_UP));
}

static void test_chord_dir_button_roundtrip(void)
{
    int dir;

    for (dir = 0; dir < 8; dir++)
        CHECK(ps5_pad_button_dir(ps5_pad_dir_button(dir)) == dir);
    CHECK(ps5_pad_dir_button(0) == PS5_PAD_TRIANGLE);
    CHECK(ps5_pad_dir_button(4) == PS5_PAD_CROSS);
    CHECK(ps5_pad_dir_button(6) == PS5_PAD_SQUARE);
    CHECK(ps5_pad_dir_button(7) == PS5_PAD_UP);
    CHECK(ps5_pad_button_dir(PS5_PAD_L2) == -1);
}

/* ---- the context stack (Task 5) ------------------------------------- */

#include "pad_context.h"

static struct ps5_pad_context_stack cs;

static void test_context_from_input(void)
{
    memset(&cs, 0, sizeof cs);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND) == PS5_PAD_CTX_MAP);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_GETPOS)
          == PS5_PAD_CTX_POSITION);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_GETDIR)
          == PS5_PAD_CTX_DIRECTION);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_OTHER) == PS5_PAD_CTX_PROMPT);
}

static void test_context_stack_top_wins(void)
{
    memset(&cs, 0, sizeof cs);
    ps5_pad_context_push(&cs, PS5_PAD_CTX_MENU_ONE);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND)
          == PS5_PAD_CTX_MENU_ONE);
    ps5_pad_context_push(&cs, PS5_PAD_CTX_QUESTION);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND)
          == PS5_PAD_CTX_QUESTION);
    ps5_pad_context_pop(&cs, PS5_PAD_CTX_QUESTION);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND)
          == PS5_PAD_CTX_MENU_ONE);
    ps5_pad_context_pop(&cs, PS5_PAD_CTX_MENU_ONE);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND) == PS5_PAD_CTX_MAP);
}

static void test_context_pop_mismatch(void)
{
    memset(&cs, 0, sizeof cs);
    ps5_pad_context_push(&cs, PS5_PAD_CTX_MENU_ONE);
    ps5_pad_context_push(&cs, PS5_PAD_CTX_MORE);
    ps5_pad_context_pop(&cs, PS5_PAD_CTX_MENU_ONE);
    CHECK(cs.depth == 1);
    CHECK(ps5_pad_context_current(&cs, PS5_PAD_IN_COMMAND) == PS5_PAD_CTX_MORE);
    ps5_pad_context_pop(&cs, PS5_PAD_CTX_TEXT); /* absent: no-op */
    CHECK(cs.depth == 1);
}

static void test_context_overflow(void)
{
    int i;

    memset(&cs, 0, sizeof cs);
    for (i = 0; i < 17; i++)
        ps5_pad_context_push(&cs, PS5_PAD_CTX_MENU_ANY);
    CHECK(cs.depth == 16);
}

/* ---- radial slices (Task 6) ----------------------------------------- */

#include "pad_slots.h"

static struct ps5_pad_radial rad;

static int slots_used(const struct ps5_pad_radial *r)
{
    int i, n = 0;

    for (i = 0; i < PS5_PAD_SLOTS; i++)
        n += r->slots[i].used != 0;
    return n;
}

static void test_slots_layer_l1(void)
{
    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    ps5_pad_slots_layer(&b, PS5_PAD_LAYER_L1, &rad);
    CHECK(strcmp(rad.title, "System") == 0);
    CHECK(slots_used(&rad) == 8);
    CHECK(rad.slots[PS5_PAD_SQUARE].used);
    CHECK(strcmp(rad.slots[PS5_PAD_SQUARE].label, "Eat") == 0);
    CHECK(strcmp(rad.slots[PS5_PAD_SQUARE].chord, "L1+Square") == 0);
    ps5_pad_slots_layer(&b, PS5_PAD_LAYER_R1, &rad);
    CHECK(strcmp(rad.title, "Fight & Magic") == 0);
    CHECK(strcmp(rad.slots[PS5_PAD_CIRCLE].chord, "R1+Circle") == 0);
}

static void test_slots_page_chord_or_none(void)
{
    int page, found_eat = 0, found_open = 0, found_pickup_chord = 0;

    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    for (page = 0; ps5_pad_slots_page(&b, page, &rad) == 0; page++) {
        int i;

        for (i = 0; i < PS5_PAD_SLOTS; i++) {
            if (!rad.slots[i].used)
                continue;
            if (strcmp(rad.slots[i].label, "Eat") == 0)
                found_eat = strcmp(rad.slots[i].chord, "L1+Square") == 0;
            if (strcmp(rad.slots[i].label, "Open") == 0)
                found_open = rad.slots[i].chord[0] == '\0';
            if (strcmp(rad.slots[i].label, "Fire") == 0)
                found_pickup_chord = strcmp(rad.slots[i].chord, "R2") == 0;
        }
    }
    CHECK(page == 8);
    CHECK(found_eat);
    CHECK(found_open);
    CHECK(found_pickup_chord); /* an unlayered map binding: the button alone */
    CHECK(ps5_pad_slots_page(&b, 99, &rad) == -1);
}

static void test_slots_question_ynq(void)
{
    CHECK(ps5_pad_slots_question("Really?", "ynq", 'n', &rad) == 0);
    CHECK(rad.slots[PS5_PAD_TRIANGLE].key == 'y');
    CHECK(strcmp(rad.slots[PS5_PAD_TRIANGLE].label, "Yes") == 0);
    CHECK(rad.slots[PS5_PAD_SQUARE].key == 'n');
    CHECK(strcmp(rad.slots[PS5_PAD_SQUARE].label, "No") == 0);
    CHECK(rad.slots[PS5_PAD_CIRCLE].key == 'q');
    CHECK(strcmp(rad.slots[PS5_PAD_CIRCLE].label, "Quit") == 0);
    CHECK(slots_used(&rad) == 3);
    CHECK(rad.default_key == 'n');
}

/* The prompt's own words label the buttons: "Recover [r]" -> Recover. */
static void test_slots_question_prompt_words(void)
{
    CHECK(ps5_pad_slots_question(
              "Old game in progress.  Destroy [y], Recover [r], or "
              "Cancel [n]? [ynr] (n)",
              "ynr", 'n', &rad) == 0);
    CHECK(rad.slots[PS5_PAD_TRIANGLE].key == 'y');
    CHECK(strcmp(rad.slots[PS5_PAD_TRIANGLE].label, "Destroy") == 0);
    CHECK(rad.slots[PS5_PAD_SQUARE].key == 'n');
    CHECK(strcmp(rad.slots[PS5_PAD_SQUARE].label, "Cancel") == 0);
    CHECK(rad.slots[PS5_PAD_UP].key == 'r');
    CHECK(strcmp(rad.slots[PS5_PAD_UP].label, "Recover") == 0);
    CHECK(!rad.slots[PS5_PAD_CIRCLE].used);
    CHECK(ps5_pad_slots_question(NULL, "yn", 'n', &rad) == 0);
    CHECK(strcmp(rad.slots[PS5_PAD_TRIANGLE].label, "Yes") == 0);
    /* a keeps Triangle even when another answer comes first */
    CHECK(ps5_pad_slots_question(NULL, "rya", 'y', &rad) == 0);
    CHECK(rad.slots[PS5_PAD_CROSS].key == 'a');
    CHECK(rad.slots[PS5_PAD_UP].key == 'r');
    CHECK(!rad.slots[PS5_PAD_CIRCLE].used);
}

static void test_slots_prompt_choices(void)
{
    char c[9];

    CHECK(ps5_pad_slots_prompt_choices("Shall I pick a character for you? "
                                       "[ynaq] ", c, sizeof c) == 0);
    CHECK(strcmp(c, "ynaq") == 0);
    CHECK(ps5_pad_slots_prompt_choices("Wield what? [- ab or ?*]", c,
                                       sizeof c) == -1);
    CHECK(ps5_pad_slots_prompt_choices("Pick [y] or else", c, sizeof c)
          == -1);
    CHECK(ps5_pad_slots_prompt_choices("Too many [abcdefghi]", c, sizeof c)
          == -1);
    CHECK(ps5_pad_slots_prompt_choices("In what direction?", c, sizeof c)
          == -1);
    CHECK(ps5_pad_slots_prompt_choices(NULL, c, sizeof c) == -1);
}

static void test_slots_question_skips_hash(void)
{
    int i;

    CHECK(ps5_pad_slots_question(NULL, "yn#q\033", 'y', &rad) == 0);
    CHECK(slots_used(&rad) == 3);
    for (i = 0; i < PS5_PAD_SLOTS; i++)
        if (rad.slots[i].used)
            CHECK(rad.slots[i].key != '#' && rad.slots[i].key != '\033');
}

static void test_slots_question_too_many(void)
{
    CHECK(ps5_pad_slots_question(NULL, "abcdefghi", 'a', &rad) == -1);
    CHECK(ps5_pad_slots_question(NULL, "abcdefgh", 'a', &rad) == 0);
}

static void test_slots_menu_limit(void)
{
    static const char *const labels[9] = { "Go up", "Look", "a", "b", "c",
                                           "d", "e", "f", "g" };

    CHECK(ps5_pad_slots_menu(labels, "abcdefgh", 8, &rad) == 0);
    CHECK(slots_used(&rad) == 8);
    CHECK(rad.slots[PS5_PAD_CROSS].key == 'a');
    CHECK(strcmp(rad.slots[PS5_PAD_CROSS].label, "Go up") == 0);
    CHECK(rad.slots[PS5_PAD_SQUARE].key == 'b');
    CHECK(rad.slots[PS5_PAD_LEFT].key == 'h');
    CHECK(ps5_pad_slots_menu(labels, "abcdefghi", 9, &rad) == -1);
    CHECK(ps5_pad_slots_menu(labels, "", 0, &rad) == -1);
}

/* ---- dispatch (Task 7) ---------------------------------------------- */

#include "pad_dispatch.h"

/* The game resolves names through cmd_from_func; here a fixed table, with
 * herecmdmenu and therecmdmenu unbound as in the port's nethackrc. */
static int stub_resolve(const char *ecname, char *key)
{
    static const struct {
        const char *name;
        char key;
    } keys[] = { { "eat", 'e' }, { "run", 'G' }, { "fire", 'f' } };
    size_t i;

    for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (strcmp(keys[i].name, ecname) == 0) {
            *key = keys[i].key;
            return 1;
        }
    return 0;
}

static struct ps5_pad_out out;

static void dispatch(const char *kind_arg, enum ps5_pad_context ctx,
                     int move_dir, int full, int run, int aim, int numpad)
{
    struct ps5_pad_action a;

    memset(&a, 0, sizeof a);
    a.kind = strncmp(kind_arg, "cmd:", 4) == 0   ? PS5_PAD_ACT_CMD
             : strncmp(kind_arg, "key:", 4) == 0 ? PS5_PAD_ACT_KEY
                                                 : PS5_PAD_ACT_PAD;
    snprintf(a.arg, sizeof a.arg, "%s", kind_arg + 4);
    ps5_pad_dispatch(&a, ctx, move_dir, full, run, aim, stub_resolve, numpad,
                     &out);
}

static int keys_are(const char *expected)
{
    return out.nkeys == (int) strlen(expected)
           && memcmp(out.keys, expected, strlen(expected)) == 0;
}

static void test_dispatch_cmd_resolved(void)
{
    dispatch("cmd:eat", PS5_PAD_CTX_MAP, -1, 0, 0, -1, 0);
    CHECK(keys_are("e"));
    CHECK(out.menu_op == PS5_PAD_MENU_NONE && !out.open_pages);
}

static void test_dispatch_cmd_unresolved(void)
{
    dispatch("pad:here", PS5_PAD_CTX_MAP, -1, 0, 0, -1, 0);
    CHECK(keys_are("#herecmdmenu\n"));
    CHECK(out.here_trim == 1);
}

static void test_dispatch_there_with_aim(void)
{
    dispatch("pad:here", PS5_PAD_CTX_MAP, -1, 0, 0, 2, 0);
    CHECK(keys_are("#therecmdmenu\nl"));
    CHECK(out.here_trim == 0);
}

static void test_dispatch_move_run(void)
{
    dispatch("pad:move", PS5_PAD_CTX_MAP, 6, 0, 1, -1, 0);
    CHECK(keys_are("Gh"));
    dispatch("pad:move", PS5_PAD_CTX_MAP, 6, 0, 1, -1, 1);
    CHECK(keys_are("G4"));
    dispatch("pad:move", PS5_PAD_CTX_MAP, 1, 0, 0, -1, 0);
    CHECK(keys_are("u"));
    dispatch("pad:move", PS5_PAD_CTX_MAP, -1, 0, 0, -1, 0);
    CHECK(keys_are(""));
}

static void test_dispatch_getpos_jump(void)
{
    dispatch("pad:move", PS5_PAD_CTX_POSITION, 0, 1, 0, -1, 0);
    CHECK(keys_are("K"));
    dispatch("pad:move", PS5_PAD_CTX_POSITION, 0, 0, 0, -1, 0);
    CHECK(keys_are("k"));
    /* the run modifier is the map's only */
    dispatch("pad:move", PS5_PAD_CTX_DIRECTION, 4, 0, 1, -1, 0);
    CHECK(keys_are("j"));
}

static void test_dispatch_diagonal(void)
{
    CHECK(ps5_pad_dispatch_dir((1u << PS5_PAD_UP) | (1u << PS5_PAD_RIGHT))
          == 1);
    CHECK(ps5_pad_dispatch_dir((1u << PS5_PAD_UP) | (1u << PS5_PAD_DOWN))
          == -1);
    CHECK(ps5_pad_dispatch_dir(1u << PS5_PAD_LEFT) == 6);
    CHECK(ps5_pad_dispatch_dir((1u << PS5_PAD_DOWN) | (1u << PS5_PAD_LEFT))
          == 5);
    CHECK(ps5_pad_dispatch_dir(0) == -1);
}

static void test_dispatch_menu_l1_section(void)
{
    const struct ps5_pad_binding *r;

    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    r = ps5_pad_bindings_find(&b, PS5_PAD_CTX_MENU_ONE, PS5_PAD_LAYER_NONE,
                              PS5_PAD_L1);
    CHECK(r != NULL);
    if (!r)
        return;
    ps5_pad_dispatch(&r->action, PS5_PAD_CTX_MENU_ONE, -1, 0, 0, -1,
                     stub_resolve, 0, &out);
    CHECK(out.menu_op == PS5_PAD_MENU_SECTION_PREV);
    CHECK(out.nkeys == 0);
}

static void test_dispatch_pages_and_keys(void)
{
    dispatch("pad:pages", PS5_PAD_CTX_MAP, -1, 0, 0, -1, 0);
    CHECK(out.open_pages == 1 && out.nkeys == 0);
    dispatch("key:\033", PS5_PAD_CTX_MORE, -1, 0, 0, -1, 0);
    CHECK(keys_are("\033"));
    dispatch("pad:run", PS5_PAD_CTX_MAP, -1, 0, 0, -1, 0);
    CHECK(out.nkeys == 0 && !out.open_pages);
}

/* ---- runner --------------------------------------------------------- */

struct test_case {
    const char *name;
    void (*fn)(void);
};

static void test_bindings_personal_overrides(void)
{
    static struct ps5_pad_bindings custom;
    const struct ps5_pad_binding *row;

    CHECK(ps5_pad_bindings_parse(&b, ps5_pad_default_bindings, err,
                                 sizeof err) == 0);
    CHECK(ps5_pad_bindings_parse(&custom,
              "quick_left - triangle cmd:search Search -\n"
              "map L1 r2 pad:none None -\n", err, sizeof err) == 0);
    CHECK(ps5_pad_bindings_override(&b, &custom) == 0);
    row = ps5_pad_bindings_find(&b, PS5_PAD_CTX_QUICK_LEFT,
                                 PS5_PAD_LAYER_NONE, PS5_PAD_TRIANGLE);
    CHECK(row && strcmp(row->action.arg, "search") == 0);
    row = ps5_pad_bindings_find(&b, PS5_PAD_CTX_MAP, PS5_PAD_LAYER_L1, PS5_PAD_R2);
    CHECK(row && strcmp(row->action.arg, "none") == 0);
    CHECK(ps5_pad_bindings_parse(&custom,
              "quick_left - triangle cmd:apply Apply -\n"
              "map - cross cmd:drop Invalid -\n", err, sizeof err) == 0);
    CHECK(ps5_pad_bindings_override(&b, &custom) == -1);
    row = ps5_pad_bindings_find(&b, PS5_PAD_CTX_QUICK_LEFT,
                                 PS5_PAD_LAYER_NONE, PS5_PAD_TRIANGLE);
    CHECK(row && strcmp(row->action.arg, "search") == 0);
}

#include "../gamepad/menu-focus.h"

struct focus_fixture {
    struct focus_fixture *prev, *next;
    int selectable, heading, page;
};

static void *focus_adjacent(void *row, int direction)
{
    struct focus_fixture *item = row;
    return direction > 0 ? item->next : item->prev;
}

static int focus_selectable(const void *row)
{
    return ((const struct focus_fixture *) row)->selectable;
}

static int focus_heading(const void *row)
{
    return ((const struct focus_fixture *) row)->heading;
}

static int focus_page(const void *row)
{
    return ((const struct focus_fixture *) row)->page;
}

static void test_shared_menu_focus(void)
{
    const struct gp_menu_rows rows = {
        focus_adjacent, focus_selectable, focus_heading, focus_page
    };
    struct focus_fixture items[6] = { 0 };
    int i;

    for (i = 0; i < 6; ++i) {
        items[i].next = i < 5 ? &items[i + 1] : NULL;
        items[i].prev = i > 0 ? &items[i - 1] : NULL;
        items[i].page = i < 3 ? 1 : 2;
    }
    items[0].selectable = items[2].selectable = items[5].selectable = 1;
    items[1].heading = items[3].heading = items[4].heading = 1;
    CHECK(gp_menu_first(&rows, items, 2) == &items[5]);
    CHECK(gp_menu_last(&rows, items) == &items[5]);
    CHECK(gp_menu_step(&rows, &items[2], 1) == &items[5]);
    CHECK(gp_menu_section(&rows, items, &items[2], 1) == &items[5]);
    CHECK(gp_menu_section(&rows, items, &items[5], -1) == &items[2]);
    CHECK(gp_menu_section(&rows, items, &items[2], -1) == &items[0]);
    CHECK(gp_menu_section(&rows, items, &items[0], -1) == NULL);
}

#define CASE(f) { #f, f }
static const struct test_case cases[] = {
    CASE(test_shared_menu_focus),
    CASE(test_bindings_parse_basic),
    CASE(test_bindings_long_action),
    CASE(test_bindings_key_escapes),
    CASE(test_bindings_rejects_create),
    CASE(test_bindings_rejects_duplicate),
    CASE(test_bindings_rejects_unknown),
    CASE(test_bindings_parse_error_leaves_table_empty),
    CASE(test_bindings_pages_numbered),
    CASE(test_bindings_fallback_is_valid),
    CASE(test_bindings_no_create_anywhere),
    CASE(test_bindings_cmds_exist),
    CASE(test_bindings_layers_full),
    CASE(test_bindings_personal_overrides),
    CASE(test_bindings_pages_max8),
    CASE(test_stick_deadzone),
    CASE(test_stick_exit_hysteresis),
    CASE(test_stick_octant_hysteresis),
    CASE(test_stick_settle_commits_final_octant),
    CASE(test_stick_full_push),
    CASE(test_rstick_dir),
    CASE(test_chord_plain_press_fires),
    CASE(test_chord_layer_then_button),
    CASE(test_chord_layer_tap_fires_nothing),
    CASE(test_chord_release_aimed),
    CASE(test_chord_release_after_shortcut),
    CASE(test_chord_cross_picks_aimed_slice),
    CASE(test_chord_radial_delay),
    CASE(test_chord_layers_disabled),
    CASE(test_chord_repeat),
    CASE(test_chord_repeat_keeps_layer),
    CASE(test_chord_long_press),
    CASE(test_chord_latch_swallows_until_release),
    CASE(test_chord_reset_clears_layer),
    CASE(test_chord_dir_button_roundtrip),
    CASE(test_context_from_input),
    CASE(test_context_stack_top_wins),
    CASE(test_context_pop_mismatch),
    CASE(test_context_overflow),
    CASE(test_slots_layer_l1),
    CASE(test_slots_page_chord_or_none),
    CASE(test_slots_question_ynq),
    CASE(test_slots_question_prompt_words),
    CASE(test_slots_prompt_choices),
    CASE(test_slots_question_skips_hash),
    CASE(test_slots_question_too_many),
    CASE(test_slots_menu_limit),
    CASE(test_dispatch_cmd_resolved),
    CASE(test_dispatch_cmd_unresolved),
    CASE(test_dispatch_there_with_aim),
    CASE(test_dispatch_move_run),
    CASE(test_dispatch_getpos_jump),
    CASE(test_dispatch_diagonal),
    CASE(test_dispatch_menu_l1_section),
    CASE(test_dispatch_pages_and_keys),
};

int main(void)
{
    int failed = 0;
    size_t i, n = sizeof cases / sizeof cases[0];

    for (i = 0; i < n; i++) {
        case_failed = 0;
        case_why[0] = '\0';
        cases[i].fn();
        if (case_failed) {
            failed++;
            printf("FAIL %s: %s\n", cases[i].name, case_why);
        } else {
            printf("PASS %s\n", cases[i].name);
        }
    }
    printf("verdict=%s cases=%zu\n", failed ? "FAIL" : "PASS", n);
    return failed ? 1 : 0;
}
