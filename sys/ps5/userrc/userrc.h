/* sys/ps5/userrc: options the player changes in game, kept across
 * restarts and reinstalls of the native title.
 *
 * Why: the title's .nethackrc ships read-only in /app0 and every install
 * replaces it, so NetHack's own #saveoptions cannot work (and it would
 * drop every comment and default rule anyway).  Instead:
 *
 *   /app0/.nethackrc                 the shipped defaults
 *   /data/nethack-ps5/nethackrc      the player's changes (PS5_USERRC_PATH);
 *                                    /data survives reinstalling, updating
 *                                    and deleting the title.  Delete it to
 *                                    get the defaults back.
 *   /download0/nethack/nethackrc.merged
 *                                    defaults, then the player's changes,
 *                                    written at startup and given to NetHack
 *                                    as NETHACKOPTIONS=@path.  NetHack
 *                                    refuses an option set twice ("boolean
 *                                    option specified multiple times"), so
 *                                    each option the player's file sets is
 *                                    taken out of the defaults' lines (the
 *                                    defaults must negate with '!', not
 *                                    "no").
 *
 * When NetHack's options menu closes, src/options.c passes a snapshot of
 * every option from before the menu and one from after (one line each, in
 * config-file form) to ps5_options_changed() in ps5main.c, which calls
 * ps5_userrc_update() and writes the result.  Before/after is per menu
 * session, so restoring a save (which brings its own persistent options)
 * never counts as a change.
 *
 * Lines are of two kinds:
 *   keyed  OPTIONS=name, OPTIONS=!name, OPTIONS=name:value (one value per
 *          name; hilite_status excepted).  A changed key replaces that
 *          key's line in the player file, or is appended.
 *   list   everything else: MENUCOLOR=, MSGTYPE=, OPTIONS=hilite_status:,
 *          autopickup_exception=, BIND=, SYMBOLS=, and any line the player
 *          wrote by hand that sets several options at once.  An added line
 *          is appended; a removed line is dropped only if it is in the
 *          player file.  A rule from the shipped defaults cannot be removed
 *          this way: NetHack's config has no syntax to remove one.
 * Comments and blank lines in the player file are kept as they are.
 *
 * Pure C, no NetHack or SDL: host-tested (`make -C sys/ps5/userrc test`).
 * Every function leaves its outputs untouched on failure. */
#ifndef PS5_USERRC_H
#define PS5_USERRC_H

#define PS5_USERRC_DIR "/data/nethack-ps5"
#define PS5_USERRC_PATH PS5_USERRC_DIR "/nethackrc"
#define PS5_USERRC_MERGED "/download0/nethack/nethackrc.merged"

/* The player file's new text, from its old text (NULL or "" if none) and
 * the two snapshots.  *changed is set to whether anything differs from
 * old_user.  Returns 0 and a malloc'd string the caller frees, or -1 (out
 * of memory). */
int ps5_userrc_update(const char *before, const char *after,
                      const char *old_user, char **new_user, int *changed);

/* A whole file as a malloc'd string: 0 read, 1 missing (*text = ""
 * allocated), -1 error. */
int ps5_userrc_read(const char *path, char **text);

/* Writes text to path through path.tmp and rename(), so a crash leaves
 * the old file or the new one, never half of one.  0 or -1. */
int ps5_userrc_write(const char *path, const char *text);

/* defaults, less every option the player file sets, then a separator
 * comment, then the player file (if any) into out.  0, or -1 if defaults
 * could not be read or out not written. */
int ps5_userrc_merge(const char *defaults_path, const char *user_path,
                     const char *out_path);

#endif /* PS5_USERRC_H */
