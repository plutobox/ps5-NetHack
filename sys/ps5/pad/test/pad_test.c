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
        CHECK(count == 8);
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

/* ---- runner --------------------------------------------------------- */

struct test_case {
    const char *name;
    void (*fn)(void);
};

#define CASE(f) { #f, f }
static const struct test_case cases[] = {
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
    CASE(test_bindings_pages_max8),
    CASE(test_stick_deadzone),
    CASE(test_stick_exit_hysteresis),
    CASE(test_stick_octant_hysteresis),
    CASE(test_stick_settle_commits_final_octant),
    CASE(test_stick_full_push),
    CASE(test_rstick_dir),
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
