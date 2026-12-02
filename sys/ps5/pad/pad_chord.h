/* sys/ps5/pad: buttons into fired bindings - layers, chords, repeat, long
 * press and rearm latches.
 *
 * Ported from Amphitere's ChordTracker: a binding fires on press, not
 * release; a pure modifier (here L1 and R1 on the map) is swallowed; a held
 * repeat re-fires the binding captured at the press, even if the modifier
 * has since been let go.  GnollHack gives the shoulder layers, the repeat
 * timing (0.4 s, then every 0.09 s) and the 0.5 s long press.  Polypiled's
 * rearm latch (applyControllerConfirmRearmLatch) keeps a press that belonged
 * to one screen from acting on the next: after ps5_pad_chord_latch() a held
 * button stops repeating, its release is swallowed, and it fires again only
 * when pressed anew.
 *
 * The spec's held radial: releasing the held layer with the stick aimed
 * (aim_dir 0..7) fires the slice in that direction, unless a slot button was
 * pressed while it was held; released centred, it fires nothing.  Once the
 * radial shows, Cross pressed with the stick aimed chooses the highlighted
 * slice, not the layer's own Cross binding (ps5_pad_chord_press_aimed): what
 * the player sees highlighted wins.
 *
 * Owner: pad.c holds one struct ps5_pad_chord; it is plain data, reset with
 * ps5_pad_chord_reset() (also when the controller goes away). */
#ifndef PS5_PAD_CHORD_H
#define PS5_PAD_CHORD_H

#include "pad_types.h"

struct ps5_pad_chord {
    unsigned held;    /* bit per enum ps5_pad_button */
    unsigned latched; /* held across a screen change: swallowed */
    enum ps5_pad_layer layer;
    uint32_t layer_since;
    int layer_used; /* a button was pressed while the layer was held */
    enum ps5_pad_button repeat_button; /* PS5_PAD_BUTTON_COUNT: none */
    enum ps5_pad_layer repeat_layer;
    uint32_t repeat_next;
    enum ps5_pad_button long_button; /* PS5_PAD_BUTTON_COUNT: none */
    enum ps5_pad_layer long_layer;
    uint32_t long_at;
    int layers_enabled;
};

struct ps5_pad_fire {
    int fired;
    enum ps5_pad_layer layer;
    enum ps5_pad_button button;
    int repeat;  /* a held repeat, not the press */
    int is_long; /* the long action, held PS5_PAD_LONG_PRESS_MS */
};

/* How the binding found for a press behaves while held. */
enum ps5_pad_press_mode {
    PS5_PAD_PRESS_ONCE,
    PS5_PAD_PRESS_REPEAT, /* moves, focus, paging, scrolling */
    PS5_PAD_PRESS_LONG    /* the binding has a long: action */
};

void ps5_pad_chord_reset(struct ps5_pad_chord *c);
void ps5_pad_chord_set_layers(struct ps5_pad_chord *c, int enabled);
struct ps5_pad_fire ps5_pad_chord_press(struct ps5_pad_chord *c,
                                        enum ps5_pad_button b,
                                        enum ps5_pad_press_mode mode,
                                        uint32_t now_ms);
/* ps5_pad_chord_press, except that Cross pressed while the layer's radial
 * shows and the stick aims (aim_dir 0..7) fires the aimed slice. */
struct ps5_pad_fire ps5_pad_chord_press_aimed(struct ps5_pad_chord *c,
                                              enum ps5_pad_button b,
                                              enum ps5_pad_press_mode mode,
                                              int aim_dir, uint32_t now_ms);
struct ps5_pad_fire ps5_pad_chord_release(struct ps5_pad_chord *c,
                                          enum ps5_pad_button b, int aim_dir,
                                          uint32_t now_ms);
struct ps5_pad_fire ps5_pad_chord_poll(struct ps5_pad_chord *c,
                                       uint32_t now_ms);
enum ps5_pad_layer ps5_pad_chord_radial(const struct ps5_pad_chord *c,
                                        uint32_t now_ms);
void ps5_pad_chord_latch(struct ps5_pad_chord *c);
int ps5_pad_chord_is_held(const struct ps5_pad_chord *c,
                          enum ps5_pad_button b);
/* The layer held now, PS5_PAD_LAYER_NONE if none. */
enum ps5_pad_layer ps5_pad_chord_layer(const struct ps5_pad_chord *c);

/* Radial slices sit where their button sits on the pad: N triangle,
 * NE right, E circle, SE down, S cross, SW left, W square, NW up. */
enum ps5_pad_button ps5_pad_dir_button(int dir);
int ps5_pad_button_dir(enum ps5_pad_button b); /* -1 for non-slot buttons */

#endif /* PS5_PAD_CHORD_H */
