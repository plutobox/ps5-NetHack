#!/bin/sh
# Print the name of every extended command in NetHack's extcmdlist
# (src/cmd.c), one per line, for test_bindings_cmds_exist.
#   known_cmds.sh <path to src/cmd.c>
cmd_c=${1:?usage: known_cmds.sh <src/cmd.c>}
awk '/^struct ext_func_tab extcmdlist\[\] = \{/ { inside = 1; next }
     inside && /^\};/ { exit }
     inside' "$cmd_c" |
    grep -oE "^\s*\{ *('[^']*'|'\\\\''|[A-Z]\('[^']*'\)|[^,]+), *\"[A-Za-z0-9_?]+\","   |
    sed -E 's/.*"([^"]+)",/\1/'
