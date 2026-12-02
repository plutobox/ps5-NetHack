/* sys/ps5/pad: layers, chords, repeat, long press and latches.  Rules in
 * pad_chord.h. */
#include "pad_chord.h"

#define NO_BUTTON PS5_PAD_BUTTON_COUNT
#define BIT(b) (1u << (unsigned) (b))

static struct ps5_pad_fire none(void)
{
    struct ps5_pad_fire f = { 0, PS5_PAD_LAYER_NONE, PS5_PAD_CROSS, 0, 0 };
    return f;
}

static struct ps5_pad_fire fire(enum ps5_pad_layer layer,
                                enum ps5_pad_button b, int repeat,
                                int is_long)
{
    struct ps5_pad_fire f;

    f.fired = 1;
    f.layer = layer;
    f.button = b;
    f.repeat = repeat;
    f.is_long = is_long;
    return f;
}

static int due(uint32_t now, uint32_t at)
{
    return (int32_t) (now - at) >= 0;
}

static enum ps5_pad_layer layer_of(enum ps5_pad_button b)
{
    return b == PS5_PAD_L1   ? PS5_PAD_LAYER_L1
           : b == PS5_PAD_R1 ? PS5_PAD_LAYER_R1
                             : PS5_PAD_LAYER_NONE;
}

void ps5_pad_chord_reset(struct ps5_pad_chord *c)
{
    int enabled = c->layers_enabled;

    c->held = 0;
    c->latched = 0;
    c->layer = PS5_PAD_LAYER_NONE;
    c->layer_since = 0;
    c->layer_used = 0;
    c->repeat_button = NO_BUTTON;
    c->repeat_layer = PS5_PAD_LAYER_NONE;
    c->repeat_next = 0;
    c->long_button = NO_BUTTON;
    c->long_layer = PS5_PAD_LAYER_NONE;
    c->long_at = 0;
    c->layers_enabled = enabled == 1;
}

void ps5_pad_chord_set_layers(struct ps5_pad_chord *c, int enabled)
{
    c->layers_enabled = enabled != 0;
    if (!c->layers_enabled)
        c->layer = PS5_PAD_LAYER_NONE;
}

struct ps5_pad_fire ps5_pad_chord_press(struct ps5_pad_chord *c,
                                        enum ps5_pad_button b,
                                        enum ps5_pad_press_mode mode,
                                        uint32_t now_ms)
{
    enum ps5_pad_layer layer;

    if ((unsigned) b >= PS5_PAD_BUTTON_COUNT)
        return none();
    c->held |= BIT(b);
    c->latched &= ~BIT(b);

    /* On the map L1 and R1 are pure modifiers; a second shoulder pressed
     * while one is held does nothing. */
    if (c->layers_enabled && layer_of(b) != PS5_PAD_LAYER_NONE) {
        if (c->layer == PS5_PAD_LAYER_NONE) {
            c->layer = layer_of(b);
            c->layer_since = now_ms;
            c->layer_used = 0;
        }
        return none();
    }

    layer = c->layer;
    if (layer != PS5_PAD_LAYER_NONE)
        c->layer_used = 1;
    if (mode == PS5_PAD_PRESS_LONG) {
        c->long_button = b;
        c->long_layer = layer;
        c->long_at = now_ms + PS5_PAD_LONG_PRESS_MS;
        return none();
    }
    if (mode == PS5_PAD_PRESS_REPEAT) {
        c->repeat_button = b;
        c->repeat_layer = layer;
        c->repeat_next = now_ms + PS5_PAD_REPEAT_DELAY_MS;
    }
    return fire(layer, b, 0, 0);
}

struct ps5_pad_fire ps5_pad_chord_press_aimed(struct ps5_pad_chord *c,
                                              enum ps5_pad_button b,
                                              enum ps5_pad_press_mode mode,
                                              int aim_dir, uint32_t now_ms)
{
    enum ps5_pad_layer shown = ps5_pad_chord_radial(c, now_ms);
    struct ps5_pad_fire f;

    if (b != PS5_PAD_CROSS || shown == PS5_PAD_LAYER_NONE || aim_dir < 0
        || aim_dir >= 8)
        return ps5_pad_chord_press(c, b, mode, now_ms);
    /* Cross is held and the layer used (its release fires nothing more);
       what fires is the highlighted slice */
    f = ps5_pad_chord_press(c, b, PS5_PAD_PRESS_ONCE, now_ms);
    f.fired = 1;
    f.layer = shown;
    f.button = ps5_pad_dir_button(aim_dir);
    return f;
}

struct ps5_pad_fire ps5_pad_chord_release(struct ps5_pad_chord *c,
                                          enum ps5_pad_button b, int aim_dir,
                                          uint32_t now_ms)
{
    (void) now_ms;
    if ((unsigned) b >= PS5_PAD_BUTTON_COUNT)
        return none();
    c->held &= ~BIT(b);
    if (c->repeat_button == b)
        c->repeat_button = NO_BUTTON;

    if (c->latched & BIT(b)) { /* it belonged to the previous screen */
        c->latched &= ~BIT(b);
        if (c->long_button == b)
            c->long_button = NO_BUTTON;
        return none();
    }

    if (c->layers_enabled && layer_of(b) != PS5_PAD_LAYER_NONE
        && layer_of(b) == c->layer) {
        enum ps5_pad_layer layer = c->layer;
        int used = c->layer_used;

        c->layer = PS5_PAD_LAYER_NONE;
        if (aim_dir >= 0 && aim_dir < 8 && !used)
            return fire(layer, ps5_pad_dir_button(aim_dir), 0, 0);
        return none();
    }

    if (c->long_button == b) { /* let go before the long press */
        c->long_button = NO_BUTTON;
        return fire(c->long_layer, b, 0, 0);
    }
    return none();
}

struct ps5_pad_fire ps5_pad_chord_poll(struct ps5_pad_chord *c,
                                       uint32_t now_ms)
{
    if (c->long_button != NO_BUTTON && due(now_ms, c->long_at)) {
        enum ps5_pad_button b = c->long_button;

        c->long_button = NO_BUTTON;
        return fire(c->long_layer, b, 0, 1);
    }
    if (c->repeat_button != NO_BUTTON && due(now_ms, c->repeat_next)) {
        c->repeat_next = now_ms + PS5_PAD_REPEAT_RATE_MS;
        return fire(c->repeat_layer, c->repeat_button, 1, 0);
    }
    return none();
}

enum ps5_pad_layer ps5_pad_chord_radial(const struct ps5_pad_chord *c,
                                        uint32_t now_ms)
{
    if (c->layer != PS5_PAD_LAYER_NONE
        && due(now_ms, c->layer_since + PS5_PAD_RADIAL_DELAY_MS))
        return c->layer;
    return PS5_PAD_LAYER_NONE;
}

void ps5_pad_chord_latch(struct ps5_pad_chord *c)
{
    c->latched |= c->held;
    c->repeat_button = NO_BUTTON;
    c->long_button = NO_BUTTON;
    c->layer = PS5_PAD_LAYER_NONE;
}

int ps5_pad_chord_is_held(const struct ps5_pad_chord *c,
                          enum ps5_pad_button b)
{
    return (unsigned) b < PS5_PAD_BUTTON_COUNT && (c->held & BIT(b)) != 0;
}

enum ps5_pad_layer ps5_pad_chord_layer(const struct ps5_pad_chord *c)
{
    return c->layer;
}

static const enum ps5_pad_button dir_buttons[8] = {
    PS5_PAD_TRIANGLE, PS5_PAD_RIGHT, PS5_PAD_CIRCLE, PS5_PAD_DOWN,
    PS5_PAD_CROSS,    PS5_PAD_LEFT,  PS5_PAD_SQUARE, PS5_PAD_UP,
};

enum ps5_pad_button ps5_pad_dir_button(int dir)
{
    return dir_buttons[dir & 7];
}

int ps5_pad_button_dir(enum ps5_pad_button b)
{
    int dir;

    for (dir = 0; dir < 8; dir++)
        if (dir_buttons[dir] == b)
            return dir;
    return -1;
}
