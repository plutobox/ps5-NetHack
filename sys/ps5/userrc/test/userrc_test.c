/* Host tests for sys/ps5/userrc.  `make -C sys/ps5/userrc test` prints
 * PASS or FAIL per case and a final verdict=PASS|FAIL cases=<n>. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "userrc.h"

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

/* A snapshot like src/options.c's: every option, one line each. */
#define SNAP_BASE                                                          \
    "OPTIONS=autodig\n"                                                    \
    "OPTIONS=!showdamage\n"                                                \
    "OPTIONS=statuslines:3\n"                                              \
    "OPTIONS=hilite_status: hitpoints/<33%/red&bold\n"                     \
    "MENUCOLOR=\"blessed\"=green\n"                                        \
    "MSGTYPE=hide \"You swap places with .*\"\n"

static char *user;
static int changed;

/* Runs one update; old is freed by the caller's next step. */
static int update(const char *before, const char *after, const char *old)
{
    char *out = NULL;
    int r = ps5_userrc_update(before, after, old, &out, &changed);

    free(user);
    user = out;
    return r;
}

static int has_line(const char *text, const char *line)
{
    size_t n = strlen(line);
    const char *p = text;

    while ((p = strstr(p, line)) != NULL) {
        if ((p == text || p[-1] == '\n') && (p[n] == '\n' || p[n] == '\0'))
            return 1;
        p += n;
    }
    return 0;
}

static int count_lines_with(const char *text, const char *needle)
{
    int n = 0;
    const char *p = text;

    while ((p = strstr(p, needle)) != NULL) {
        n++;
        p += strlen(needle);
    }
    return n;
}

static void test_nothing_changed(void)
{
    CHECK(update(SNAP_BASE, SNAP_BASE, NULL) == 0);
    CHECK(user && user[0] == '\0');
    CHECK(!changed);
}

/* Off, then back on: the file ends with the last value, once. */
static void test_boolean_off_then_on(void)
{
    const char *off = "OPTIONS=!autodig\n"
                      "OPTIONS=!showdamage\n"
                      "OPTIONS=statuslines:3\n";
    const char *on = "OPTIONS=autodig\n"
                     "OPTIONS=!showdamage\n"
                     "OPTIONS=statuslines:3\n";
    char *first;

    CHECK(update(on, off, NULL) == 0);
    CHECK(changed);
    CHECK(has_line(user, "OPTIONS=!autodig"));
    CHECK(user[0] == '#'); /* a new file starts with its header */
    first = strdup(user);
    CHECK(update(off, on, first) == 0);
    CHECK(changed);
    CHECK(has_line(user, "OPTIONS=autodig"));
    CHECK(!has_line(user, "OPTIONS=!autodig"));
    CHECK(count_lines_with(user, "autodig") == 1);
    CHECK(count_lines_with(user, "# Options changed") == 1);
    free(first);
}

/* A compound option changed twice keeps one line, the last value, where
 * the first one was. */
static void test_compound_changed_twice(void)
{
    const char *old = "# mine\nOPTIONS=statuslines:2\nOPTIONS=time\n";

    CHECK(update("OPTIONS=statuslines:2\n", "OPTIONS=statuslines:3\n", old)
          == 0);
    CHECK(strcmp(user, "# mine\nOPTIONS=statuslines:3\nOPTIONS=time\n")
          == 0);
}

/* A rule added in game is appended; removing it again drops it. */
static void test_menucolor_added_then_removed(void)
{
    const char *with = SNAP_BASE "MENUCOLOR=\"gold\"=yellow\n";
    char *first;

    CHECK(update(SNAP_BASE, with, "") == 0);
    CHECK(changed);
    CHECK(has_line(user, "MENUCOLOR=\"gold\"=yellow"));
    first = strdup(user);
    CHECK(update(with, SNAP_BASE, first) == 0);
    CHECK(changed);
    CHECK(!has_line(user, "MENUCOLOR=\"gold\"=yellow"));
    free(first);
}

/* A shipped rule removed in game cannot be expressed: nothing is written,
 * and the player file is left as it was. */
static void test_default_rule_removed_is_not_written(void)
{
    const char *without = "OPTIONS=autodig\n"
                          "OPTIONS=!showdamage\n"
                          "OPTIONS=statuslines:3\n"
                          "OPTIONS=hilite_status: hitpoints/<33%/red&bold\n"
                          "MSGTYPE=hide \"You swap places with .*\"\n";

    CHECK(update(SNAP_BASE, without, "OPTIONS=time\n") == 0);
    CHECK(!changed);
    CHECK(strcmp(user, "OPTIONS=time\n") == 0);
}

/* Lines the player wrote by hand (comments, several options on one line,
 * no trailing newline) survive, and a changed key is still appended. */
static void test_hand_written_lines_kept(void)
{
    const char *old = "# my notes\n\nOPTIONS=time,showexp\r\nBIND=!:loot";

    CHECK(update("OPTIONS=autodig\n", "OPTIONS=!autodig\n", old) == 0);
    CHECK(has_line(user, "# my notes"));
    CHECK(has_line(user, "OPTIONS=time,showexp"));
    CHECK(has_line(user, "BIND=!:loot"));
    CHECK(has_line(user, "OPTIONS=!autodig"));
    CHECK(strstr(user, "\r") == NULL);
}

/* Changing a key in a handwritten group preserves the other options. */
static void test_change_key_in_group(void)
{
    CHECK(update("OPTIONS=time\n", "OPTIONS=!time\n",
                 "OPTIONS=time,showexp\n") == 0);
    CHECK(strcmp(user, "OPTIONS=showexp\nOPTIONS=!time\n") == 0);
}

/* A key the player wrote twice by hand ends up once. */
static void test_duplicate_key_collapses(void)
{
    CHECK(update("OPTIONS=statuslines:2\n", "OPTIONS=statuslines:3\n",
                 "OPTIONS=statuslines:2\nOPTIONS=statuslines:2\n") == 0);
    CHECK(strcmp(user, "OPTIONS=statuslines:3\n") == 0);
}

/* Several hilite_status lines are rules, not one key. */
static void test_hilite_status_is_a_list(void)
{
    const char *after = SNAP_BASE
        "OPTIONS=hilite_status: power/<33%/red&bold\n";

    CHECK(update(SNAP_BASE, after, NULL) == 0);
    CHECK(has_line(user, "OPTIONS=hilite_status: power/<33%/red&bold"));
    CHECK(!has_line(user, "OPTIONS=hilite_status: hitpoints/<33%/red&bold"));
}

/* Files: a missing player file reads as empty; merge puts the player's
 * lines after the defaults; write replaces whole. */
static void test_files(void)
{
    char dir[] = "/tmp/userrc_testXXXXXX";
    char defaults[256], userp[256], merged[256];
    char *text = NULL;

    CHECK(mkdtemp(dir) != NULL);
    snprintf(defaults, sizeof defaults, "%s/defaults", dir);
    snprintf(userp, sizeof userp, "%s/user", dir);
    snprintf(merged, sizeof merged, "%s/merged", dir);

    CHECK(ps5_userrc_read(userp, &text) == 1);
    CHECK(text && text[0] == '\0');
    free(text);

    CHECK(ps5_userrc_write(defaults, "OPTIONS=autodig\n") == 0);
    CHECK(ps5_userrc_merge(defaults, userp, merged) == 0);
    CHECK(ps5_userrc_read(merged, &text) == 0);
    CHECK(text && strcmp(text, "OPTIONS=autodig\n") == 0);
    free(text);

    CHECK(ps5_userrc_write(userp, "OPTIONS=!autodig\n") == 0);
    CHECK(ps5_userrc_merge(defaults, userp, merged) == 0);
    CHECK(ps5_userrc_read(merged, &text) == 0);
    /* the default is commented out, so autodig is set once */
    CHECK(text && has_line(text,
                           "# changed by the player: OPTIONS=autodig"));
    CHECK(text && !has_line(text, "OPTIONS=autodig"));
    CHECK(text && has_line(text, "OPTIONS=!autodig"));
    free(text);

    CHECK(ps5_userrc_merge("/nonexistent/defaults", userp, merged) == -1);

    remove(defaults);
    remove(userp);
    remove(merged);
    rmdir(dir);
}

/* A default sharing a line with others: only the changed one comes out,
 * case and '!' ignored; rules and comments pass through. */
static void test_merge_splits_shared_lines(void)
{
    char dir[] = "/tmp/userrc_testXXXXXX";
    char defaults[256], userp[256], merged[256];
    char *text = NULL;

    CHECK(mkdtemp(dir) != NULL);
    snprintf(defaults, sizeof defaults, "%s/defaults", dir);
    snprintf(userp, sizeof userp, "%s/user", dir);
    snprintf(merged, sizeof merged, "%s/merged", dir);
    CHECK(ps5_userrc_write(defaults,
                           "# defaults\n"
                           "OPTIONS=autodig, pushweapon,!implicit_uncursed\n"
                           "OPTIONS=statuslines:3\n"
                           "OPTIONS=hilite_status:gold/always/yellow\n"
                           "MENUCOLOR=\"blessed\"=green\n") == 0);
    CHECK(ps5_userrc_write(userp,
                           "OPTIONS=!PushWeapon\n"
                           "OPTIONS=statuslines:2\n"
                           "OPTIONS=hilite_status:gold/always/red\n") == 0);
    CHECK(ps5_userrc_merge(defaults, userp, merged) == 0);
    CHECK(ps5_userrc_read(merged, &text) == 0);
    CHECK(text && has_line(text, "# defaults"));
    CHECK(text && has_line(text, "OPTIONS=autodig,!implicit_uncursed"));
    CHECK(text && !has_line(text, "OPTIONS=statuslines:3"));
    CHECK(text && has_line(text, "OPTIONS=statuslines:2"));
    CHECK(text && has_line(text, "OPTIONS=hilite_status:gold/always/yellow"));
    CHECK(text && has_line(text, "MENUCOLOR=\"blessed\"=green"));
    CHECK(text && count_lines_with(text, "PushWeapon") == 1);
    free(text);
    remove(defaults);
    remove(userp);
    remove(merged);
    rmdir(dir);
}

#define CASE(fn) { #fn, fn }
static const struct {
    const char *name;
    void (*fn)(void);
} cases[] = {
    CASE(test_nothing_changed),
    CASE(test_boolean_off_then_on),
    CASE(test_compound_changed_twice),
    CASE(test_menucolor_added_then_removed),
    CASE(test_default_rule_removed_is_not_written),
    CASE(test_hand_written_lines_kept),
    CASE(test_change_key_in_group),
    CASE(test_duplicate_key_collapses),
    CASE(test_hilite_status_is_a_list),
    CASE(test_files),
    CASE(test_merge_splits_shared_lines),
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
    free(user);
    printf("verdict=%s cases=%zu\n", failed ? "FAIL" : "PASS", n);
    return failed ? 1 : 0;
}
