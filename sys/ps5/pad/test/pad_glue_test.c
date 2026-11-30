/* Host tests for sys/ps5/pad/pad.c: the glue, built against the PC's SDL2
 * with NetHack's side stubbed.  Joystick events go in with chosen times;
 * the keys pad.c sends PDCurses are read back from SDL's queue.  The cases
 * are the traces found in review: a tap of R2 or Cross while their radial
 * opens, a direction prompt that ends, the stick held into a radial, and
 * presses made while the system keyboard was open.
 *
 * `make -C sys/ps5/pad test` prints PASS or FAIL per case and a verdict. */
#include <stdio.h>
#include <string.h>

#include "pad.h"

/* ---- NetHack's side, stubbed --------------------------------------- */

int ps5_pad_here_trim;
int ps5_pad_context_radial_next;
static enum ps5_pad_input stub_input = PS5_PAD_IN_COMMAND;

int ps5_pad_nh_resolve(const char *ecname, char *key)
{
    static const struct {
        const char *name;
        char key;
    } keys[] = { { "eat", 'e' },    { "fire", 'f' },     { "run", 'G' },
                 { "pickup", ',' }, { "search", 's' },   { "inventory", 'i' },
                 { "apply", 'a' },  { "throw", 't' } };
    size_t i;

    for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (strcmp(keys[i].name, ecname) == 0) {
            *key = keys[i].key;
            return 1;
        }
    return 0;
}

enum ps5_pad_input ps5_pad_nh_input(void)
{
    return stub_input;
}

int ps5_pad_nh_number_pad(void)
{
    return 0;
}

/* ---- the harness ---------------------------------------------------- */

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

/* SDL's joystick button numbers (sys/ps5/README.md) */
enum { J_CROSS = 0, J_CIRCLE = 1, J_SQUARE = 2, J_TRIANGLE = 3, J_L1 = 9,
       J_R1 = 10, J_UP = 11, J_DOWN = 12, J_LEFT = 13, J_RIGHT = 14,
       J_L2 = 15, J_R2 = 16 };

static void button(int sdl, int down, uint32_t t)
{
    SDL_Event e;

    memset(&e, 0, sizeof e);
    e.type = down ? SDL_JOYBUTTONDOWN : SDL_JOYBUTTONUP;
    e.jbutton.button = (Uint8) sdl;
    (void) ps5_pad_handle_event_at(&e, t);
}

/* The left stick to direction dir (0 north .. 7), or centred (-1). */
static void stick(int dir, uint32_t t)
{
    static const int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    SDL_Event e;

    memset(&e, 0, sizeof e);
    e.type = SDL_JOYAXISMOTION;
    e.jaxis.axis = 0;
    e.jaxis.value = (Sint16) (dir < 0 ? 0 : dx[dir] * 26000);
    (void) ps5_pad_handle_event_at(&e, t);
    e.jaxis.axis = 1;
    e.jaxis.value = (Sint16) (dir < 0 ? 0 : dy[dir] * 26000);
    (void) ps5_pad_handle_event_at(&e, t);
}

/* The keys sent since the last call: Return '\n', Escape '\033', the menu
 * wake key '~', anything else as typed. */
static const char *keys(void)
{
    static char out[256];
    SDL_Event e;
    size_t n = 0;

    while (SDL_PollEvent(&e) && n + 1 < sizeof out) {
        if (e.type == SDL_TEXTINPUT)
            out[n++] = e.text.text[0];
        else if (e.type == SDL_KEYDOWN)
            out[n++] = e.key.keysym.sym == SDLK_RETURN   ? '\n'
                       : e.key.keysym.sym == SDLK_ESCAPE ? '\033'
                       : e.key.keysym.sym == SDLK_F1     ? '~'
                                                         : '?';
    }
    out[n] = '\0';
    return out;
}

static struct ps5_pad_view view_at(uint32_t t)
{
    struct ps5_pad_view v;

    ps5_pad_view_get(&v, t);
    return v;
}

/* A fresh pad on the map. */
static void fresh(void)
{
    stub_input = PS5_PAD_IN_COMMAND;
    ps5_pad_context_radial_next = 0;
    ps5_pad_init();
    ps5_pad_poll(0);
    (void) keys();
}

/* ---- the cases ------------------------------------------------------ */

/* Fire with a tap of R2, then the direction on the d-pad (review C1). */
static void test_glue_r2_tap_then_dpad_fires(void)
{
    fresh();
    button(J_R2, 1, 10);
    CHECK(strcmp(keys(), "f") == 0);
    stub_input = PS5_PAD_IN_GETDIR; /* "In what direction?" */
    CHECK(ps5_pad_hook_question("In what direction?", NULL, '\0')
          == PS5_PAD_CTX_DIRECTION);
    ps5_pad_poll(20);
    button(J_R2, 0, 110); /* a tap: let go before the radial delay */
    CHECK(strchr(keys(), '\033') == NULL);
    button(J_RIGHT, 1, 200);
    button(J_RIGHT, 0, 230);
    ps5_pad_poll(260);
    CHECK(strcmp(keys(), "l") == 0);
}

/* Fire held: R2 down, aim, let go (spec: the held direction radial). */
static void test_glue_r2_hold_aim_release_fires(void)
{
    fresh();
    button(J_R2, 1, 10);
    (void) keys();
    stub_input = PS5_PAD_IN_GETDIR;
    (void) ps5_pad_hook_question("In what direction?", NULL, '\0');
    ps5_pad_poll(20);
    stick(2, 300);
    ps5_pad_poll(360);
    CHECK(keys()[0] == '\0'); /* aiming, not answering */
    button(J_R2, 0, 400);
    CHECK(strcmp(keys(), "l") == 0);
}

/* Fire held and let go centred: cancelled. */
static void test_glue_r2_hold_centred_cancels(void)
{
    fresh();
    button(J_R2, 1, 10);
    (void) keys();
    stub_input = PS5_PAD_IN_GETDIR;
    (void) ps5_pad_hook_question("In what direction?", NULL, '\0');
    ps5_pad_poll(20);
    button(J_R2, 0, 600);
    CHECK(strcmp(keys(), "\033") == 0);
}

/* Act here with a tap of Cross: the context radial stays, clicked (C1). */
static void test_glue_cross_tap_context_radial_stays(void)
{
    static const char *const labels[2] = { "Go up", "Look here" };
    struct ps5_pad_view v;

    fresh();
    button(J_CROSS, 1, 10);
    CHECK(strcmp(keys(), "#herecmdmenu\n") == 0);
    CHECK(ps5_pad_here_trim == 1);
    ps5_pad_context_radial_next = 1; /* src/cmd.c, before its menu */
    CHECK(ps5_pad_hook_menu(labels, "ab", 2) == 1);
    ps5_pad_hook_push(PS5_PAD_CTX_CONTEXT_MENU);
    button(J_CROSS, 0, 100);
    CHECK(keys()[0] == '\0');
    v = view_at(110);
    CHECK(v.radial_open && !v.radial_held);
    stick(4, 200); /* south: Cross's slice, the first entry */
    ps5_pad_poll(260);
    button(J_CROSS, 1, 300);
    CHECK(strcmp(keys(), "a") == 0);
}

/* Act here held: aim and let go chooses (spec: the held context radial). */
static void test_glue_cross_hold_aim_release_chooses(void)
{
    static const char *const labels[2] = { "Go up", "Look here" };

    fresh();
    button(J_CROSS, 1, 10);
    (void) keys();
    ps5_pad_context_radial_next = 1;
    (void) ps5_pad_hook_menu(labels, "ab", 2);
    ps5_pad_hook_push(PS5_PAD_CTX_CONTEXT_MENU);
    stick(6, 300); /* west: Square's slice, the second entry */
    ps5_pad_poll(360);
    button(J_CROSS, 0, 400);
    CHECK(strcmp(keys(), "b") == 0);
}

/* The direction prompt ends with its answer: R2 let go afterwards sends no
 * Escape, and a d-pad still held does not repeat (review I1). */
static void test_glue_direction_ends_with_prompt(void)
{
    enum ps5_pad_context pushed;

    fresh();
    button(J_R2, 1, 10);
    (void) keys();
    stub_input = PS5_PAD_IN_GETDIR;
    pushed = ps5_pad_hook_question("In what direction?", NULL, '\0');
    ps5_pad_poll(20);
    button(J_RIGHT, 1, 100); /* answered with the d-pad, R2 still down */
    ps5_pad_poll(160);
    CHECK(strcmp(keys(), "l") == 0);
    if (pushed != PS5_PAD_CTX_COUNT)
        ps5_pad_hook_pop(pushed);
    /* NetHack leaves input_state at getdir after yn_function answers */
    ps5_pad_poll(200);
    button(J_R2, 0, 300);
    ps5_pad_poll(1200);
    CHECK(keys()[0] == '\0');
    CHECK(view_at(1200).context == PS5_PAD_CTX_MAP);
}

/* Walking into a question, answering it, walking on: the first push after
 * the radial closes walks (review I2). */
static void test_glue_stick_unlatches_inside_radial(void)
{
    fresh();
    stick(0, 0);
    ps5_pad_poll(60);
    CHECK(strcmp(keys(), "k") == 0);
    CHECK(ps5_pad_hook_question("Really attack?", "yn", 'n')
          == PS5_PAD_CTX_QUESTION);
    stick(-1, 100);
    button(J_TRIANGLE, 1, 150);
    CHECK(strcmp(keys(), "y") == 0);
    button(J_TRIANGLE, 0, 170);
    ps5_pad_hook_pop(PS5_PAD_CTX_QUESTION);
    stick(0, 300);
    ps5_pad_poll(360);
    CHECK(strcmp(keys(), "k") == 0);
}

/* Presses made while the system keyboard was open are caught up before its
 * prompt closes, and do nothing afterwards (review I3). */
static void test_glue_keyboard_presses_swallowed(void)
{
    fresh();
    ps5_pad_hook_push(PS5_PAD_CTX_GETLINE);
    button(J_CROSS, 1, 50); /* the keyboard's own confirm, seen late */
    ps5_pad_hook_resume();
    ps5_pad_hook_pop(PS5_PAD_CTX_GETLINE);
    button(J_CROSS, 0, 100);
    CHECK(keys()[0] == '\0');
}

/* Picking a spot ends with the pick: the d-pad then walks on the map. */
static void test_glue_position_ends_on_select(void)
{
    fresh();
    stub_input = PS5_PAD_IN_GETPOS;
    ps5_pad_poll(10);
    CHECK(view_at(10).context == PS5_PAD_CTX_POSITION);
    button(J_CROSS, 1, 20);
    CHECK(strcmp(keys(), ".") == 0);
    button(J_CROSS, 0, 40);
    stub_input = PS5_PAD_IN_OTHER; /* travelling */
    ps5_pad_poll(60);
    CHECK(view_at(60).context == PS5_PAD_CTX_MAP);
}

/* ---- runner ---------------------------------------------------------- */

struct test_case {
    const char *name;
    void (*fn)(void);
};

#define CASE(f) { #f, f }
static const struct test_case cases[] = {
    CASE(test_glue_r2_tap_then_dpad_fires),
    CASE(test_glue_r2_hold_aim_release_fires),
    CASE(test_glue_r2_hold_centred_cancels),
    CASE(test_glue_cross_tap_context_radial_stays),
    CASE(test_glue_cross_hold_aim_release_chooses),
    CASE(test_glue_direction_ends_with_prompt),
    CASE(test_glue_stick_unlatches_inside_radial),
    CASE(test_glue_keyboard_presses_swallowed),
    CASE(test_glue_position_ends_on_select),
};

int main(void)
{
    int failed = 0;
    size_t i, n = sizeof cases / sizeof cases[0];

    if (SDL_Init(SDL_INIT_EVENTS) != 0) {
        printf("verdict=FAIL cases=0 (SDL_Init: %s)\n", SDL_GetError());
        return 1;
    }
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
    SDL_Quit();
    return failed ? 1 : 0;
}
