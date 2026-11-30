/* sys/ps5/pad: a fired binding into what NetHack is sent.  Rules in
 * pad_dispatch.h. */
#include <ctype.h>
#include <string.h>

#include "pad_dispatch.h"

#define BIT(b) (1u << (unsigned) (b))

int ps5_pad_dispatch_dir(unsigned held_dpad)
{
    int up = (held_dpad & BIT(PS5_PAD_UP)) != 0;
    int down = (held_dpad & BIT(PS5_PAD_DOWN)) != 0;
    int left = (held_dpad & BIT(PS5_PAD_LEFT)) != 0;
    int right = (held_dpad & BIT(PS5_PAD_RIGHT)) != 0;
    int dy = down - up, dx = right - left;

    if ((up && down) || (left && right))
        return -1;
    /* compass order from north, clockwise */
    if (dy < 0)
        return dx < 0 ? 7 : dx > 0 ? 1 : 0;
    if (dy > 0)
        return dx < 0 ? 5 : dx > 0 ? 3 : 4;
    return dx < 0 ? 6 : dx > 0 ? 2 : -1;
}

char ps5_pad_dispatch_dir_key(int dir, int number_pad)
{
    static const char vi[8] = { 'k', 'u', 'l', 'n', 'j', 'b', 'h', 'y' };
    static const char pad[8] = { '8', '9', '6', '3', '2', '1', '4', '7' };

    if (dir < 0 || dir > 7)
        return 0;
    return number_pad ? pad[dir] : vi[dir];
}

static void add_key(struct ps5_pad_out *out, char c)
{
    if (out->nkeys < (int) sizeof out->keys)
        out->keys[out->nkeys++] = c;
}

static void add_command(struct ps5_pad_out *out, const char *ecname,
                        ps5_pad_resolve_fn resolve)
{
    char key;

    if (resolve && resolve(ecname, &key)) {
        add_key(out, key);
        return;
    }
    add_key(out, '#');
    while (*ecname)
        add_key(out, *ecname++);
    add_key(out, '\n');
}

static enum ps5_pad_menu_op menu_op_named(const char *name)
{
    static const struct {
        const char *name;
        enum ps5_pad_menu_op op;
    } ops[] = {
        { "focus_up", PS5_PAD_MENU_FOCUS_UP },
        { "focus_down", PS5_PAD_MENU_FOCUS_DOWN },
        { "page_prev", PS5_PAD_MENU_PAGE_PREV },
        { "page_next", PS5_PAD_MENU_PAGE_NEXT },
        { "section_prev", PS5_PAD_MENU_SECTION_PREV },
        { "section_next", PS5_PAD_MENU_SECTION_NEXT },
        { "first", PS5_PAD_MENU_FIRST },
        { "last", PS5_PAD_MENU_LAST },
        { "select", PS5_PAD_MENU_SELECT },
        { "toggle", PS5_PAD_MENU_TOGGLE },
        { "count", PS5_PAD_MENU_COUNT },
        { "ok", PS5_PAD_MENU_OK },
        { "all_none", PS5_PAD_MENU_ALL_NONE },
    };
    size_t i;

    for (i = 0; i < sizeof ops / sizeof ops[0]; i++)
        if (strcmp(ops[i].name, name) == 0)
            return ops[i].op;
    return PS5_PAD_MENU_NONE;
}

static void dispatch_pad(const char *name, enum ps5_pad_context ctx,
                         int move_dir, int full_push, int run_held,
                         int aim_dir, ps5_pad_resolve_fn resolve,
                         int number_pad, struct ps5_pad_out *out)
{
    if (strcmp(name, "move") == 0) {
        char key = ps5_pad_dispatch_dir_key(move_dir, number_pad);

        if (!key)
            return;
        if (ctx == PS5_PAD_CTX_POSITION && full_push && !number_pad)
            key = (char) toupper((unsigned char) key);
        if (ctx == PS5_PAD_CTX_MAP && run_held)
            add_command(out, "run", resolve);
        add_key(out, key);
    } else if (strcmp(name, "here") == 0) {
        char key = ps5_pad_dispatch_dir_key(aim_dir, number_pad);

        if (key) {
            add_command(out, "therecmdmenu", resolve);
            add_key(out, key);
        } else {
            add_command(out, "herecmdmenu", resolve);
            out->here_trim = 1;
        }
    } else if (strcmp(name, "pages") == 0) {
        out->open_pages = 1;
    } else {
        out->menu_op = menu_op_named(name); /* "run": none, L2 is read held */
    }
}

void ps5_pad_dispatch(const struct ps5_pad_action *a,
                      enum ps5_pad_context ctx, int move_dir, int full_push,
                      int run_held, int aim_dir, ps5_pad_resolve_fn resolve,
                      int number_pad, struct ps5_pad_out *out)
{
    const char *k;

    memset(out, 0, sizeof *out);
    switch (a->kind) {
    case PS5_PAD_ACT_CMD:
        add_command(out, a->arg, resolve);
        break;
    case PS5_PAD_ACT_KEY:
        for (k = a->arg; *k; k++)
            add_key(out, *k);
        break;
    case PS5_PAD_ACT_PAD:
        dispatch_pad(a->arg, ctx, move_dir, full_push, run_held, aim_dir,
                     resolve, number_pad, out);
        break;
    }
}
