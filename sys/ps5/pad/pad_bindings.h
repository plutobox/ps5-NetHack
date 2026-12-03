/* sys/ps5/pad: the bindings table (after Amphitere KeyBindingMap and the
 * parsing half of KeyBindingDefaultsLoader).
 *
 * Format of padbindings.txt, one binding per line, '#' starts a comment:
 *
 *   context layer button action "label" group [long:<action>]
 *
 *   context  map pages context menu_one menu_any text question prompt
 *            direction position more getline
 *   layer    -  L1  R1
 *   button   cross circle square triangle up down left right l1 r1 l2 r2
 *            l3 r3 touchpad options
 *   action   cmd:<extended command>  key:<keys>  pad:<pad action>
 *            keys take \n (Return), \e (Escape), \\ and ^X (control-X)
 *   group    a word, or -
 *   long:    an action fired instead when the button is held 0.5 s
 *
 * Rejected, with "line <n>: <reason>": an unknown context, layer, button or
 * action prefix; a missing field; the same (context, layer, button) twice;
 * and the button "create", which the console keeps for captures.  A rejected
 * file leaves the table empty, never half-loaded (Polypiled's normalisation
 * rule): the caller falls back to the built-in table whole.
 *
 * Rows with context "pages" are numbered by group, in order of each
 * group's first row. */
#ifndef PS5_PAD_BINDINGS_H
#define PS5_PAD_BINDINGS_H

#include <stddef.h>

#include "pad_types.h"

int ps5_pad_bindings_parse(struct ps5_pad_bindings *out, const char *text,
                           char *err, size_t errsize);
const struct ps5_pad_binding *
ps5_pad_bindings_find(const struct ps5_pad_bindings *b,
                      enum ps5_pad_context c, enum ps5_pad_layer l,
                      enum ps5_pad_button btn);
const char *ps5_pad_button_name(enum ps5_pad_button button);
const char *ps5_pad_context_name(enum ps5_pad_context context);

/* Apply validated trigger and Quick slot overrides as one update. */
int ps5_pad_bindings_override(struct ps5_pad_bindings *base,
                              const struct ps5_pad_bindings *custom);

#endif /* PS5_PAD_BINDINGS_H */
