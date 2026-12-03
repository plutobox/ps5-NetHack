/*
 * Adapted 2026-12-02 from GnollHack GamePage.Gamepad.cs, revision
 * 734245aaf95d323cf73b1bd84cfe6a9c5c66aa32.
 * GnollHack General Public License. See submodules/gnollhack/LICENSE.md.
 */
#include "shoulders.h"

void
gp_shoulders_press(struct gp_shoulders *state, enum gp_shoulder button, int map)
{
    if (button == GP_SHOULDER_NONE) {
        state->pending = GP_SHOULDER_NONE;
        return;
    }
    if (state->held & button)
        return;
    state->pending = map && state->held ? button : GP_SHOULDER_NONE;
    state->held |= button;
}

enum gp_shoulder
gp_shoulders_release(struct gp_shoulders *state, enum gp_shoulder button,
                     int map)
{
    enum gp_shoulder opener;

    if (!(state->held & button))
        return GP_SHOULDER_NONE;
    opener = map ? state->pending : GP_SHOULDER_NONE;
    state->held &= ~button;
    state->pending = GP_SHOULDER_NONE;
    return opener;
}
