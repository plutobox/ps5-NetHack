/* sys/ps5/pad: what NetHack's own code calls (win/curses, src/cmd.c, under
 * PS5_CONTROLLER), and what the pad module asks of NetHack.  No SDL here:
 * the curses files include this.
 *
 *   ps5_pad_hook_*         pad.c: curses reports what it shows
 *   ps5_pad_nh_*           pad_nethack.c: the game's state, for pad.c
 *   ps5_text_input         sys/ps5/ps5main.c: the system keyboard
 *
 * Curses pushes a context when a menu, question, >> or text prompt opens
 * and pops it when it closes (pad_context.h); every open has its close on
 * all of that function's return paths. */
#ifndef PS5_PAD_HOOKS_H
#define PS5_PAD_HOOKS_H

#include "pad_context.h"
#include "pad_dispatch.h"
#include "pad_types.h"

/* Menu operations reach curses as this key (PDCurses's KEY_F(1)), once per
 * queued operation; ps5_pad_hook_menu_op_take() says which.  No other
 * function key means anything. */
#define PS5_PAD_WAKE_SDLK_IS_F1 1

void ps5_pad_hook_push(enum ps5_pad_context c);
void ps5_pad_hook_pop(enum ps5_pad_context c);
/* A single-key prompt: pushes QUESTION (answers on buttons) or PROMPT and
 * returns it, or PS5_PAD_CTX_COUNT when nothing was pushed (no choices:
 * NetHack's own input state decides, as for "In what direction?"). */
enum ps5_pad_context ps5_pad_hook_question(const char *prompt,
                                           const char *choices, char def);
/* A pick-one menu of n entries that may show as the context radial; 1 if
 * it does (the caller then pushes PS5_PAD_CTX_CONTEXT_MENU), 0 if not.
 * Only when ps5_pad_context_radial_next is set, which it clears.  With
 * one entry there is no radial: its key is sent at once, and 1 returned,
 * so the menu reads it as the choice. */
int ps5_pad_hook_menu(const char *const *labels, const char *selectors,
                      int n);
enum ps5_pad_menu_op ps5_pad_hook_menu_op_take(void);
/* After a system dialog (the keyboard) that held the screen without SDL
 * reading the pad: catch up on its events while the dialog's context is
 * still pushed, so presses made during it belong to it. */
void ps5_pad_hook_resume(void);

/* Set by the pad when it sends #herecmdmenu from the context button: the
 * menu lists only the square's own actions (src/cmd.c reads and clears). */
extern int ps5_pad_here_trim;
/* Set by src/cmd.c before its #herecmdmenu/#therecmdmenu menu: that menu,
 * and no other, may show as the context radial. */
extern int ps5_pad_context_radial_next;
#define PS5_PAD_ITEM_ACTION_RADIAL 2
const char *ps5_item_action_label(int action);

/* pad_nethack.c */
int ps5_pad_nh_resolve(const char *ecname, char *key);
enum ps5_pad_input ps5_pad_nh_input(void);
int ps5_pad_nh_number_pad(void);
int ps5_pad_nh_aimconfirm(void);
extern int ps5_pad_look_cursor;
char ps5_pad_nh_inspect_key(void);

/* sys/ps5/ps5main.c: a line from the system keyboard; 1 typed, 0
 * cancelled, -1 unavailable. */
int ps5_text_input(const char *prompt, char *answer, int size);

#endif /* PS5_PAD_HOOKS_H */
