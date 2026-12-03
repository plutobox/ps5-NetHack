/* sys/ps5/pad: the DualSense, wired into the native title (pad.c).
 *
 * pad.c owns the one struct ps5_pad: the bindings, the chord tracker, the
 * sticks, the context stack and any open radial.  ps5main.c feeds it SDL's
 * joystick events and calls ps5_pad_poll() whenever it reads the pad;
 * curses reports what it shows through pad_hooks.h.  Everything a fired
 * binding sends reaches PDCurses as ordinary SDL key events.
 *
 * Which screen a press belongs to: what curses pushed, or else NetHack's
 * input state (command, getpos, getdir) as last seen.  NetHack sets it just
 * before it waits and resets it to "other" once it has the key, so "other"
 * is ignored: a press arriving while a turn is processed (a held d-pad
 * walking) still counts as being on the map.  Every other wait for a key is
 * pushed by curses (menus, questions, >>, text, single-key prompts).
 *
 * Radials (spec "Radials"): held ones (L1/R1 layers; the context radial
 * opened while Cross is still down; the direction radial opened while R2 is
 * down) choose the aimed slice when their button is released and cancel
 * when released with the stick centred.  Clicked ones (the command pages,
 * a context radial opened after Cross was let go) choose the aimed slice
 * with Cross and close with Circle.  While a layer is held or a radial is
 * open the left stick only aims.  Questions are no radial: each answer is
 * pressed on its own button (pad_slots.h), listed in the hint strip. */
#ifndef PS5_PAD_H
#define PS5_PAD_H

#include <SDL.h>

#include "pad_hooks.h"
#include "pad_slots.h"

void ps5_pad_init(void);
/* 1 if the event was the pad's (every joystick event is). */
int ps5_pad_handle_event(const SDL_Event *e);
/* The same, at a given time (host tests, the debug script). */
int ps5_pad_handle_event_at(const SDL_Event *e, uint32_t now_ms);
/* Repeats, settles, long presses, radial timing and the context. */
void ps5_pad_poll(uint32_t now_ms);
/* The controller went away: nothing stays held. */
/* Native ABI for the upstream GnollHack Aim and Confirm stepper. */
enum ps5_pad_aim_op {
    PS5_PAD_AIM_RESET, PS5_PAD_AIM_SET, PS5_PAD_AIM_SECTOR,
    PS5_PAD_AIM_PRESS, PS5_PAD_AIM_RELEASE, PS5_PAD_AIM_POLL
};
void ps5_pad_set_aim_backend(int (*step)(int op, int value, uint32_t now));
void ps5_pad_reset(void);

/* What the overlay shows (pad_draw.c). */
struct ps5_pad_view {
    int map_aim; /* compass sector while Aim and Confirm is active */
    enum ps5_pad_context context;
    enum ps5_pad_layer layer;   /* held layer, NONE if none */
    int radial_open;            /* a radial is to be drawn */
    int radial_held;            /* chosen on release, not with Cross */
    int question;               /* radial holds a question's answers, by
                                   button; shown in the strip only */
    int aim;                    /* aimed slice direction, -1 centred */
    int page, pages;            /* command pages: which, how many */
    struct ps5_pad_radial radial;
};
void ps5_pad_view_get(struct ps5_pad_view *v, uint32_t now_ms);
const struct ps5_pad_bindings *ps5_pad_bindings_get(void);
/* 1 once if what the overlay shows has changed since the last call. */
int ps5_pad_overlay_dirty(void);
int ps5_pad_draw_badge(SDL_Surface *surface, SDL_Surface *font, int x, int y,
                       int button, int gold);
/* pad_draw.c: clear the overlay (RGBA, the screen's size) and draw the hint
 * strip from row `top` down and any radial above it, with the 2x CP437
 * font; returns the area drawn. */
SDL_Rect ps5_pad_draw_overlay(SDL_Surface *overlay, SDL_Surface *font,
                              int top, uint32_t now_ms);

#endif /* PS5_PAD_H */
