/* sys/ps5/pad: the hint strip and the radials, drawn into the overlay the
 * presenter lays over PDCurses's frame (sys/ps5/ps5main.c).
 *
 * After GnollHack's hint strip and radials (DEVEL/gamepad_controls.md,
 * "Hint badges", "Radials"): every button is a drawn badge - the four
 * PlayStation shapes in their colours, d-pad arrows, shoulder and stick
 * labels - and the strip shows what the buttons do on the screen in front
 * of the player, the held layer's badge in gold while L1 or R1 is down.
 *
 * A radial is a translucent disc with 8 slices at the stick's 8
 * directions, each where its button sits on the pad (pad_slots.h), with its
 * badge, its name and the chord that fires it from the map; the wedge and
 * slice the stick points at are lit, and the hub names the radial.  No
 * slice is "cancel": the strip says how to close.  Questions get no radial:
 * the strip lists each answer on its button.
 *
 * The overlay is RGBA (bytes R, G, B, A); alpha 0 shows the game. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad.h"
#include "pad_bindings.h"
#include "pad_chord.h"

#define GLYPH_W 16 /* the 2x CP437 font */
#define GLYPH_H 32

struct rgba {
    Uint8 r, g, b, a;
};

static const struct rgba col_cross = { 124, 178, 232, 255 };
static const struct rgba col_circle = { 255, 102, 102, 255 };
static const struct rgba col_square = { 240, 140, 210, 255 };
static const struct rgba col_triangle = { 64, 226, 160, 255 };
static const struct rgba col_other = { 205, 205, 215, 255 };
static const struct rgba col_gold = { 240, 196, 64, 255 };
static const struct rgba col_text = { 228, 228, 238, 255 };
static const struct rgba col_chord = { 150, 170, 222, 255 };
static const struct rgba col_bar = { 14, 16, 26, 255 };
static const struct rgba col_rule = { 50, 56, 84, 255 };
static const struct rgba col_disc = { 12, 14, 24, 170 };
static const struct rgba col_edge = { 96, 108, 160, 210 };
static const struct rgba col_wedge = { 70, 84, 150, 120 };
static const struct rgba col_slice = { 26, 30, 48, 225 };
static const struct rgba col_aimed = { 70, 84, 150, 240 };

static Uint32 pixel(SDL_Surface *s, struct rgba c)
{
    return SDL_MapRGBA(s->format, c.r, c.g, c.b, c.a);
}

static void fill(SDL_Surface *s, int x, int y, int w, int h, struct rgba c)
{
    SDL_Rect r = { x, y, w, h };

    SDL_FillRect(s, &r, pixel(s, c));
}

static void dot(SDL_Surface *s, int x, int y, Uint32 p)
{
    if (x >= 0 && y >= 0 && x < s->w && y < s->h)
        ((Uint32 *) ((Uint8 *) s->pixels + y * s->pitch))[x] = p;
}

/* A line `thick` pixels wide. */
static void line(SDL_Surface *s, int x0, int y0, int x1, int y1, int thick,
                 struct rgba c)
{
    Uint32 p = pixel(s, c);
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;

    for (;;) {
        int i, j;

        for (i = 0; i < thick; i++)
            for (j = 0; j < thick; j++)
                dot(s, x0 + i - thick / 2, y0 + j - thick / 2, p);
        if (x0 == x1 && y0 == y1)
            break;
        if (2 * err >= dy)
            err += dy, x0 += sx;
        if (2 * err <= dx)
            err += dx, y0 += sy;
    }
}

static void ring(SDL_Surface *s, int cx, int cy, int r, int thick,
                 struct rgba c)
{
    Uint32 p = pixel(s, c);
    int x, y, outer = r * r, inner = (r - thick) * (r - thick);

    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= outer && x * x + y * y >= inner)
                dot(s, cx + x, cy + y, p);
}

/* A filled disc, row by row. */
static void disc(SDL_Surface *s, int cx, int cy, int r, struct rgba c)
{
    int y;

    for (y = -r; y <= r; y++) {
        int half = (int) sqrt((double) (r * r - y * y));

        fill(s, cx - half, cy + y, 2 * half + 1, 1, c);
    }
}

/* The ring between radii `inner` and `outer`, within 22.5 degrees of
 * compass direction `dir` (0 north, clockwise). */
static void wedge(SDL_Surface *s, int cx, int cy, int inner, int outer,
                  int dir, struct rgba c)
{
    const double pi = 3.14159265358979323846;
    double mid = dir * pi / 4.0;
    Uint32 p = pixel(s, c);
    int x, y;

    for (y = -outer; y <= outer; y++)
        for (x = -outer; x <= outer; x++) {
            int d2 = x * x + y * y;
            double a, diff;

            if (d2 > outer * outer || d2 < inner * inner)
                continue;
            a = atan2((double) x, (double) -y); /* 0 north, clockwise */
            diff = fabs(remainder(a - mid, 2.0 * pi));
            if (diff <= pi / 8.0)
                dot(s, cx + x, cy + y, p);
        }
}

/* A rectangle with fully rounded ends. */
static void pill(SDL_Surface *s, int x, int y, int w, int h, struct rgba c)
{
    int r = h / 2;

    fill(s, x + r, y, w - 2 * r, h, c);
    disc(s, x + r, y + r, r, c);
    disc(s, x + w - r - 1, y + r, r, c);
}

/* A filled triangle, by testing the bounding box. */
static void triangle(SDL_Surface *s, const int *px, const int *py,
                     struct rgba c)
{
    Uint32 p = pixel(s, c);
    int minx = px[0], maxx = px[0], miny = py[0], maxy = py[0], x, y, i;

    for (i = 1; i < 3; i++) {
        minx = px[i] < minx ? px[i] : minx;
        maxx = px[i] > maxx ? px[i] : maxx;
        miny = py[i] < miny ? py[i] : miny;
        maxy = py[i] > maxy ? py[i] : maxy;
    }
    for (y = miny; y <= maxy; y++)
        for (x = minx; x <= maxx; x++) {
            int e0 = (px[1] - px[0]) * (y - py[0]) - (py[1] - py[0]) * (x - px[0]);
            int e1 = (px[2] - px[1]) * (y - py[1]) - (py[2] - py[1]) * (x - px[1]);
            int e2 = (px[0] - px[2]) * (y - py[2]) - (py[0] - py[2]) * (x - px[2]);

            if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0))
                dot(s, x, y, p);
        }
}

/* Text in the 2x CP437 font, its background transparent. */
static int text(SDL_Surface *s, SDL_Surface *font, int x, int y,
                const char *str, struct rgba c)
{
    SDL_Color colours[2];

    colours[0].r = colours[0].g = colours[0].b = 0;
    colours[0].a = 255;
    colours[1].r = c.r, colours[1].g = c.g, colours[1].b = c.b;
    colours[1].a = 255;
    SDL_SetPaletteColors(font->format->palette, colours, 0, 2);
    SDL_SetColorKey(font, SDL_TRUE, 0);
    for (; *str; str++, x += GLYPH_W) {
        unsigned char ch = (unsigned char) *str;
        SDL_Rect src = { (ch % 32) * GLYPH_W, (ch / 32) * GLYPH_H, GLYPH_W,
                         GLYPH_H };
        SDL_Rect dst = { x, y, GLYPH_W, GLYPH_H };

        SDL_BlitSurface(font, &src, s, &dst);
    }
    SDL_SetColorKey(font, SDL_FALSE, 0);
    return x;
}

/* ---- badges ------------------------------------------------------------- */

static const char *badge_word(enum ps5_pad_button b)
{
    switch (b) {
    case PS5_PAD_L1: return "L1";
    case PS5_PAD_R1: return "R1";
    case PS5_PAD_L2: return "L2";
    case PS5_PAD_R2: return "R2";
    case PS5_PAD_L3: return "L3";
    case PS5_PAD_R3: return "R3";
    case PS5_PAD_TOUCHPAD: return "Pad";
    case PS5_PAD_OPTIONS: return "Opt";
    default: return NULL;
    }
}

#define BADGE_DPAD PS5_PAD_BUTTON_COUNT /* the whole d-pad, as one badge */

/* Width of a badge. */
static int badge_width(int b)
{
    const char *w = b < PS5_PAD_BUTTON_COUNT
                        ? badge_word((enum ps5_pad_button) b) : NULL;

    return w ? (int) strlen(w) * GLYPH_W + 12 : 32;
}

/* A button's badge, its top left at (x, y), 32 high; returns its right. */
int ps5_pad_draw_badge(SDL_Surface *s, SDL_Surface *font, int x, int y, int b,
                       int gold)
{
    int cx = x + 16, cy = y + 16;
    struct rgba c = gold ? col_gold : col_other;

    switch (b) {
    case PS5_PAD_CROSS:
        line(s, cx - 10, cy - 10, cx + 10, cy + 10, 4, col_cross);
        line(s, cx - 10, cy + 10, cx + 10, cy - 10, 4, col_cross);
        break;
    case PS5_PAD_CIRCLE:
        ring(s, cx, cy, 13, 4, col_circle);
        break;
    case PS5_PAD_SQUARE:
        line(s, cx - 11, cy - 11, cx + 11, cy - 11, 4, col_square);
        line(s, cx + 11, cy - 11, cx + 11, cy + 11, 4, col_square);
        line(s, cx + 11, cy + 11, cx - 11, cy + 11, 4, col_square);
        line(s, cx - 11, cy + 11, cx - 11, cy - 11, 4, col_square);
        break;
    case PS5_PAD_TRIANGLE:
        line(s, cx, cy - 12, cx + 13, cy + 10, 4, col_triangle);
        line(s, cx + 13, cy + 10, cx - 13, cy + 10, 4, col_triangle);
        line(s, cx - 13, cy + 10, cx, cy - 12, 4, col_triangle);
        break;
    case PS5_PAD_UP:
    case PS5_PAD_DOWN:
    case PS5_PAD_LEFT:
    case PS5_PAD_RIGHT: {
        /* one arrow, pointing its way */
        static const int ax[4][3] = { { 0, -12, 12 }, { 0, -12, 12 },
                                      { -12, 8, 8 }, { 12, -8, -8 } };
        static const int ay[4][3] = { { -12, 8, 8 }, { 12, -8, -8 },
                                      { 0, -12, 12 }, { 0, -12, 12 } };
        int k = b - PS5_PAD_UP, px[3], py[3], i;

        for (i = 0; i < 3; i++)
            px[i] = cx + ax[k][i], py[i] = cy + ay[k][i];
        triangle(s, px, py, c);
        break;
    }
    case BADGE_DPAD: { /* a plus */
        fill(s, cx - 4, cy - 13, 8, 26, c);
        fill(s, cx - 13, cy - 4, 26, 8, c);
        break;
    }
    default: {
        const char *w = badge_word((enum ps5_pad_button) b);
        int width = badge_width(b);

        line(s, x, y, x + width - 1, y, 2, c);
        line(s, x, y + 31, x + width - 1, y + 31, 2, c);
        line(s, x, y, x, y + 31, 2, c);
        line(s, x + width - 1, y, x + width - 1, y + 31, 2, c);
        text(s, font, x + 6, y, w ? w : "?", c);
        return x + width;
    }
    }
    return x + 32;
}

/* ---- the hint strip ------------------------------------------------------ */

struct hint {
    int badge; /* a ps5_pad_button, or BADGE_DPAD; -1 for text alone */
    int gold;
    char label[48];
};

#define MAX_HINTS 16

static void hint_add(struct hint *h, int *n, int b, int gold,
                     const char *label)
{
    int i;

    if (*n >= MAX_HINTS)
        return;
    for (i = 0; i < *n; i++) /* the d-pad's four "Move" rows: one hint */
        if (h[i].badge == BADGE_DPAD && b == BADGE_DPAD
            && strcmp(h[i].label, label) == 0)
            return;
    h[*n].badge = b;
    h[*n].gold = gold;
    snprintf(h[*n].label, sizeof h[*n].label, "%s", label);
    (*n)++;
}

/* What the strip shows for the screen in front of the player. */
static int hints_for(const struct ps5_pad_view *v, struct hint *h)
{
    const struct ps5_pad_bindings *b = ps5_pad_bindings_get();
    int n = 0, i;

    if (v->radial_open && v->radial_held) {
        hint_add(h, &n, -1, 0, "Release to choose, centre to cancel");
        return n;
    }
    if (v->question) { /* each answer on its button; Circle else cancels */
        static const enum ps5_pad_button order[PS5_PAD_SLOTS] = {
            PS5_PAD_CROSS, PS5_PAD_CIRCLE, PS5_PAD_TRIANGLE, PS5_PAD_SQUARE,
            PS5_PAD_UP,    PS5_PAD_RIGHT,  PS5_PAD_DOWN,     PS5_PAD_LEFT,
        };

        for (i = 0; i < PS5_PAD_SLOTS; i++)
            if (v->radial.slots[order[i]].used)
                hint_add(h, &n, order[i], 0, v->radial.slots[order[i]].label);
        /* Circle escapes, unless an answer took it; not hinted when an
           answer already says "Cancel" (Escape answers the same) */
        for (i = 0; i < PS5_PAD_SLOTS; i++)
            if (v->radial.slots[i].used
                && strcmp(v->radial.slots[i].label, "Cancel") == 0)
                break;
        if (!v->radial.slots[PS5_PAD_CIRCLE].used && i == PS5_PAD_SLOTS)
            hint_add(h, &n, PS5_PAD_CIRCLE, 0, "Cancel");
        return n;
    }
    if (v->radial_open) {
        hint_add(h, &n, PS5_PAD_CROSS, 0, "Choose");
        if (v->pages > 1 && v->context == PS5_PAD_CTX_MAP) {
            char page[32];

            snprintf(page, sizeof page, "Page %d/%d", v->page + 1, v->pages);
            hint_add(h, &n, PS5_PAD_L1, 0, "");
            hint_add(h, &n, PS5_PAD_R1, 0, page);
        }
        hint_add(h, &n, PS5_PAD_CIRCLE, 0, "Close");
        return n;
    }
    if (v->map_aim >= 0 && v->map_aim < 8
        && v->layer != PS5_PAD_LAYER_L1) {
        static const char *const directions[] = {
            "N", "NE", "E", "SE", "S", "SW", "W", "NW"
        };

        hint_add(h, &n, PS5_PAD_CROSS, 0, directions[v->map_aim]);
        hint_add(h, &n, PS5_PAD_R1, 0, "Run");
        return n;
    }
    if (v->layer != PS5_PAD_LAYER_NONE) /* the held layer, in gold */
        hint_add(h, &n, v->layer == PS5_PAD_LAYER_L1 ? PS5_PAD_L1 : PS5_PAD_R1,
                 1, "");
    if (v->context == PS5_PAD_CTX_MAP && v->layer == PS5_PAD_LAYER_NONE) {
        /* the layers first: they lead to everything else */
        hint_add(h, &n, PS5_PAD_L1, 0, "Items");
        hint_add(h, &n, PS5_PAD_R1, 0, "Fight/Magic");
    }
    for (i = 0; i < b->count; i++) {
        const struct ps5_pad_binding *r = &b->rows[i];
        const char *label = r->label;
        int is_dpad = r->button >= PS5_PAD_UP && r->button <= PS5_PAD_RIGHT;
        int is_move = is_dpad && strcmp(r->action.arg, "move") == 0;

        if (r->context != v->context || r->layer != v->layer)
            continue;
        /* Walking and message history leave room for the action hints. */
        if (v->context == PS5_PAD_CTX_MAP && v->layer == PS5_PAD_LAYER_NONE
            && (is_move || r->button == PS5_PAD_TOUCHPAD))
            continue;
        if (v->context == PS5_PAD_CTX_MAP && v->layer == PS5_PAD_LAYER_NONE
            && r->button == PS5_PAD_CROSS && !strcmp(label, "Act here"))
            label = "Act";
        hint_add(h, &n, is_move ? BADGE_DPAD : (int) r->button, 0, label);
    }
    return n;
}

static int hint_width(const struct hint *h)
{
    int w = h->badge >= 0 ? badge_width(h->badge) : 0;

    if (h->label[0])
        w += (h->badge >= 0 ? 10 : 0) + (int) strlen(h->label) * GLYPH_W;
    return w;
}

static void draw_strip(SDL_Surface *s, SDL_Surface *font, int top,
                       const struct ps5_pad_view *v)
{
    struct hint h[MAX_HINTS];
    int n = hints_for(v, h), total = 0, gap = 44, x, y, i;
    int min_gap = v->context == PS5_PAD_CTX_MAP && !v->radial_open
                  && v->layer == PS5_PAD_LAYER_NONE ? 8 : 16;

    fill(s, 0, top, s->w, s->h - top, col_bar);
    fill(s, 0, top, s->w, 2, col_rule);
    /* drop hints from the end until the rest fit with a small gap */
    for (;;) {
        total = 0;
        for (i = 0; i < n; i++)
            total += hint_width(&h[i]);
        if (n <= 1 || total + min_gap * (n - 1) <= s->w - 64)
            break;
        n--;
    }
    if (n > 1 && total + gap * (n - 1) > s->w - 64)
        gap = (s->w - 64 - total) / (n - 1);
    total += n > 1 ? gap * (n - 1) : 0;
    x = (s->w - total) / 2;
    y = top + (s->h - top - GLYPH_H) / 2 + 1;
    for (i = 0; i < n; i++) {
        if (h[i].badge >= 0)
            x = ps5_pad_draw_badge(s, font, x, y, h[i].badge, h[i].gold);
        if (h[i].label[0])
            x = text(s, font, x + (h[i].badge >= 0 ? 10 : 0), y, h[i].label,
                     col_text);
        x += gap;
    }
}

/* ---- the radial ---------------------------------------------------------- */

static SDL_Rect draw_radial(SDL_Surface *s, SDL_Surface *font, int top,
                            const struct ps5_pad_view *v)
{
    int cx = s->w / 2, cy = top / 2;
    int radius = top / 2 - 120 < 300 ? top / 2 - 120 : 300;
    int outer = radius + 56, hub = 0, slot;
    SDL_Rect area = { cx - outer, cy - outer, 2 * outer + 1, 2 * outer + 1 };

    /* the disc, its edge, and the wedge the stick points at */
    disc(s, cx, cy, outer, col_disc);
    ring(s, cx, cy, outer, 3, col_edge);
    /* the hub: what this radial is */
    if (v->radial.title[0]) {
        int tw = (int) strlen(v->radial.title) * GLYPH_W;

        hub = tw / 2 + 24 > 72 ? tw / 2 + 24 : 72;
        if (hub > radius - 40)
            hub = radius - 40;
    }
    if (v->aim >= 0)
        wedge(s, cx, cy, hub > 0 ? hub : 24, outer - 3, v->aim, col_wedge);
    if (v->radial.title[0]) {
        int tw = (int) strlen(v->radial.title) * GLYPH_W;

        disc(s, cx, cy, hub, col_slice);
        ring(s, cx, cy, hub, 2, col_edge);
        text(s, font, cx - tw / 2, cy - GLYPH_H / 2, v->radial.title,
             col_text);
    }

    for (slot = 0; slot < PS5_PAD_SLOTS; slot++) {
        const struct ps5_pad_slot *sl = &v->radial.slots[slot];
        int dir = ps5_pad_button_dir((enum ps5_pad_button) slot);
        double a = dir * 3.14159265358979323846 / 4.0;
        int lw, cw, w, h = sl->chord[0] ? 84 : 52, bx, by;
        SDL_Rect box;

        if (!sl->used || dir < 0)
            continue;
        lw = (int) strlen(sl->label) * GLYPH_W;
        cw = (int) strlen(sl->chord) * GLYPH_W;
        w = 16 + 32 + 12 + (lw > cw ? lw : cw) + 28;
        bx = cx + (int) lround(radius * sin(a)) - w / 2;
        by = cy - (int) lround(radius * cos(a)) - h / 2;
        if (bx < 8)
            bx = 8;
        if (bx + w > s->w - 8)
            bx = s->w - 8 - w;
        pill(s, bx, by, w, h, dir == v->aim ? col_aimed : col_slice);
        ps5_pad_draw_badge(s, font, bx + 16, by + 10, slot, 0);
        text(s, font, bx + 16 + 32 + 12, by + 10, sl->label, col_text);
        if (sl->chord[0])
            text(s, font, bx + 16 + 32 + 12, by + 10 + GLYPH_H, sl->chord,
                 col_chord);
        box.x = bx, box.y = by, box.w = w, box.h = h;
        SDL_UnionRect(&area, &box, &area);
    }
    if (area.x < 0)
        area.w += area.x, area.x = 0;
    if (area.y < 0)
        area.h += area.y, area.y = 0;
    if (area.x + area.w > s->w)
        area.w = s->w - area.x;
    if (area.y + area.h > top)
        area.h = top - area.y;
    return area;
}

/* Clear the overlay and draw what the pad shows now; returns the area
 * drawn (the strip and any radial), for the presenter to copy. */
SDL_Rect ps5_pad_draw_overlay(SDL_Surface *overlay, SDL_Surface *font,
                              int top, uint32_t now_ms)
{
    struct ps5_pad_view v;
    SDL_Rect area = { 0, top, overlay->w, overlay->h - top };

    ps5_pad_view_get(&v, now_ms);
    SDL_FillRect(overlay, NULL, 0);
    draw_strip(overlay, font, top, &v);
    if (v.radial_open) {
        SDL_Rect r = draw_radial(overlay, font, top, &v);

        SDL_UnionRect(&area, &r, &area);
    }
    return area;
}
