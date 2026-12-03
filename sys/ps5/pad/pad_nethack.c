/* sys/ps5/pad: the game's state, for the pad module (pad.c has no NetHack
 * headers; this file has no SDL).  Built with NetHack's includes. */
#include "hack.h"
#include "func_tab.h"

#include "pad_hooks.h"

int ps5_pad_here_trim;
int ps5_pad_context_radial_next;
int ps5_pad_look_cursor;

/* The key a command is bound to now, by extended-command name: NetHack's
 * own table, so number_pad and BIND are respected.  A meta key (M-p for
 * #pray) cannot be typed through PDCurses's text input: 0, and the pad
 * sends "#name" and Return instead (Polypiled executeExtendedCommand). */
int
ps5_pad_nh_resolve(const char *ecname, char *key)
{
    const struct ext_func_tab *ec;

    for (ec = extcmdlist; ec->ef_txt; ec++) {
        if (!strcmp(ec->ef_txt, ecname)) {
            char k = cmd_from_func(ec->ef_funct);

            if (k && (unsigned char) k < 0x80) {
                *key = k;
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

enum ps5_pad_input
ps5_pad_nh_input(void)
{
    switch (program_state.input_state) {
    case commandInp:
        return PS5_PAD_IN_COMMAND;
    case getposInp:
        return PS5_PAD_IN_GETPOS;
    case getdirInp:
        return PS5_PAD_IN_GETDIR;
    default:
        return PS5_PAD_IN_OTHER;
    }
}

int
ps5_pad_nh_number_pad(void)
{
    return iflags.num_pad ? 1 : 0;
}


char
ps5_pad_nh_inspect_key(void)
{
    return ps5_pad_look_cursor && program_state.input_state == getposInp
               ? gc.Cmd.spkeys[NHKF_GETPOS_PICK_V] : 0;
}

int
ps5_pad_nh_aimconfirm(void)
{
    return iflags.ps5_aimconfirm != 0;
}
