/* sys/ps5/userrc: the player's option changes.  Rules in userrc.h. */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "userrc.h"

/* ---- lines -------------------------------------------------------------- */

struct line {
    const char *text; /* not NUL-terminated */
    size_t len;
};

struct lines {
    struct line *items;
    size_t count, cap;
};

static int lines_push(struct lines *l, const char *text, size_t len)
{
    if (l->count == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 64;
        struct line *items = realloc(l->items, cap * sizeof *items);

        if (!items)
            return -1;
        l->items = items;
        l->cap = cap;
    }
    l->items[l->count].text = text;
    l->items[l->count].len = len;
    l->count++;
    return 0;
}

/* Splits text into lines without copying; a trailing \r is dropped. */
static int lines_split(struct lines *l, const char *text)
{
    const char *p = text ? text : "";

    memset(l, 0, sizeof *l);
    while (*p) {
        const char *end = strchr(p, '\n');
        size_t len = end ? (size_t) (end - p) : strlen(p);
        size_t keep = len;

        if (keep > 0 && p[keep - 1] == '\r')
            keep--;
        if (lines_push(l, p, keep) != 0)
            return -1;
        p += len + (end ? 1 : 0);
    }
    return 0;
}

static int line_eq(const struct line *a, const struct line *b)
{
    return a->len == b->len && memcmp(a->text, b->text, a->len) == 0;
}

static int lines_has(const struct lines *l, const struct line *x)
{
    size_t i;

    for (i = 0; i < l->count; i++)
        if (line_eq(&l->items[i], x))
            return 1;
    return 0;
}

/* The options an OPTIONS= line sets, split at commas and trimmed, into
 * items (at most max); 0 for any other line. */
static size_t option_items(const struct line *x, struct line *items,
                           size_t max)
{
    static const char prefix[] = "options=";
    size_t i, plen = sizeof prefix - 1, n = 0;
    const char *p, *end = x->text + x->len;

    if (x->len <= plen)
        return 0;
    for (i = 0; i < plen; i++)
        if (tolower((unsigned char) x->text[i]) != prefix[i])
            return 0;
    for (p = x->text + plen; p < end && n < max;) {
        const char *comma = memchr(p, ',', (size_t) (end - p));
        const char *stop = comma ? comma : end, *a = p, *b = stop;

        while (a < b && *a == ' ')
            a++;
        while (b > a && b[-1] == ' ')
            b--;
        if (b > a) {
            items[n].text = a;
            items[n].len = (size_t) (b - a);
            n++;
        }
        p = comma ? comma + 1 : end;
    }
    return n;
}

/* An option item's key, lowercase ("autodig" for "!autodig",
 * "statuslines" for "statuslines:3"); 0 for hilite_status, whose lines
 * are rules, not one value (userrc.h, "list"). */
static int item_key(const struct line *item, char *key, size_t size)
{
    size_t i = 0, n = 0;

    if (i < item->len && item->text[i] == '!')
        i++;
    for (; i < item->len && item->text[i] != ':'; i++) {
        char c = item->text[i];

        if (c == ' ')
            continue;
        if (n + 1 >= size)
            return 0;
        key[n++] = (char) tolower((unsigned char) c);
    }
    key[n] = '\0';
    return n > 0 && strcmp(key, "hilite_status") != 0;
}

/* The key of a line that sets exactly one option; 0 for every other line
 * (several options on one line count as "list": kept as written). */
static int line_key(const struct line *x, char *key, size_t size)
{
    struct line items[2];

    return option_items(x, items, 2) == 1 && item_key(&items[0], key, size);
}

/* The keyed line in l with this key, or NULL. */
static const struct line *lines_find_key(const struct lines *l,
                                         const char *key)
{
    char k[64];
    size_t i;

    for (i = 0; i < l->count; i++)
        if (line_key(&l->items[i], k, sizeof k) && strcmp(k, key) == 0)
            return &l->items[i];
    return NULL;
}

/* ---- output ------------------------------------------------------------- */

struct out {
    char *str;
    size_t len, cap;
    int failed;
};

static void out_add(struct out *o, const char *text, size_t len)
{
    if (o->failed)
        return;
    if (o->len + len + 2 > o->cap) {
        size_t cap = o->cap ? o->cap : 1024;
        char *str;

        while (o->len + len + 2 > cap)
            cap *= 2;
        str = realloc(o->str, cap);
        if (!str) {
            o->failed = 1;
            return;
        }
        o->str = str;
        o->cap = cap;
    }
    memcpy(o->str + o->len, text, len);
    o->len += len;
    o->str[o->len] = '\0';
}

static void out_line(struct out *o, const struct line *x)
{
    out_add(o, x->text, x->len);
    out_add(o, "\n", 1);
}

static void out_option_items(struct out *o, const struct line *items,
                             size_t count)
{
    if (!count)
        return;
    out_add(o, "OPTIONS=", 8);
    for (size_t i = 0; i < count; i++) {
        if (i)
            out_add(o, ",", 1);
        out_add(o, items[i].text, items[i].len);
    }
    out_add(o, "\n", 1);
}

/* ---- update ------------------------------------------------------------- */

static const char header[] =
    "# Options changed in NetHack's options menu, read after the title's\n"
    "# defaults (sys/ps5/userrc/userrc.h).  Delete this file to go back to\n"
    "# the defaults.\n";

int ps5_userrc_update(const char *before, const char *after,
                      const char *old_user, char **new_user, int *changed)
{
    struct lines b, a, u, changes, added;
    struct out o;
    unsigned char *used = NULL;
    size_t i, j;
    char key[64];
    int result = -1;

    memset(&o, 0, sizeof o);
    memset(&changes, 0, sizeof changes);
    memset(&added, 0, sizeof added);
    if (lines_split(&b, before) != 0 || lines_split(&a, after) != 0
        || lines_split(&u, old_user) != 0)
        goto done;

    /* what the menu session changed */
    for (i = 0; i < a.count; i++) {
        const struct line *x = &a.items[i];

        if (line_key(x, key, sizeof key)) {
            const struct line *was = lines_find_key(&b, key);

            if ((!was || !line_eq(was, x))
                && lines_push(&changes, x->text, x->len) != 0)
                goto done;
        } else if (!lines_has(&b, x) && !lines_has(&added, x)
                   && lines_push(&added, x->text, x->len) != 0) {
            goto done;
        }
    }
    used = calloc(changes.count + 1, 1);
    if (!used)
        goto done;

    /* the player file, with changed keys replaced and removed rules gone */
    if (u.count == 0 && (changes.count || added.count))
        out_add(&o, header, sizeof header - 1);
    for (i = 0; i < u.count; i++) {
        const struct line *x = &u.items[i];

        if (line_key(x, key, sizeof key)) {
            char k[64];
            int replaced = 0;

            for (j = 0; j < changes.count; j++)
                if (line_key(&changes.items[j], k, sizeof k)
                    && strcmp(k, key) == 0) {
                    if (!used[j])
                        out_line(&o, &changes.items[j]);
                    used[j] = 1;
                    replaced = 1;
                }
            if (!replaced)
                out_line(&o, x);
        } else if (option_items(x, (struct line[2]) { 0 }, 2) > 1) {
            struct line items[64];
            size_t n = option_items(x, items, 64), kept = 0;

            for (j = 0; j < n; j++) {
                if (!item_key(&items[j], key, sizeof key)
                    || !lines_find_key(&changes, key))
                    items[kept++] = items[j];
            }
            if (kept == n)
                out_line(&o, x);
            else
                out_option_items(&o, items, kept);
        } else if (x->len && x->text[0] != '#' && lines_has(&b, x)
                   && !lines_has(&a, x)) {
            continue; /* a rule the menu removed */
        } else {
            out_line(&o, x);
        }
    }
    for (j = 0; j < changes.count; j++)
        if (!used[j])
            out_line(&o, &changes.items[j]);
    for (j = 0; j < added.count; j++)
        if (!lines_has(&u, &added.items[j]))
            out_line(&o, &added.items[j]);
    out_add(&o, "", 0); /* an empty result is still a string */
    if (o.failed)
        goto done;

    *changed = strcmp(o.str, old_user ? old_user : "") != 0;
    *new_user = o.str;
    o.str = NULL;
    result = 0;
done:
    free(o.str);
    free(used);
    free(b.items);
    free(a.items);
    free(u.items);
    free(changes.items);
    free(added.items);
    return result;
}

/* ---- files -------------------------------------------------------------- */

int ps5_userrc_read(const char *path, char **text)
{
    FILE *fp = fopen(path, "rb");
    char *buf = NULL;
    size_t len = 0, cap = 0, got;

    if (!fp) {
        if (errno != ENOENT)
            return -1;
        buf = calloc(1, 1);
        if (!buf)
            return -1;
        *text = buf;
        return 1;
    }
    for (;;) {
        if (len + 4096 + 1 > cap) {
            size_t ncap = cap ? cap * 2 : 8192;
            char *nbuf = realloc(buf, ncap);

            if (!nbuf) {
                free(buf);
                fclose(fp);
                return -1;
            }
            buf = nbuf;
            cap = ncap;
        }
        got = fread(buf + len, 1, 4096, fp);
        len += got;
        if (got < 4096)
            break;
    }
    if (ferror(fp)) {
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    buf[len] = '\0';
    *text = buf;
    return 0;
}

int ps5_userrc_write(const char *path, const char *text)
{
    char tmp[512];
    FILE *fp;
    size_t len = strlen(text);
    int ok;

    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int) sizeof tmp)
        return -1;
    fp = fopen(tmp, "wb");
    if (!fp)
        return -1;
    ok = fwrite(text, 1, len, fp) == len;
    ok = (fclose(fp) == 0) && ok;
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

/* Whether any OPTIONS= line in l sets this key (alone or with others). */
static int lines_set_key(const struct lines *l, const char *key)
{
    struct line items[64];
    char k[64];
    size_t i, j, n;

    for (i = 0; i < l->count; i++) {
        n = option_items(&l->items[i], items, 64);
        for (j = 0; j < n; j++)
            if (item_key(&items[j], k, sizeof k) && strcmp(k, key) == 0)
                return 1;
    }
    return 0;
}

int ps5_userrc_merge(const char *defaults_path, const char *user_path,
                     const char *out_path)
{
    static const char separator[] =
        "\n# ---- the player's changes, " PS5_USERRC_PATH " ----\n";
    char *defaults = NULL, *user = NULL;
    struct lines d, u;
    struct out o;
    size_t i, j, n, kept;
    struct line items[64];
    char key[64];
    int result = -1;

    memset(&o, 0, sizeof o);
    memset(&d, 0, sizeof d);
    memset(&u, 0, sizeof u);
    if (ps5_userrc_read(defaults_path, &defaults) != 0)
        goto done;
    if (ps5_userrc_read(user_path, &user) < 0)
        goto done;
    if (lines_split(&d, defaults) != 0 || lines_split(&u, user) != 0)
        goto done;

    /* NetHack refuses an option set twice ("boolean option specified
       multiple times"), so a default the player has changed is taken out
       of its line, and the line left as a comment if nothing remains. */
    for (i = 0; i < d.count; i++) {
        const struct line *x = &d.items[i];

        n = option_items(x, items, 64);
        for (j = 0, kept = 0; j < n; j++)
            if (!(item_key(&items[j], key, sizeof key)
                  && lines_set_key(&u, key)))
                items[kept++] = items[j];
        if (kept == n) {
            out_line(&o, x);
            continue;
        }
        out_add(&o, "# changed by the player: ", 25);
        out_line(&o, x);
        out_option_items(&o, items, kept);
    }
    if (user[0]) {
        out_add(&o, separator, sizeof separator - 1);
        out_add(&o, user, strlen(user));
    }
    out_add(&o, "", 0);
    if (o.failed)
        goto done;
    result = ps5_userrc_write(out_path, o.str);
done:
    free(d.items);
    free(u.items);
    free(defaults);
    free(user);
    free(o.str);
    return result;
}
