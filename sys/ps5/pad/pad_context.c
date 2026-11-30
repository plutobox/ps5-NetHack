/* sys/ps5/pad: the context stack.  Rules in pad_context.h. */
#include "pad_context.h"

int ps5_pad_context_push(struct ps5_pad_context_stack *s,
                         enum ps5_pad_context c)
{
    if (s->depth >= PS5_PAD_CONTEXT_DEPTH)
        return -1;
    s->items[s->depth++] = c;
    return 0;
}

int ps5_pad_context_pop(struct ps5_pad_context_stack *s,
                        enum ps5_pad_context expected)
{
    int i;

    for (i = s->depth - 1; i >= 0; i--) {
        if (s->items[i] == expected) {
            int mismatch = i != s->depth - 1;

            for (; i < s->depth - 1; i++)
                s->items[i] = s->items[i + 1];
            s->depth--;
            return mismatch ? -1 : 0;
        }
    }
    return -1;
}

enum ps5_pad_context
ps5_pad_context_current(const struct ps5_pad_context_stack *s,
                        enum ps5_pad_input in)
{
    if (s->depth > 0)
        return s->items[s->depth - 1];
    switch (in) {
    case PS5_PAD_IN_COMMAND:
        return PS5_PAD_CTX_MAP;
    case PS5_PAD_IN_GETPOS:
        return PS5_PAD_CTX_POSITION;
    case PS5_PAD_IN_GETDIR:
        return PS5_PAD_CTX_DIRECTION;
    default:
        return PS5_PAD_CTX_PROMPT;
    }
}
