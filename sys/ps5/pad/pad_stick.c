/* sys/ps5/pad: the analog sticks as directions.  Rules in pad_stick.h. */
#include <math.h>

#include "pad_stick.h"

#define PI 3.14159265358979323846
#define OCTANT_SPAN (PI / 4.0)

/* Compass angle of a stick position: 0 north, clockwise, in [0, 2 pi). */
static double compass_angle(float x, float y)
{
    double a = atan2((double) x, (double) -y);

    return a < 0 ? a + 2 * PI : a;
}

static int octant_of(double angle)
{
    return (int) floor((angle + OCTANT_SPAN / 2) / OCTANT_SPAN) & 7;
}

static double angle_diff(double a, double b)
{
    double d = fabs(a - b);

    return d > PI ? 2 * PI - d : d;
}

static struct ps5_pad_stick_event event(const struct ps5_pad_stick *s,
                                        int changed)
{
    struct ps5_pad_stick_event e;

    e.changed = changed;
    e.octant = s->octant;
    e.full = s->full;
    return e;
}

void ps5_pad_stick_reset(struct ps5_pad_stick *s)
{
    s->octant = -1;
    s->pending = -1;
    s->settle_until = 0;
    s->committed = 0;
    s->full = 0;
}

static struct ps5_pad_stick_event commit_pending(struct ps5_pad_stick *s)
{
    s->octant = s->pending;
    s->pending = -1;
    s->committed = 1;
    return event(s, 1);
}

struct ps5_pad_stick_event ps5_pad_stick_update(struct ps5_pad_stick *s,
                                                float x, float y,
                                                uint32_t now_ms)
{
    double mag = sqrt((double) x * x + (double) y * y);
    double angle = compass_angle(x, y);
    int raw = octant_of(angle);

    s->full = mag >= PS5_PAD_STICK_FULL;

    if (s->octant >= 0) { /* committed: exit and octant hysteresis */
        if (mag < PS5_PAD_STICK_EXIT) {
            s->octant = -1;
            s->committed = 0;
            return event(s, 1);
        }
        if (raw != s->octant
            && angle_diff(angle, s->octant * OCTANT_SPAN)
                   > OCTANT_SPAN / 2 + PS5_PAD_STICK_HYSTERESIS) {
            s->octant = raw;
            return event(s, 1);
        }
        return event(s, 0);
    }

    if (s->pending >= 0) { /* first push, settling */
        if (mag < PS5_PAD_STICK_EXIT) {
            s->pending = -1;
            return event(s, 0);
        }
        s->pending = raw;
        if ((int32_t) (now_ms - s->settle_until) >= 0)
            return commit_pending(s);
        return event(s, 0);
    }

    if (mag >= PS5_PAD_STICK_ENTER) {
        s->pending = raw;
        s->settle_until = now_ms + PS5_PAD_STICK_SETTLE_MS;
    }
    return event(s, 0);
}

struct ps5_pad_stick_event ps5_pad_stick_poll(struct ps5_pad_stick *s,
                                              uint32_t now_ms)
{
    if (s->pending >= 0 && (int32_t) (now_ms - s->settle_until) >= 0)
        return commit_pending(s);
    return event(s, 0);
}

int ps5_pad_rstick_dir(float x, float y)
{
    double mag = sqrt((double) x * x + (double) y * y);

    return mag < PS5_PAD_RSTICK_DEADZONE ? -1
                                         : octant_of(compass_angle(x, y));
}
