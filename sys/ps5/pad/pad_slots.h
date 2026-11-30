/* sys/ps5/pad: what each radial shows (after GnollHack's radials: each
 * slice a button badge and a command name, the hub naming the radial).
 *
 * Every radial has 8 slices; slice i belongs to button i (CROSS..RIGHT)
 * and is drawn at compass direction ps5_pad_button_dir(i), so a slice sits
 * where its button sits on the pad.  No slice is ever "cancel".
 *
 * Each slice of a layer radial or a command page carries the chord that
 * fires it straight from the map ("L1+Square"), or "pages only": the
 * radial teaches its own shortcut.
 *
 * Questions follow GnollHack's y/n rule (Y answers Yes, X answers No) and
 * Amphitere's NH_Question (Y = the default): y on the triangle slice (N),
 * n on the square slice (W), the rest on cross, circle, then the d-pad
 * slices.  Escape and '#' never get a slice. */
#ifndef PS5_PAD_SLOTS_H
#define PS5_PAD_SLOTS_H

#include "pad_types.h"

#define PS5_PAD_SLOTS 8

struct ps5_pad_slot {
    int used;
    char label[24];
    char chord[24]; /* "L1+Square", "R2", "pages only", or "" */
    char key;       /* dynamic slices: the character the slice sends */
};

struct ps5_pad_radial {
    char title[24];
    struct ps5_pad_slot slots[PS5_PAD_SLOTS];
    char default_key; /* questions: answered by cross with the stick centred */
};

/* "Cross", "Circle", ... "Options": the CP437 font has no PlayStation
 * shapes, so chords are words; the badges are drawn shapes. */
const char *ps5_pad_button_word(enum ps5_pad_button b);

void ps5_pad_slots_layer(const struct ps5_pad_bindings *b,
                         enum ps5_pad_layer l, struct ps5_pad_radial *out);
int ps5_pad_slots_page(const struct ps5_pad_bindings *b, int page,
                       struct ps5_pad_radial *out);
int ps5_pad_slots_question(const char *choices, char def,
                           struct ps5_pad_radial *out);
int ps5_pad_slots_menu(const char *const *labels, const char *selectors,
                       int n, struct ps5_pad_radial *out);

#endif /* PS5_PAD_SLOTS_H */
