/* sys/ps5/pad: what each radial shows.  Rules in pad_slots.h. */
#include <stdio.h>
#include <string.h>

#include "pad_slots.h"

static const char *const button_words[PS5_PAD_BUTTON_COUNT] = {
    "Cross", "Circle", "Square", "Triangle", "Up", "Down", "Left", "Right",
    "L1", "R1", "L2", "R2", "L3", "R3", "Touchpad", "Options",
};

const char *ps5_pad_button_word(enum ps5_pad_button b)
{
    return (unsigned) b < PS5_PAD_BUTTON_COUNT ? button_words[b] : "?";
}

/* A group's name in a radial's hub; a group continued on a second page
 * ("items2") keeps the first page's name. */
static const char *group_title(const char *group)
{
    static const struct {
        const char *group, *title;
    } titles[] = {
        { "items", "Items" },       { "fight", "Fight & Magic" },
        { "interact", "Interaction" }, { "move", "Movement" },
        { "info", "Information" },  { "system", "System" },
    };
    size_t i;

    for (i = 0; i < sizeof titles / sizeof titles[0]; i++) {
        size_t n = strlen(titles[i].group);

        if (strncmp(group, titles[i].group, n) == 0
            && (group[n] == '\0' || (group[n] >= '0' && group[n] <= '9')))
            return titles[i].title;
    }
    return group;
}

static void copy(char *dst, size_t size, const char *src)
{
    snprintf(dst, size, "%s", src);
}

static void chord_of(enum ps5_pad_layer layer, enum ps5_pad_button button,
                     char *out, size_t size)
{
    if (layer == PS5_PAD_LAYER_NONE)
        copy(out, size, ps5_pad_button_word(button));
    else
        snprintf(out, size, "%s+%s",
                 layer == PS5_PAD_LAYER_L1 ? "L1" : "R1",
                 ps5_pad_button_word(button));
}

void ps5_pad_slots_layer(const struct ps5_pad_bindings *b,
                         enum ps5_pad_layer l, struct ps5_pad_radial *out)
{
    int i;

    memset(out, 0, sizeof *out);
    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *row = &b->rows[i];
        struct ps5_pad_slot *slot;

        if (row->context != PS5_PAD_CTX_MAP || row->layer != l
            || row->button >= PS5_PAD_SLOTS)
            continue;
        slot = &out->slots[row->button];
        slot->used = 1;
        copy(slot->label, sizeof slot->label, row->label);
        chord_of(l, row->button, slot->chord, sizeof slot->chord);
        if (!out->title[0])
            copy(out->title, sizeof out->title, group_title(row->group));
    }
}

/* The map binding that runs the same command, for a page slice's chord. */
static const struct ps5_pad_binding *
map_binding_for(const struct ps5_pad_bindings *b,
                const struct ps5_pad_action *a)
{
    int i;

    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *row = &b->rows[i];

        if (row->context == PS5_PAD_CTX_MAP && row->action.kind == a->kind
            && strcmp(row->action.arg, a->arg) == 0)
            return row;
    }
    return NULL;
}

int ps5_pad_slots_page(const struct ps5_pad_bindings *b, int page,
                       struct ps5_pad_radial *out)
{
    int i, found = 0;

    memset(out, 0, sizeof *out);
    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *row = &b->rows[i], *map;
        struct ps5_pad_slot *slot;

        if (row->context != PS5_PAD_CTX_PAGES || row->page != page
            || row->button >= PS5_PAD_SLOTS)
            continue;
        found = 1;
        slot = &out->slots[row->button];
        slot->used = 1;
        copy(slot->label, sizeof slot->label, row->label);
        map = map_binding_for(b, &row->action);
        if (map)
            chord_of(map->layer, map->button, slot->chord, sizeof slot->chord);
        else
            copy(slot->chord, sizeof slot->chord, "pages only");
        if (!out->title[0])
            copy(out->title, sizeof out->title, group_title(row->group));
    }
    return found ? 0 : -1;
}

static const char *answer_label(char c)
{
    switch (c) {
    case 'y': return "Yes";
    case 'n': return "No";
    case 'q': return "Quit";
    case 'a': return "All";
    default: return NULL;
    }
}

int ps5_pad_slots_question(const char *choices, char def,
                           struct ps5_pad_radial *out)
{
    /* after y (triangle) and n (square), the rest in this order */
    static const enum ps5_pad_button others[] = {
        PS5_PAD_CROSS, PS5_PAD_CIRCLE, PS5_PAD_UP, PS5_PAD_RIGHT,
        PS5_PAD_DOWN,  PS5_PAD_LEFT,   PS5_PAD_TRIANGLE, PS5_PAD_SQUARE,
    };
    const char *p;
    size_t next = 0;

    memset(out, 0, sizeof *out);
    out->default_key = def;
    for (p = choices; *p; p++) {
        struct ps5_pad_slot *slot = NULL;
        const char *label;

        if (*p == '\033' || *p == '#')
            continue;
        if (*p == 'y' && !out->slots[PS5_PAD_TRIANGLE].used)
            slot = &out->slots[PS5_PAD_TRIANGLE];
        else if (*p == 'n' && !out->slots[PS5_PAD_SQUARE].used)
            slot = &out->slots[PS5_PAD_SQUARE];
        while (!slot && next < sizeof others / sizeof others[0]) {
            if (!out->slots[others[next]].used)
                slot = &out->slots[others[next]];
            next++;
        }
        if (!slot)
            return -1; /* more than 8 */
        slot->used = 1;
        slot->key = *p;
        label = answer_label(*p);
        if (label)
            copy(slot->label, sizeof slot->label, label);
        else
            snprintf(slot->label, sizeof slot->label, "%c", *p);
    }
    return 0;
}

int ps5_pad_slots_menu(const char *const *labels, const char *selectors,
                       int n, struct ps5_pad_radial *out)
{
    static const enum ps5_pad_button order[PS5_PAD_SLOTS] = {
        PS5_PAD_CROSS, PS5_PAD_SQUARE, PS5_PAD_TRIANGLE, PS5_PAD_CIRCLE,
        PS5_PAD_UP,    PS5_PAD_RIGHT,  PS5_PAD_DOWN,     PS5_PAD_LEFT,
    };
    int i;

    memset(out, 0, sizeof *out);
    if (n < 1 || n > PS5_PAD_SLOTS)
        return -1;
    for (i = 0; i < n; i++) {
        struct ps5_pad_slot *slot = &out->slots[order[i]];

        slot->used = 1;
        slot->key = selectors[i];
        copy(slot->label, sizeof slot->label, labels[i]);
    }
    return 0;
}
