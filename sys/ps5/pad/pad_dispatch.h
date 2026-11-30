/* sys/ps5/pad: a fired binding into what NetHack is sent.
 *
 * Commands go by extended-command name, as Polypiled's
 * input-commands.ts executeExtendedCommand does: the key the command is
 * bound to now (resolved through NetHack's own table, so number_pad and
 * BIND are respected), or "#name" and Return when it has no key, which
 * needs OPTIONS=!extmenu (nethackrc).
 *
 * Directions are 0..7 = N, NE, E, SE, S, SW, W, NW; their keys are
 * k u l n j b h y, or 8 9 6 3 2 1 4 7 with number_pad (Amphitere
 * pseudoToNhDir).  Two adjacent d-pad directions held together make the
 * diagonal (Amphitere synthDiagonals).  On the map, L2 held puts the run
 * prefix before a move (Polypiled run_modifier); picking a spot, a full
 * stick push moves the cursor 8 squares, NetHack's capital letters
 * (GnollHack "Choosing a position").
 *
 * pad:here is the context button: #herecmdmenu, trimmed to the square's
 * own actions (here_trim tells src/cmd.c); with the right stick aimed,
 * #therecmdmenu and that direction.  Menu and text actions become a
 * ps5_pad_menu_op for the curses menu hook. */
#ifndef PS5_PAD_DISPATCH_H
#define PS5_PAD_DISPATCH_H

#include "pad_types.h"

typedef int (*ps5_pad_resolve_fn)(const char *ecname, char *key);

enum ps5_pad_menu_op {
    PS5_PAD_MENU_NONE,
    PS5_PAD_MENU_FOCUS_UP,
    PS5_PAD_MENU_FOCUS_DOWN,
    PS5_PAD_MENU_PAGE_PREV,
    PS5_PAD_MENU_PAGE_NEXT,
    PS5_PAD_MENU_SECTION_PREV,
    PS5_PAD_MENU_SECTION_NEXT,
    PS5_PAD_MENU_FIRST,
    PS5_PAD_MENU_LAST,
    PS5_PAD_MENU_SELECT,
    PS5_PAD_MENU_TOGGLE,
    PS5_PAD_MENU_COUNT,
    PS5_PAD_MENU_OK,
    PS5_PAD_MENU_ALL_NONE
};

struct ps5_pad_out {
    char keys[48];
    int nkeys;
    enum ps5_pad_menu_op menu_op;
    int open_pages; /* Options: open the command pages */
    int here_trim;  /* the #herecmdmenu sent wants only the square's own */
};

int ps5_pad_dispatch_dir(unsigned held_dpad);
char ps5_pad_dispatch_dir_key(int dir, int number_pad);
void ps5_pad_dispatch(const struct ps5_pad_action *a,
                      enum ps5_pad_context ctx, int move_dir, int full_push,
                      int run_held, int aim_dir, ps5_pad_resolve_fn resolve,
                      int number_pad, struct ps5_pad_out *out);

#endif /* PS5_PAD_DISPATCH_H */
