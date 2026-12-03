#ifndef ROGUELIKE_GAMEPAD_MENU_FOCUS_H
#define ROGUELIKE_GAMEPAD_MENU_FOCUS_H

/* The host owns rows and returns adjacent rows in display order. */
struct gp_menu_rows {
    void *(*adjacent)(void *row, int direction);
    int (*selectable)(const void *row);
    int (*heading)(const void *row);
    int (*page)(const void *row);
};

void *gp_menu_first(const struct gp_menu_rows *, void *first, int page);
void *gp_menu_last(const struct gp_menu_rows *, void *first);
void *gp_menu_step(const struct gp_menu_rows *, void *focus, int direction);
void *gp_menu_section(const struct gp_menu_rows *, void *first, void *focus,
                      int direction);

#endif
