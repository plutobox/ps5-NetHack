/* sys/ps5/pad: the bindings table.  The format and the rules are in
 * pad_bindings.h. */
#include <stdio.h>
#include <string.h>

#include "pad_bindings.h"

static const char *const button_names[PS5_PAD_BUTTON_COUNT] = {
    "cross", "circle", "square", "triangle", "up", "down", "left", "right",
    "l1", "r1", "l2", "r2", "l3", "r3", "touchpad", "options",
};

static const char *const context_names[PS5_PAD_CTX_COUNT] = {
    "map", "pages", "context", "menu_one", "menu_any", "text", "question",
    "prompt", "direction", "position", "more", "getline",
    "quick_left", "quick_right",
};

const char *ps5_pad_button_name(enum ps5_pad_button button)
{
    return (unsigned) button < PS5_PAD_BUTTON_COUNT ? button_names[button]
                                                    : "?";
}

const char *ps5_pad_context_name(enum ps5_pad_context context)
{
    return (unsigned) context < PS5_PAD_CTX_COUNT ? context_names[context]
                                                  : "?";
}

/* The line being parsed, and where its next field starts. */
struct line_reader {
    const char *p, *end;
    int number;
    char *err;
    size_t errsize;
};

static int fail(struct line_reader *r, const char *what, const char *field)
{
    snprintf(r->err, r->errsize, "line %d: %s '%s'", r->number, what, field);
    return -1;
}

/* The next whitespace-separated field, or a "quoted" one; 0 at the end of
 * the line.  Fields longer than the buffer are cut, then rejected by the
 * caller's lookups (labels are cut to fit). */
static int next_field(struct line_reader *r, char *buf, size_t size)
{
    size_t n = 0;

    while (r->p < r->end && (*r->p == ' ' || *r->p == '\t'))
        r->p++;
    if (r->p >= r->end)
        return 0;
    if (*r->p == '"') {
        r->p++;
        while (r->p < r->end && *r->p != '"') {
            if (n + 1 < size)
                buf[n++] = *r->p;
            r->p++;
        }
        if (r->p < r->end)
            r->p++; /* the closing quote */
    } else {
        while (r->p < r->end && *r->p != ' ' && *r->p != '\t') {
            if (n + 1 < size)
                buf[n++] = *r->p;
            r->p++;
        }
    }
    buf[n] = '\0';
    return 1;
}

static int lookup(const char *const *names, int count, const char *word)
{
    int i;

    for (i = 0; i < count; i++)
        if (strcmp(names[i], word) == 0)
            return i;
    return -1;
}

/* key: escapes: \n Return, \e Escape, \\ backslash, ^X control-X. */
static int unescape_keys(const char *in, char *out, size_t size)
{
    size_t n = 0;

    while (*in) {
        char c = *in++;

        if (c == '\\' && *in) {
            char e = *in++;

            c = e == 'n' ? '\n' : e == 'e' ? '\033' : e == '\\' ? '\\' : 0;
            if (!c)
                return -1;
        } else if (c == '^' && *in) {
            c = (char) (*in++ & 0x1f);
        }
        if (n + 1 >= size)
            return -1;
        out[n++] = c;
    }
    out[n] = '\0';
    return n ? 0 : -1;
}

static int parse_action(struct line_reader *r, const char *field,
                        struct ps5_pad_action *a)
{
    const char *colon = strchr(field, ':');
    size_t prefix = colon ? (size_t) (colon - field) : 0;
    const char *arg = colon ? colon + 1 : "";

    if (!colon || !*arg)
        return fail(r, "bad action", field);
    if (prefix == 3 && strncmp(field, "cmd", 3) == 0)
        a->kind = PS5_PAD_ACT_CMD;
    else if (prefix == 3 && strncmp(field, "key", 3) == 0)
        a->kind = PS5_PAD_ACT_KEY;
    else if (prefix == 3 && strncmp(field, "pad", 3) == 0)
        a->kind = PS5_PAD_ACT_PAD;
    else
        return fail(r, "unknown action", field);
    if (a->kind == PS5_PAD_ACT_KEY) {
        if (unescape_keys(arg, a->arg, sizeof a->arg) != 0)
            return fail(r, "bad keys", field);
    } else {
        if (strlen(arg) >= sizeof a->arg)
            return fail(r, "action too long", field);
        strcpy(a->arg, arg);
    }
    return 0;
}

static int parse_line(struct line_reader *r, struct ps5_pad_binding *row)
{
    char field[64];
    int v;

    memset(row, 0, sizeof *row);
    row->page = -1;

    if (!next_field(r, field, sizeof field))
        return 1; /* blank */
    if ((v = lookup(context_names, PS5_PAD_CTX_COUNT, field)) < 0)
        return fail(r, "unknown context", field);
    row->context = (enum ps5_pad_context) v;

    if (!next_field(r, field, sizeof field))
        return fail(r, "missing", "layer");
    if (strcmp(field, "-") == 0)
        row->layer = PS5_PAD_LAYER_NONE;
    else if (strcmp(field, "L1") == 0)
        row->layer = PS5_PAD_LAYER_L1;
    else if (strcmp(field, "R1") == 0)
        row->layer = PS5_PAD_LAYER_R1;
    else
        return fail(r, "unknown layer", field);

    if (!next_field(r, field, sizeof field))
        return fail(r, "missing", "button");
    if (strcmp(field, "create") == 0)
        return fail(r, "the Create button is never bound", field);
    if ((v = lookup(button_names, PS5_PAD_BUTTON_COUNT, field)) < 0)
        return fail(r, "unknown button", field);
    row->button = (enum ps5_pad_button) v;

    if (!next_field(r, field, sizeof field))
        return fail(r, "missing", "action");
    if (parse_action(r, field, &row->action) != 0)
        return -1;

    if (!next_field(r, row->label, sizeof row->label))
        return fail(r, "missing", "label");
    if (!next_field(r, row->group, sizeof row->group))
        return fail(r, "missing", "group");

    if (next_field(r, field, sizeof field)) {
        if (strncmp(field, "long:", 5) != 0)
            return fail(r, "unexpected field", field);
        if (parse_action(r, field + 5, &row->long_action) != 0)
            return -1;
        row->has_long = 1;
        if (next_field(r, field, sizeof field))
            return fail(r, "unexpected field", field);
    }
    return 0;
}

/* The same (context, layer, button) twice; on the command pages each group
 * is its own page, so there the group counts too. */
static int is_duplicate(const struct ps5_pad_bindings *b,
                        const struct ps5_pad_binding *row)
{
    int i;

    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *o = &b->rows[i];

        if (o->context == row->context && o->layer == row->layer
            && o->button == row->button
            && (row->context != PS5_PAD_CTX_PAGES
                || strcmp(o->group, row->group) == 0))
            return 1;
    }
    return 0;
}

/* Pages are numbered by group, in order of first appearance. */
static void number_pages(struct ps5_pad_bindings *b)
{
    const char *groups[PS5_PAD_MAX_BINDINGS];
    int ngroups = 0, i, g;

    for (i = 0; i < b->count; i++) {
        struct ps5_pad_binding *row = &b->rows[i];

        if (row->context != PS5_PAD_CTX_PAGES)
            continue;
        for (g = 0; g < ngroups; g++)
            if (strcmp(groups[g], row->group) == 0)
                break;
        if (g == ngroups)
            groups[ngroups++] = row->group;
        row->page = g;
    }
}

int ps5_pad_bindings_parse(struct ps5_pad_bindings *out, const char *text,
                           char *err, size_t errsize)
{
    struct line_reader r;
    const char *line = text;

    out->count = 0;
    r.err = err;
    r.errsize = errsize;
    for (r.number = 1; *line; r.number++) {
        const char *nl = strchr(line, '\n');
        const char *end = nl ? nl : line + strlen(line);
        const char *hash = memchr(line, '#', (size_t) (end - line));
        struct ps5_pad_binding row;
        int status;

        r.p = line;
        r.end = hash ? hash : end;
        status = parse_line(&r, &row);
        if (status < 0) {
            out->count = 0;
            return -1;
        }
        if (status == 0) {
            if (is_duplicate(out, &row)) {
                out->count = 0;
                return fail(&r, "already bound",
                            ps5_pad_button_name(row.button));
            }
            if (out->count == PS5_PAD_MAX_BINDINGS) {
                out->count = 0;
                return fail(&r, "too many bindings", "");
            }
            out->rows[out->count++] = row;
        }
        line = nl ? nl + 1 : end;
    }
    number_pages(out);
    return 0;
}

const struct ps5_pad_binding *
ps5_pad_bindings_find(const struct ps5_pad_bindings *b,
                      enum ps5_pad_context c, enum ps5_pad_layer l,
                      enum ps5_pad_button btn)
{
    int i;

    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *row = &b->rows[i];

        if (row->context == c && row->layer == l && row->button == btn)
            return row;
    }
    return NULL;
}

int
ps5_pad_bindings_override(struct ps5_pad_bindings *base,
                          const struct ps5_pad_bindings *custom)
{
    int i, j, additions = 0;

    for (i = 0; i < custom->count; ++i) {
        const struct ps5_pad_binding *row = &custom->rows[i];
        int quick = row->context == PS5_PAD_CTX_QUICK_LEFT
                    || row->context == PS5_PAD_CTX_QUICK_RIGHT;
        int trigger = row->context == PS5_PAD_CTX_MAP
                      && ((row->button == PS5_PAD_L2 && row->layer != PS5_PAD_LAYER_L1)
                          || (row->button == PS5_PAD_R2 && row->layer != PS5_PAD_LAYER_R1));

        if (!(quick && row->layer == PS5_PAD_LAYER_NONE && row->button < 8)
            && !trigger)
            return -1;
        if (row->has_long || (row->action.kind != PS5_PAD_ACT_CMD
                             && !(row->action.kind == PS5_PAD_ACT_PAD
                                  && strcmp(row->action.arg, "none") == 0)))
            return -1;
        if (!ps5_pad_bindings_find(base, row->context, row->layer, row->button))
            ++additions;
    }
    if (base->count + additions > PS5_PAD_MAX_BINDINGS)
        return -1;

    for (i = 0; i < custom->count; ++i) {
        const struct ps5_pad_binding *row = &custom->rows[i];

        for (j = 0; j < base->count; ++j)
            if (base->rows[j].context == row->context
                && base->rows[j].layer == row->layer
                && base->rows[j].button == row->button)
                break;
        if (j == base->count)
            ++base->count;
        base->rows[j] = *row;
    }
    return 0;
}
