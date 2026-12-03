#!/usr/bin/env bash
# Check out only the GnollHack files the build uses, at the commit the
# superproject pins: the C# sources GnollHackSources.props compiles and the
# licence the title ships. Nothing else of GnollHack is downloaded: the pinned
# commit alone is fetched (no history), without file contents, and the files
# are then fetched one by one as the sparse checkout asks for them.
#
# The submodule stays an unmodified upstream checkout; .gitmodules marks it
# `update = none`, so a plain `git submodule update --init` leaves it alone
# and this script is the way in. Run again after the pin moves.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
nh=$(git -C "$here" rev-parse --show-toplevel)
path=submodules/gnollhack
sub="$nh/$path"
url=$(git -C "$nh" config -f .gitmodules "submodule.$path.url")
# The pin as the index records it (the commit staged or checked out).
pin=$(git -C "$nh" ls-files --stage -- "$path" | awk '$1 == "160000" {print $2}')
[[ -n $pin ]] || { echo "fetch-gnollhack: $path is not a pinned submodule" >&2; exit 1; }

# The files: every Compile Include of GnollHackSources.props, and the licence.
shared=win/win32/xpl/GnollHackX/GnollHackX
files=(/LICENSE.md)
while read -r rel; do
    files+=("/$shared/$rel")
done < <(sed -n 's|.*Compile Include="$(GnollHackShared)/\([^"]*\)".*|\1|p' \
    "$here/GnollHackSources.props")
(( ${#files[@]} > 1 )) || { echo "fetch-gnollhack: no sources in GnollHackSources.props" >&2; exit 1; }

if ! git -C "$sub" rev-parse --git-dir >/dev/null 2>&1 ||
   [[ $(git -C "$sub" rev-parse --show-toplevel) != "$sub" ]]; then
    git -C "$nh" submodule init "$path" >/dev/null
    rm -rf "$sub"
    mkdir -p "$sub"
    git -C "$sub" init -q
    git -C "$sub" remote add origin "$url"
    git -C "$sub" config remote.origin.promisor true
    git -C "$sub" config remote.origin.partialclonefilter blob:none
    created=1
fi

git -C "$sub" sparse-checkout set --no-cone "${files[@]}"
if ! git -C "$sub" cat-file -e "$pin^{commit}" 2>/dev/null; then
    git -C "$sub" fetch -q --depth 1 --filter=blob:none origin "$pin"
fi
git -C "$sub" -c advice.detachedHead=false checkout -q "$pin"
# A submodule's repository lives in the superproject's .git/modules.
[[ -z ${created:-} ]] || git -C "$nh" submodule absorbgitdirs "$path" >/dev/null

for file in "${files[@]}"; do
    [[ -f $sub$file ]] || { echo "fetch-gnollhack: $file missing at $pin" >&2; exit 1; }
done
echo "GnollHack ${pin:0:12}: ${#files[@]} files checked out ($(du -sh "$sub" --exclude=.git | cut -f1))"
