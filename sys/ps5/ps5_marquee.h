#ifndef PS5_MARQUEE_H
#define PS5_MARQUEE_H

#include <stdint.h>

enum {
    PS5_MARQUEE_STEP_MS = 160,
    PS5_MARQUEE_START_PAUSE = 8,
    PS5_MARQUEE_END_PAUSE = 6,
};

struct ps5_marquee {
    uint32_t started, step;
    int running;
};

static inline int
ps5_marquee_tick(struct ps5_marquee *clock, uint32_t now)
{
    uint32_t next;

    if (!clock->running) {
        clock->started = now;
        clock->running = 1;
    }
    next = (now - clock->started) / PS5_MARQUEE_STEP_MS;
    if (next == clock->step)
        return 0;
    clock->step = next;
    return next > PS5_MARQUEE_START_PAUSE;
}

static inline unsigned
ps5_marquee_offset(const struct ps5_marquee *clock, unsigned hidden)
{
    unsigned phase = clock->step % (PS5_MARQUEE_START_PAUSE + hidden
                                     + PS5_MARQUEE_END_PAUSE);

    if (phase <= PS5_MARQUEE_START_PAUSE)
        return 0;
    phase -= PS5_MARQUEE_START_PAUSE;
    return phase < hidden ? phase : hidden;
}

int ps5_popup_marquee_tick(uint32_t now);
void ps5_inventory_marquee_tick(uint32_t now, int visible);

#endif
