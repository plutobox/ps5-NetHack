/* sys/ps5/pad: the DualSense, wired into the native title.  How it works is
 * in pad.h; the pure parts it drives (bindings, stick, chord, context,
 * slots, dispatch) each have their own file and host tests. */
#include <stdio.h>
#include <string.h>

#include "pad.h"
#include "pad_bindings.h"
#include "pad_chord.h"
#include "pad_default_bindings.h"
#include "pad_stick.h"

#ifdef PS5_SCREENSHOT
#define PAD_LOG 1 /* one log line costs ~70 ms on /data: debug builds only */
#else
#define PAD_LOG 0
#endif

#define BIT(b) (1u << (unsigned) (b))
#define DPAD_BITS (BIT(PS5_PAD_UP) | BIT(PS5_PAD_DOWN) | BIT(PS5_PAD_LEFT) \
                   | BIT(PS5_PAD_RIGHT))
#define OP_QUEUE 16

enum radial_kind {
    RADIAL_NONE,
    RADIAL_PAGES,     /* clicked: Options */
    RADIAL_CONTEXT,   /* the #herecmdmenu menu; held or clicked */
    RADIAL_QUESTION,  /* not drawn: each answer on its button, in the strip */
    RADIAL_DIRECTION  /* held: "In what direction?" raised with R2 down */
};

static struct ps5_pad {
    struct ps5_pad_bindings bindings;
    struct ps5_pad_chord chord;
    struct ps5_pad_stick stick;
    struct ps5_pad_context_stack stack;
    enum ps5_pad_context waited;  /* from the input state, "other" ignored */
    enum ps5_pad_context current; /* the context presses belong to */
    float lx, ly, rx, ry;
    int rstick_dir;               /* right stick octant, -1 centred */
    /* the left stick walking (when it is not aiming) */
    int stick_dir;                /* octant being walked, -1 none */
    int stick_latched;            /* pushed across a change: wait for centre */
    uint32_t stick_next;
    /* d-pad presses wait PS5_PAD_STICK_SETTLE_MS for a second direction:
     * two together are a diagonal (Amphitere synthDiagonals) */
    unsigned dpad_seen;
    int dpad_pending;
    uint32_t dpad_at;
    /* the open radial, other than a layer's */
    enum radial_kind radial;
    int radial_held;
    enum ps5_pad_button radial_button;
    int page, pages;
    struct ps5_pad_radial slices;
    /* menu operations waiting for curses */
    enum ps5_pad_menu_op ops[OP_QUEUE];
    int op_head, op_count;
    int dirty;
    enum ps5_pad_layer shown_layer;
    uint32_t press_time[PS5_PAD_BUTTON_COUNT];
} pad;

/* ---- sending keys to PDCurses ------------------------------------------ */

static void send_keydown(SDL_Keycode sym)
{
    SDL_Event e;

    memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.keysym.sym = sym;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
    SDL_PushEvent(&e);
    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}

/* Return and Escape as key presses; everything else, control characters
 * included, as text, which PDCurses passes through unchanged. */
static void send_char(char c)
{
    SDL_Event e;

    if (c == '\n' || c == '\r') {
        send_keydown(SDLK_RETURN);
        return;
    }
    if (c == '\033') {
        send_keydown(SDLK_ESCAPE);
        return;
    }
    memset(&e, 0, sizeof e);
    e.type = SDL_TEXTINPUT;
    e.text.text[0] = c;
    SDL_PushEvent(&e);
}

static int is_wake_key(void *unused, SDL_Event *e)
{
    (void) unused;
    return !((e->type == SDL_KEYDOWN || e->type == SDL_KEYUP)
             && e->key.keysym.sym == SDLK_F1);
}

static void ops_clear(void)
{
    pad.op_head = pad.op_count = 0;
    SDL_FilterEvents(is_wake_key, NULL); /* drop wake keys still queued */
}

static void ops_push(enum ps5_pad_menu_op op)
{
    if (pad.op_count == OP_QUEUE)
        return;
    pad.ops[(pad.op_head + pad.op_count++) % OP_QUEUE] = op;
    send_keydown(SDLK_F1);
}

enum ps5_pad_menu_op ps5_pad_hook_menu_op_take(void)
{
    enum ps5_pad_menu_op op;

    if (!pad.op_count)
        return PS5_PAD_MENU_NONE;
    op = pad.ops[pad.op_head];
    pad.op_head = (pad.op_head + 1) % OP_QUEUE;
    pad.op_count--;
    return op;
}

/* ---- radials ------------------------------------------------------------ */

static void radial_close(void)
{
    if (pad.radial != RADIAL_NONE)
        pad.dirty = 1;
    pad.radial = RADIAL_NONE;
    pad.radial_held = 0;
}

static void pages_show(int page)
{
    if (ps5_pad_slots_page(&pad.bindings, page, &pad.slices) != 0)
        return;
    pad.page = page;
    pad.dirty = 1;
}

static void pages_open(void)
{
    struct ps5_pad_radial scratch;

    for (pad.pages = 0;
         ps5_pad_slots_page(&pad.bindings, pad.pages, &scratch) == 0;
         pad.pages++)
        ;
    if (!pad.pages)
        return;
    pad.radial = RADIAL_PAGES;
    pad.radial_held = 0;
    pages_show(0);
}

static void direction_open(void)
{
    static const char *const names[8] = { "North", "North-east", "East",
                                          "South-east", "South", "South-west",
                                          "West", "North-west" };
    int dir;

    memset(&pad.slices, 0, sizeof pad.slices);
    snprintf(pad.slices.title, sizeof pad.slices.title, "Direction");
    for (dir = 0; dir < 8; dir++) {
        struct ps5_pad_slot *s = &pad.slices.slots[ps5_pad_dir_button(dir)];

        s->used = 1;
        snprintf(s->label, sizeof s->label, "%s", names[dir]);
        s->key = ps5_pad_dispatch_dir_key(dir, ps5_pad_nh_number_pad());
    }
    pad.radial = RADIAL_DIRECTION;
    pad.radial_held = 1;
    pad.radial_button = PS5_PAD_R2;
    pad.dirty = 1;
}

/* The slice the left stick points at, or NULL. */
static const struct ps5_pad_slot *aimed_slice(void)
{
    const struct ps5_pad_slot *s;

    if (pad.stick.octant < 0)
        return NULL;
    s = &pad.slices.slots[ps5_pad_dir_button(pad.stick.octant)];
    return s->used ? s : NULL;
}

/* ---- contexts ----------------------------------------------------------- */

static enum ps5_pad_context resolve_context(void)
{
    return pad.stack.depth > 0 ? pad.stack.items[pad.stack.depth - 1]
                               : pad.waited;
}

/* A new screen: what was held belongs to the old one (Polypiled's rearm
 * latch); layers only on the map. */
static void context_changed(enum ps5_pad_context to)
{
    if (PAD_LOG)
        printf("pad: context %s\n", ps5_pad_context_name(to));
    pad.current = to;
    ps5_pad_chord_latch(&pad.chord);
    ps5_pad_chord_set_layers(&pad.chord, to == PS5_PAD_CTX_MAP);
    if (pad.stick.octant >= 0)
        pad.stick_latched = 1;
    pad.stick_dir = -1;
    pad.dpad_pending = 0;
    pad.dpad_seen = 0;
    if ((pad.radial == RADIAL_PAGES && to != PS5_PAD_CTX_MAP)
        || (pad.radial == RADIAL_DIRECTION && to != PS5_PAD_CTX_DIRECTION))
        radial_close();
    if (to == PS5_PAD_CTX_DIRECTION && pad.radial == RADIAL_NONE
        && ps5_pad_chord_is_held(&pad.chord, PS5_PAD_R2))
        direction_open();
    pad.dirty = 1;
}

static void context_check(void)
{
    enum ps5_pad_context c = resolve_context();

    if (c != pad.current)
        context_changed(c);
}

void ps5_pad_hook_push(enum ps5_pad_context c)
{
    if (ps5_pad_context_push(&pad.stack, c) != 0)
        printf("pad: context stack full, %s dropped\n",
               ps5_pad_context_name(c));
    context_check();
}

void ps5_pad_hook_pop(enum ps5_pad_context c)
{
    if (ps5_pad_context_pop(&pad.stack, c) != 0 && PAD_LOG)
        printf("pad: pop %s was not on top\n", ps5_pad_context_name(c));
    if ((c == PS5_PAD_CTX_QUESTION && pad.radial == RADIAL_QUESTION)
        || (c == PS5_PAD_CTX_CONTEXT_MENU && pad.radial == RADIAL_CONTEXT))
        radial_close();
    if (c == PS5_PAD_CTX_MENU_ONE || c == PS5_PAD_CTX_MENU_ANY
        || c == PS5_PAD_CTX_TEXT || c == PS5_PAD_CTX_CONTEXT_MENU)
        ops_clear();
    context_check();
}

void ps5_pad_hook_resume(void)
{
    SDL_PumpEvents(); /* the event filter hands the pad's events over */
}

enum ps5_pad_context ps5_pad_hook_question(const char *prompt,
                                           const char *choices, char def)
{
    char inline_choices[PS5_PAD_SLOTS + 1];

    /* "Shall I pick ... for you? [ynaq]": the choices are in the prompt */
    if (!choices && ps5_pad_nh_input() != PS5_PAD_IN_GETDIR
        && ps5_pad_slots_prompt_choices(prompt, inline_choices,
                                        sizeof inline_choices) == 0)
        choices = inline_choices;
    if (!choices) {
        /* "In what direction?": getdir sets its input state, but answering
           through yn_function leaves it set afterwards, so the context is
           pushed here and ends with the prompt */
        enum ps5_pad_context c = ps5_pad_nh_input() == PS5_PAD_IN_GETDIR
                                     ? PS5_PAD_CTX_DIRECTION
                                     : PS5_PAD_CTX_PROMPT;

        ps5_pad_hook_push(c);
        return c;
    }
    if (ps5_pad_slots_question(prompt, choices, def, &pad.slices) == 0) {
        pad.radial = RADIAL_QUESTION;
        pad.radial_held = 0;
        pad.dirty = 1;
        ps5_pad_hook_push(PS5_PAD_CTX_QUESTION);
        return PS5_PAD_CTX_QUESTION;
    }
    ps5_pad_hook_push(PS5_PAD_CTX_PROMPT);
    return PS5_PAD_CTX_PROMPT;
}

int ps5_pad_hook_menu(const char *const *labels, const char *selectors,
                      int n)
{
    int item_actions = ps5_pad_context_radial_next == PS5_PAD_ITEM_ACTION_RADIAL;

    if (!ps5_pad_context_radial_next)
        return 0;
    ps5_pad_context_radial_next = 0;
    if (n == 1 && selectors[0]) {
        /* one thing to do here: do it, no radial to choose from */
        send_char(selectors[0]);
        return 1;
    }
    if (ps5_pad_slots_menu(labels, selectors, n, &pad.slices) != 0)
        return 0;
    pad.radial = RADIAL_CONTEXT;
    /* opened while Cross is still down: choose on its release */
    pad.radial_held = !item_actions
                      && ps5_pad_chord_is_held(&pad.chord, PS5_PAD_CROSS);
    pad.radial_button = PS5_PAD_CROSS;
    pad.dirty = 1;
    return 1;
}

/* ---- running a binding -------------------------------------------------- */

static int is_pad_action(const struct ps5_pad_action *a, const char *name)
{
    return a->kind == PS5_PAD_ACT_PAD && strcmp(a->arg, name) == 0;
}

static enum ps5_pad_press_mode press_mode(const struct ps5_pad_binding *b)
{
    static const char *const repeating[] = { "move", "focus_up", "focus_down",
                                             "page_prev", "page_next" };
    size_t i;

    if (!b)
        return PS5_PAD_PRESS_ONCE;
    if (b->has_long)
        return PS5_PAD_PRESS_LONG;
    for (i = 0; i < sizeof repeating / sizeof repeating[0]; i++)
        if (is_pad_action(&b->action, repeating[i]))
            return PS5_PAD_PRESS_REPEAT;
    return PS5_PAD_PRESS_ONCE;
}

static void run_action(const struct ps5_pad_action *a,
                       enum ps5_pad_context ctx, int move_dir, int full)
{
    struct ps5_pad_out out;
    int i;

    if (ctx == PS5_PAD_CTX_POSITION && is_pad_action(a, "inspect")) {
        char key = ps5_pad_nh_inspect_key();

        if (key) {
            pad.waited = PS5_PAD_CTX_MAP;
            send_char(key);
            context_check();
        }
        return;
    }

    ps5_pad_dispatch(a, ctx, move_dir, full,
                     ps5_pad_chord_is_held(&pad.chord, PS5_PAD_L2),
                     pad.rstick_dir, ps5_pad_nh_resolve,
                     ps5_pad_nh_number_pad(), &out);
    if (PAD_LOG)
        printf("pad: %s %s:%s -> %d key(s)%s\n", ps5_pad_context_name(ctx),
               a->kind == PS5_PAD_ACT_CMD   ? "cmd"
               : a->kind == PS5_PAD_ACT_KEY ? "key"
                                            : "pad",
               a->arg, out.nkeys, out.here_trim ? ", trimmed" : "");
    if (out.nkeys)
        ps5_pad_here_trim = out.here_trim;
    if (ctx == PS5_PAD_CTX_POSITION && out.nkeys
        && strchr(".,;:\033", out.keys[out.nkeys - 1]))
        pad.waited = PS5_PAD_CTX_MAP; /* the pick ends getpos */
    if (out.open_pages)
        pages_open();
    if (out.menu_op != PS5_PAD_MENU_NONE)
        ops_push(out.menu_op);
    for (i = 0; i < out.nkeys; i++)
        send_char(out.keys[i]);
    context_check();
}

/* The move binding of this context (the d-pad's up carries it), run for a
 * direction from the d-pad or the stick. */
static void run_move(int dir, int full)
{
    const struct ps5_pad_binding *b = ps5_pad_bindings_find(
        &pad.bindings, pad.current, PS5_PAD_LAYER_NONE, PS5_PAD_UP);

    if (dir >= 0 && b && is_pad_action(&b->action, "move"))
        run_action(&b->action, pad.current, dir, full);
}

static void fire(struct ps5_pad_fire f, uint32_t now)
{
    const struct ps5_pad_binding *b;
    const struct ps5_pad_action *a;

    if (!f.fired)
        return;
    b = ps5_pad_bindings_find(&pad.bindings, pad.current, f.layer, f.button);
    if (!b)
        return;
    a = f.is_long ? &b->long_action : &b->action;
    if (is_pad_action(a, "move") && (BIT(f.button) & DPAD_BITS)) {
        if (f.repeat) {
            run_move(ps5_pad_dispatch_dir(pad.chord.held & DPAD_BITS), 0);
        } else { /* wait for a second direction */
            pad.dpad_seen |= BIT(f.button) | (pad.chord.held & DPAD_BITS);
            if (!pad.dpad_pending) {
                pad.dpad_pending = 1;
                pad.dpad_at = now + PS5_PAD_STICK_SETTLE_MS;
            }
        }
        return;
    }
    run_action(a, pad.current, -1, 0);
}

/* ---- the left stick ----------------------------------------------------- */

static int stick_aims(void)
{
    return ps5_pad_chord_layer(&pad.chord) != PS5_PAD_LAYER_NONE
           || (pad.radial != RADIAL_NONE && pad.radial != RADIAL_QUESTION);
}

static void stick_move(int dir, int full)
{
    static const enum ps5_pad_button cardinal[8] = {
        PS5_PAD_UP,   PS5_PAD_UP,   PS5_PAD_RIGHT, PS5_PAD_DOWN,
        PS5_PAD_DOWN, PS5_PAD_DOWN, PS5_PAD_LEFT,  PS5_PAD_UP,
    };
    const struct ps5_pad_binding *b = ps5_pad_bindings_find(
        &pad.bindings, pad.current, PS5_PAD_LAYER_NONE, cardinal[dir]);

    if (!b)
        return;
    if (is_pad_action(&b->action, "move"))
        run_action(&b->action, pad.current, dir, full);
    else if (dir % 2 == 0) /* menus: the cardinal directions only */
        run_action(&b->action, pad.current, -1, 0);
}

static void stick_event(struct ps5_pad_stick_event ev, uint32_t now)
{
    if (!ev.changed)
        return;
    if (ev.octant < 0) { /* centred: nothing walks, nothing stays latched */
        pad.stick_dir = -1;
        pad.stick_latched = 0;
        pad.dirty |= stick_aims();
        return;
    }
    if (stick_aims()) {
        pad.stick_dir = -1;
        pad.dirty = 1;
        return;
    }
    if (pad.stick_latched)
        return;
    pad.stick_dir = ev.octant;
    pad.stick_next = now + PS5_PAD_REPEAT_DELAY_MS;
    stick_move(ev.octant, ev.full);
}

/* ---- presses ------------------------------------------------------------ */

static void send_slice(const struct ps5_pad_slot *s)
{
    if (s && s->key)
        send_char(s->key);
}

/* Cross confirms the aimed slice. A context radial also accepts its
 * labeled shortcuts, including while the opening button is held. */
static void clicked_press(enum ps5_pad_button button)
{
    const struct ps5_pad_slot *aimed = aimed_slice();

    switch (pad.radial) {
    case RADIAL_PAGES:
        if (button == PS5_PAD_CROSS && aimed) {
            const struct ps5_pad_binding *row = NULL;
            int i;

            for (i = 0; i < pad.bindings.count; i++) {
                const struct ps5_pad_binding *r = &pad.bindings.rows[i];

                if (r->context == PS5_PAD_CTX_PAGES && r->page == pad.page
                    && r->button == ps5_pad_dir_button(pad.stick.octant))
                    row = r;
            }
            radial_close();
            pad.stick_latched = 1;
            if (row)
                run_action(&row->action, PS5_PAD_CTX_MAP, -1, 0);
        } else if (button == PS5_PAD_CIRCLE) {
            radial_close();
        } else if (button == PS5_PAD_L1 || button == PS5_PAD_R1) {
            pages_show((pad.page + (button == PS5_PAD_R1 ? 1 : pad.pages - 1))
                       % pad.pages);
        }
        break;
    case RADIAL_QUESTION: /* each answer's own button; Circle else cancels */
        if (button < PS5_PAD_SLOTS && pad.slices.slots[button].used)
            send_slice(&pad.slices.slots[button]);
        else if (button == PS5_PAD_CIRCLE)
            send_char('\033');
        break;
    case RADIAL_CONTEXT: {
        const struct ps5_pad_slot *slot = NULL;

        if (button == PS5_PAD_CROSS && aimed)
            slot = aimed;
        else if (button < PS5_PAD_SLOTS && pad.slices.slots[button].used)
            slot = &pad.slices.slots[button];
        if (slot && slot->key)
            send_slice(slot);
        else if (button == PS5_PAD_CIRCLE)
            send_char('\033');
        else
            break;
        radial_close();
        pad.stick_latched = pad.stick.octant >= 0;
        break;
    }
    case RADIAL_DIRECTION: /* the d-pad and L1/R1 answer as bound */
        if (button == PS5_PAD_CROSS)
            send_char(aimed ? aimed->key : '.');
        else if (button == PS5_PAD_CIRCLE)
            send_char('\033');
        break;
    default:
        break;
    }
}

static void press(enum ps5_pad_button button, uint32_t now)
{
    enum ps5_pad_layer layer = PS5_PAD_LAYER_NONE;
    const struct ps5_pad_binding *b;

    pad.press_time[button] = now;
    context_check();
    if (pad.radial == RADIAL_CONTEXT
        || (pad.radial != RADIAL_NONE && !pad.radial_held
            && (pad.radial != RADIAL_DIRECTION || button == PS5_PAD_CROSS
                || button == PS5_PAD_CIRCLE))) {
        clicked_press(button);
        return;
    }
    if (pad.current == PS5_PAD_CTX_MAP)
        layer = ps5_pad_chord_layer(&pad.chord);
    b = ps5_pad_bindings_find(&pad.bindings, pad.current, layer, button);
    fire(ps5_pad_chord_press_aimed(&pad.chord, button, press_mode(b),
                                   pad.stick.octant, now),
         now);
    if (ps5_pad_chord_layer(&pad.chord) != layer)
        pad.dirty = 1;
}

static void release(enum ps5_pad_button button, uint32_t now)
{
    enum ps5_pad_layer before = ps5_pad_chord_layer(&pad.chord);

    if (pad.radial != RADIAL_NONE && pad.radial_held
        && button == pad.radial_button) {
        const struct ps5_pad_slot *aimed = aimed_slice();

        if (!aimed && (int32_t) (now - pad.press_time[button])
                          < PS5_PAD_RADIAL_DELAY_MS) {
            /* a tap (the radial opened before it ended): the radial stays,
               chosen with the stick and Cross */
            pad.radial_held = 0;
            pad.dirty = 1;
            (void) ps5_pad_chord_release(&pad.chord, button, -1, now);
            return;
        }
        if (aimed)
            send_slice(aimed);
        else
            send_char('\033'); /* held and released centred: cancelled */
        radial_close();
        pad.stick_latched = pad.stick.octant >= 0;
        (void) ps5_pad_chord_release(&pad.chord, button, -1, now);
        return;
    }
    fire(ps5_pad_chord_release(&pad.chord, button, pad.stick.octant, now),
         now);
    if (before != PS5_PAD_LAYER_NONE
        && ps5_pad_chord_layer(&pad.chord) == PS5_PAD_LAYER_NONE) {
        pad.dirty = 1;
        pad.stick_latched = pad.stick.octant >= 0; /* it was aiming */
    }
}

/* ---- SDL events --------------------------------------------------------- */

/* SDL's PS5 joystick: 17 buttons (sys/ps5/README.md).  Index 5 is Create,
 * which the console keeps for captures: never read. */
static int button_from_sdl(int index)
{
    static const int map[17] = {
        PS5_PAD_CROSS, PS5_PAD_CIRCLE, PS5_PAD_SQUARE, PS5_PAD_TRIANGLE,
        PS5_PAD_TOUCHPAD, -1 /* Create */, PS5_PAD_OPTIONS, PS5_PAD_L3,
        PS5_PAD_R3, PS5_PAD_L1, PS5_PAD_R1, PS5_PAD_UP, PS5_PAD_DOWN,
        PS5_PAD_LEFT, PS5_PAD_RIGHT, PS5_PAD_L2, PS5_PAD_R2,
    };

    return index >= 0 && index < 17 ? map[index] : -1;
}

int ps5_pad_handle_event(const SDL_Event *e)
{
    return ps5_pad_handle_event_at(e, SDL_GetTicks());
}

int ps5_pad_handle_event_at(const SDL_Event *e, uint32_t now)
{
    int b;

    switch (e->type) {
    case SDL_JOYDEVICEADDED:
        SDL_JoystickOpen(e->jdevice.which);
        return 1;
    case SDL_JOYDEVICEREMOVED:
        /* (not closed here: the filter can run while SDL walks its list) */
        ps5_pad_reset();
        return 1;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
        b = button_from_sdl(e->jbutton.button);
        if (b < 0)
            return 1;
        if (e->type == SDL_JOYBUTTONDOWN)
            press((enum ps5_pad_button) b, now);
        else
            release((enum ps5_pad_button) b, now);
        return 1;
    case SDL_JOYAXISMOTION: {
        float v = e->jaxis.value / 32767.0f;

        switch (e->jaxis.axis) {
        case 0:
        case 1:
            if (e->jaxis.axis == 0)
                pad.lx = v;
            else
                pad.ly = v;
            context_check();
            stick_event(ps5_pad_stick_update(&pad.stick, pad.lx, pad.ly, now),
                        now);
            break;
        case 2:
        case 3:
            if (e->jaxis.axis == 2)
                pad.rx = v;
            else
                pad.ry = v;
            pad.rstick_dir = ps5_pad_rstick_dir(pad.rx, pad.ry);
            break;
        default: /* 4, 5: the triggers, which also arrive as buttons */
            break;
        }
        return 1;
    }
    case SDL_JOYHATMOTION: /* the d-pad arrives as buttons too */
    case SDL_JOYBALLMOTION:
        return 1;
    default:
        return 0;
    }
}

void ps5_pad_poll(uint32_t now)
{
    enum ps5_pad_input in = ps5_pad_nh_input();

    /* getdir is pushed by its prompt (ps5_pad_hook_question); "other" and
       a getdir left over from an answered prompt are ignored */
    if (in == PS5_PAD_IN_COMMAND)
        pad.waited = PS5_PAD_CTX_MAP;
    else if (in == PS5_PAD_IN_GETPOS)
        pad.waited = PS5_PAD_CTX_POSITION;
    context_check();
    stick_event(ps5_pad_stick_poll(&pad.stick, now), now);
    if (pad.dpad_pending && (int32_t) (now - pad.dpad_at) >= 0) {
        unsigned seen = pad.dpad_seen | (pad.chord.held & DPAD_BITS);

        pad.dpad_pending = 0;
        pad.dpad_seen = 0;
        run_move(ps5_pad_dispatch_dir(seen), 0);
    }
    fire(ps5_pad_chord_poll(&pad.chord, now), now);
    if (pad.stick_dir >= 0 && (int32_t) (now - pad.stick_next) >= 0) {
        pad.stick_next = now + PS5_PAD_REPEAT_RATE_MS;
        stick_move(pad.stick_dir, pad.stick.full);
    }
    if (ps5_pad_chord_radial(&pad.chord, now) != pad.shown_layer) {
        pad.shown_layer = ps5_pad_chord_radial(&pad.chord, now);
        pad.dirty = 1;
    }
}

void ps5_pad_reset(void)
{
    ps5_pad_chord_reset(&pad.chord);
    ps5_pad_stick_reset(&pad.stick);
    pad.lx = pad.ly = pad.rx = pad.ry = 0;
    pad.rstick_dir = -1;
    pad.stick_dir = -1;
    pad.stick_latched = 0;
    pad.dpad_pending = 0;
    pad.dpad_seen = 0;
    if (pad.radial == RADIAL_PAGES || pad.radial == RADIAL_DIRECTION)
        radial_close();
    pad.radial_held = 0;
    pad.dirty = 1;
}

static int load_bindings(const char *path)
{
    static char text[32768];
    char err[128];
    FILE *fp = fopen(path, "r");
    size_t n;

    if (!fp) {
        printf("pad: no %s, using built-in bindings\n", path);
        return -1;
    }
    n = fread(text, 1, sizeof text - 1, fp);
    fclose(fp);
    text[n] = '\0';
    if (ps5_pad_bindings_parse(&pad.bindings, text, err, sizeof err) != 0) {
        printf("pad: %s: %s, using built-in bindings\n", path, err);
        return -1;
    }
    return 0;
}

void ps5_pad_init(void)
{
    char err[128];

    memset(&pad, 0, sizeof pad);
    pad.waited = PS5_PAD_CTX_MAP;
    pad.current = PS5_PAD_CTX_COUNT; /* the first check sets it */
    ps5_pad_reset();
    if (load_bindings("/app0/padbindings.txt") != 0
        && ps5_pad_bindings_parse(&pad.bindings, ps5_pad_default_bindings,
                                  err, sizeof err) != 0)
        printf("pad: built-in bindings rejected: %s\n", err);
    context_check();
}

/* ---- what the overlay shows -------------------------------------------- */

void ps5_pad_view_get(struct ps5_pad_view *v, uint32_t now)
{
    enum ps5_pad_layer shown = ps5_pad_chord_radial(&pad.chord, now);

    memset(v, 0, sizeof *v);
    v->context = pad.current;
    v->layer = ps5_pad_chord_layer(&pad.chord);
    v->aim = pad.stick.octant;
    v->page = pad.page;
    v->pages = pad.pages;
    if (pad.radial == RADIAL_QUESTION) {
        v->question = 1; /* not drawn as a radial: the strip lists it */
        v->radial = pad.slices;
    } else if (pad.radial != RADIAL_NONE) {
        v->radial_open = 1;
        v->radial_held = pad.radial_held;
        v->radial = pad.slices;
    } else if (shown != PS5_PAD_LAYER_NONE) {
        v->radial_open = 1;
        v->radial_held = 1;
        ps5_pad_slots_layer(&pad.bindings, shown, &v->radial);
    }
}

const struct ps5_pad_bindings *ps5_pad_bindings_get(void)
{
    return &pad.bindings;
}

int ps5_pad_overlay_dirty(void)
{
    int d = pad.dirty;

    pad.dirty = 0;
    return d;
}
