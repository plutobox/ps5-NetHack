/* sys/ps5/pad: what each radial shows (after GnollHack's radials: each
 * slice a button badge and a command name, the hub naming the radial).
 *
 * Every radial has 8 slices; slice i belongs to button i (CROSS..RIGHT)
 * and is drawn at compass direction ps5_pad_button_dir(i), so a slice sits
 * where its button sits on the pad.  No slice is ever "cancel".
 *
 * Each slice of a layer radial or a command page carries the chord that
 * fires it straight from the map ("L1+Square"), so the radial teaches its
 * own shortcut; a command with no shortcut shows its name alone.
 *
 * Questions are not drawn as a radial: each answer is on its own button,
 * pressed directly, and the hint strip lists them.  The PlayStation's
 * confirm/back: y on Cross, n on Circle; a (all, or "Random" when picking
 * a character) on Triangle, q on Square; any other answer on Triangle,
 * then the d-pad, then whatever face button is left.  Circle, unless an
 * answer took it, cancels.  A button is labelled with the
 * prompt's word before "[c]" ("Recover [r]"), else Yes/No/Quit/All (a is
 * Random in "Shall I pick ...? [ynaq]"), else the character.  Escape and '#' never get a button. */
#ifndef PS5_PAD_SLOTS_H
#define PS5_PAD_SLOTS_H

#include <stddef.h>

#include "pad_types.h"

#define PS5_PAD_SLOTS 8

struct ps5_pad_slot {
    int used;
    char label[48]; /* a here-action can be long: "Pick up an orcish dagger" */
    char chord[24]; /* "L1+Square", "R2", or "" (no shortcut) */
    char key;       /* dynamic slices: the character the slice sends */
};

struct ps5_pad_radial {
    char title[24];
    struct ps5_pad_slot slots[PS5_PAD_SLOTS];
    char default_key; /* questions: the answer the prompt defaults to */
};

/* "Cross", "Circle", ... "Options": the CP437 font has no PlayStation
 * shapes, so chords are words; the badges are drawn shapes. */
const char *ps5_pad_button_word(enum ps5_pad_button b);

void ps5_pad_slots_layer(const struct ps5_pad_bindings *b,
                         enum ps5_pad_layer l, struct ps5_pad_radial *out);
int ps5_pad_slots_page(const struct ps5_pad_bindings *b, int page,
                       struct ps5_pad_radial *out);
int ps5_pad_slots_question(const char *prompt, const char *choices, char def,
                           struct ps5_pad_radial *out);
/* A prompt that carries its choices itself, as role.c's "Shall I pick ...
 * for you? [ynaq]" does (yn_function with no choices): the letters of the
 * final "[...]", if that is only letters and ends the prompt; 0 if found,
 * -1 if not ("[- abc or ?*]" is an object prompt, not a question). */
int ps5_pad_slots_prompt_choices(const char *prompt, char *out, size_t size);
int ps5_pad_slots_menu(const char *const *labels, const char *selectors,
                       int n, struct ps5_pad_radial *out);

#endif /* PS5_PAD_SLOTS_H */
