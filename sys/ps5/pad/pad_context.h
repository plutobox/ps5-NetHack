/* sys/ps5/pad: which screen the pad is driving (after Amphitere
 * UiContextArbiter).
 *
 * Curses pushes a context when it opens a menu, question, >> or text
 * prompt, and pops it when that closes; the top of the stack wins.  With
 * nothing pushed, the context follows NetHack's own input state, as
 * Amphitere's arbiter overrides its GAMEPLAY base with "expects a direction"
 * and "map cursor": command -> map, getpos -> position, getdir -> direction,
 * anything else -> prompt.
 *
 * A pop that does not match the top removes the topmost matching entry
 * instead (Amphitere remove()), and one that matches nothing is ignored;
 * a push onto a full stack is dropped.  Both are logged by pad.c, which
 * owns the one stack. */
#ifndef PS5_PAD_CONTEXT_H
#define PS5_PAD_CONTEXT_H

#include "pad_types.h"

enum ps5_pad_input {
    PS5_PAD_IN_COMMAND,
    PS5_PAD_IN_GETPOS,
    PS5_PAD_IN_GETDIR,
    PS5_PAD_IN_OTHER
};

#define PS5_PAD_CONTEXT_DEPTH 16

struct ps5_pad_context_stack {
    enum ps5_pad_context items[PS5_PAD_CONTEXT_DEPTH];
    int depth;
};

/* Each returns 0, or -1 if it had to drop or ignore the request. */
int ps5_pad_context_push(struct ps5_pad_context_stack *s,
                         enum ps5_pad_context c);
int ps5_pad_context_pop(struct ps5_pad_context_stack *s,
                        enum ps5_pad_context expected);
enum ps5_pad_context
ps5_pad_context_current(const struct ps5_pad_context_stack *s,
                        enum ps5_pad_input in);

#endif /* PS5_PAD_CONTEXT_H */
