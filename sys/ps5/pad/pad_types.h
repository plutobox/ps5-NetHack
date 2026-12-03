/* sys/ps5/pad: the DualSense controller module of the native PS5 title.
 *
 * Shared types and constants.  The design follows three projects that
 * already solved gamepad NetHack, not the port's earlier homemade layer:
 *   Amphitere (Android, NetHack 5.0) - per-context binding tables, chord
 *     tracker, context stack, stick normalizer, bindings as data;
 *   GnollHack (NetHack 3 fork) - shoulder layers, radials, menu, getpos and
 *     hint-strip rules, repeat and long-press timing;
 *   Polypiled (NetHack 5.0 web front end) - rearm latches, run modifier,
 *     sending commands by name.
 * See docs/superpowers/specs/2026-11-30-ps5-controller-design.md.
 *
 * The Create button is deliberately absent from enum ps5_pad_button: the
 * console keeps it for captures, and the pad module never reads it. */
#ifndef PS5_PAD_TYPES_H
#define PS5_PAD_TYPES_H

#include <stdint.h>

/* Timing and thresholds, each from its reference. */
#define PS5_PAD_RADIAL_DELAY_MS 250   /* owner's choice */
#define PS5_PAD_REPEAT_DELAY_MS 400   /* GnollHack: 0.4 s, then ... */
#define PS5_PAD_REPEAT_RATE_MS 90     /* ... every 0.09 s */
#define PS5_PAD_LONG_PRESS_MS 500     /* GnollHack: a long press is 0.5 s */
#define PS5_PAD_STICK_ENTER 0.40f     /* Amphitere AxisNormalizer LSTICK_ENTER_MAG */
#define PS5_PAD_STICK_EXIT 0.25f      /* Amphitere LSTICK_EXIT_MAG */
#define PS5_PAD_STICK_HYSTERESIS (3.14159265358979323846 / 24.0) /* Amphitere */
#define PS5_PAD_STICK_SETTLE_MS 50    /* Amphitere GamepadDispatcher STICK_SETTLE_MS */
#define PS5_PAD_RSTICK_DEADZONE 0.30f /* Amphitere STICK_DEADZONE */
#define PS5_PAD_STICK_FULL 0.90f      /* plan's call: GnollHack "full push" */

/* The buttons the module reads.  The first eight are the radial slots, in
 * slot order; ps5_pad_button_dir() gives each its compass direction. */
enum ps5_pad_button {
    PS5_PAD_CROSS,
    PS5_PAD_CIRCLE,
    PS5_PAD_SQUARE,
    PS5_PAD_TRIANGLE,
    PS5_PAD_UP,
    PS5_PAD_DOWN,
    PS5_PAD_LEFT,
    PS5_PAD_RIGHT,
    PS5_PAD_L1,
    PS5_PAD_R1,
    PS5_PAD_L2,
    PS5_PAD_R2,
    PS5_PAD_L3,
    PS5_PAD_R3,
    PS5_PAD_TOUCHPAD,
    PS5_PAD_OPTIONS,
    PS5_PAD_BUTTON_COUNT
};

/* GnollHack's shoulder layers: held, L1 or R1 changes what the slot
 * buttons do on the map. */
enum ps5_pad_layer { PS5_PAD_LAYER_NONE, PS5_PAD_LAYER_L1, PS5_PAD_LAYER_R1 };

/* What the pad is driving (Amphitere UiContext, reduced to what curses
 * shows).  PROMPT is a single-key prompt not shown as a question radial. */
enum ps5_pad_context {
    PS5_PAD_CTX_MAP,
    PS5_PAD_CTX_PAGES,
    PS5_PAD_CTX_CONTEXT_MENU,
    PS5_PAD_CTX_MENU_ONE,
    PS5_PAD_CTX_MENU_ANY,
    PS5_PAD_CTX_TEXT,
    PS5_PAD_CTX_QUESTION,
    PS5_PAD_CTX_PROMPT,
    PS5_PAD_CTX_DIRECTION,
    PS5_PAD_CTX_POSITION,
    PS5_PAD_CTX_MORE,
    PS5_PAD_CTX_GETLINE,
    PS5_PAD_CTX_QUICK_LEFT,
    PS5_PAD_CTX_QUICK_RIGHT,
    PS5_PAD_CTX_COUNT
};

enum ps5_pad_action_kind {
    PS5_PAD_ACT_CMD, /* a NetHack extended command, by name */
    PS5_PAD_ACT_KEY, /* literal keys */
    PS5_PAD_ACT_PAD  /* an action of the pad module itself */
};

struct ps5_pad_action {
    enum ps5_pad_action_kind kind;
    char arg[32];
};

/* One row of padbindings.txt (Amphitere KeyBinding). */
struct ps5_pad_binding {
    enum ps5_pad_context context;
    enum ps5_pad_layer layer;
    enum ps5_pad_button button;
    struct ps5_pad_action action;
    struct ps5_pad_action long_action; /* fired at PS5_PAD_LONG_PRESS_MS */
    int has_long;
    char label[24];
    char group[16];
    int page; /* pages rows: page number; -1 otherwise */
};

#define PS5_PAD_MAX_BINDINGS 256

struct ps5_pad_bindings {
    struct ps5_pad_binding rows[PS5_PAD_MAX_BINDINGS];
    int count;
};

#endif /* PS5_PAD_TYPES_H */
