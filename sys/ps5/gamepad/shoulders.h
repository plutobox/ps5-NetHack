#ifndef ROGUELIKE_GAMEPAD_SHOULDERS_H
#define ROGUELIKE_GAMEPAD_SHOULDERS_H

enum gp_shoulder {
    GP_SHOULDER_NONE = 0,
    GP_SHOULDER_LEFT = 1,
    GP_SHOULDER_RIGHT = 2
};

struct gp_shoulders {
    unsigned held;
    enum gp_shoulder pending;
};

void gp_shoulders_press(struct gp_shoulders *, enum gp_shoulder, int map);
enum gp_shoulder gp_shoulders_release(struct gp_shoulders *,
                                      enum gp_shoulder, int map);

#endif
