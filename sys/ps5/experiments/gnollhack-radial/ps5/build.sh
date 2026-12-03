#!/usr/bin/env bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
sdk=${SHARPPROSPERO_ROOT:?Set SHARPPROSPERO_ROOT to a SharpProspero checkout}
sdk=$(cd "$sdk" && pwd)
compat="$here/obj/ps5-compat"
mkdir -p "$compat"

clang -O2 -fPIC -c "$here/runtime-compat.c" -o "$compat/runtime-compat.o"
printf 'fgetc\nvfscanf\n' > "$compat/stdio.txt"
dotnet run --project "$sdk/tools/SharpProspero.Bindings.Generator" -c Release -- \
    stub --lib libSceLibcInternal --names "$compat/stdio.txt" --out "$compat/stdio.a"

pwsh -NoProfile "$sdk/build/build-app.ps1" \
    -ProjectPath "$here/GnollHackRadial.csproj" -Output Folder
