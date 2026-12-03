/*
 * Focus traversal adapted from GnollHack's controller menu navigation and
 * NetHack PS5's curses adapter, 2026-12-03. See the GnollHack license.
 */
#include <stddef.h>
#include "menu-focus.h"

void *
gp_menu_first(const struct gp_menu_rows *rows, void *first, int page)
{
    void *row;

    for (row = first; row; row = rows->adjacent(row, 1))
        if (rows->selectable(row) && (!page || rows->page(row) == page))
            return row;
    return NULL;
}

void *
gp_menu_last(const struct gp_menu_rows *rows, void *first)
{
    void *row, *last = NULL;

    for (row = first; row; row = rows->adjacent(row, 1))
        if (rows->selectable(row))
            last = row;
    return last;
}

void *
gp_menu_step(const struct gp_menu_rows *rows, void *focus, int direction)
{
    void *row = focus;

    while (row && (row = rows->adjacent(row, direction)))
        if (rows->selectable(row))
            return row;
    return NULL;
}

void *
gp_menu_section(const struct gp_menu_rows *rows, void *first, void *focus,
                int direction)
{
    void *row = focus;
    int passed_heading = direction > 0;

    while (row && (row = rows->adjacent(row, direction))) {
        void *candidate;

        if (!rows->heading(row))
            continue;
        if (!passed_heading) {
            passed_heading = 1;
            continue;
        }
        for (candidate = rows->adjacent(row, 1);
             candidate && !rows->heading(candidate);
             candidate = rows->adjacent(candidate, 1))
            if (rows->selectable(candidate))
                return candidate;
    }
    if (direction < 0 && passed_heading)
        for (row = first; row && !rows->heading(row);
             row = rows->adjacent(row, 1))
            if (rows->selectable(row))
                return row;
    return NULL;
}
