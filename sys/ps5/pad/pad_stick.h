/* sys/ps5/pad: the analog sticks as directions (after Amphitere
 * AxisNormalizer.processLeftStick and GamepadDispatcher's settle).
 *
 * The left stick gives one of eight octants, 0..7 = N, NE, E, SE, S, SW, W,
 * NW, or -1 when centred:
 *  - it enters a direction at magnitude PS5_PAD_STICK_ENTER (0.40) and
 *    leaves it below PS5_PAD_STICK_EXIT (0.25), so resting near the edge
 *    does not flicker;
 *  - a committed octant is kept until the angle is PS5_PAD_STICK_HYSTERESIS
 *    (pi/24) past its boundary;
 *  - the first push from centre waits PS5_PAD_STICK_SETTLE_MS (50 ms) and
 *    commits the octant the stick has reached by then: a thumb sweeping
 *    from centre to north-east through north moves once, north-east.
 *    Later octant changes are immediate.
 * Axes are SDL's, scaled to -1..1, y positive downwards.
 *
 * `full` reports a push of PS5_PAD_STICK_FULL or more, for getpos's jump of
 * 8 squares (GnollHack "Choosing a position"). */
#ifndef PS5_PAD_STICK_H
#define PS5_PAD_STICK_H

#include "pad_types.h"

struct ps5_pad_stick {
    int octant;            /* committed octant, -1 centred */
    int pending;           /* octant waiting out the settle, -1 none */
    uint32_t settle_until; /* when the pending octant commits */
    int committed;         /* the stick has left centre and committed */
    int full;              /* last magnitude was a full push */
};

struct ps5_pad_stick_event {
    int changed; /* the committed octant changed */
    int octant;  /* the new one, -1 centred */
    int full;
};

void ps5_pad_stick_reset(struct ps5_pad_stick *s);
struct ps5_pad_stick_event ps5_pad_stick_update(struct ps5_pad_stick *s,
                                                float x, float y,
                                                uint32_t now_ms);
struct ps5_pad_stick_event ps5_pad_stick_poll(struct ps5_pad_stick *s,
                                              uint32_t now_ms);
/* The right stick: an octant, or -1 inside PS5_PAD_RSTICK_DEADZONE. */
int ps5_pad_rstick_dir(float x, float y);

#endif /* PS5_PAD_STICK_H */
