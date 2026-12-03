#!/usr/bin/env bash
# GnollHack's C# (the radial and the aim stepper) as one object the NetHack
# eboot links, instead of a module: the console refuses to load a module a
# title ships (sceKernelLoadStartModule returns 0x80020016 for every one,
# 2026-12-03).
#
# Inputs, all produced by build.sh: the NativeAOT object of the unmodified
# upstream sources, Microsoft's NativeAOT runtime archives, and
# SharpProspero's compat object, which answers the runtime's glibc calls
# with the console's libc and kernel.
#
# The three are linked into one relocatable object and every symbol but the
# two exports is made local, so compat's stand-ins (fcntl, strerror,
# pthread_sigmask...) bind only inside it and never replace the console's
# for NetHack and SDL. Compat reaches the console's own through
# __sp_device_<name>; those references are renamed to <name>, which the
# eboot's link resolves to the console's import.
#
# Usage: link-object.sh [output.o]   (default: out/libghmanaged.o)
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
sdk=${SHARPPROSPERO_ROOT:?Set SHARPPROSPERO_ROOT to a SharpProspero checkout}
llvm=${LLVM_BINDIR:-/usr/lib/llvm-18/bin}
output=${1:-$here/out/libghmanaged.o}

aot="$here/obj/Release/net10.0/linux-x64/native/GnollHackRadial.o"
runtime="$here/obj/Release/net10.0/linux-x64/runtime-support"
compat="$here/obj/ps5-compat"
work="$here/obj/link-object"
for input in "$aot" "$runtime/libbootstrapperdll.o" "$compat/runtime-compat.o"; do
    [[ -f $input ]] || { echo "missing $input: run build.sh first" >&2; exit 1; }
done
rm -rf "$work"
mkdir -p "$work/runtime" "$(dirname "$output")"

dotnet run --project "$sdk/tools/SharpProspero.Bindings.Generator" -c Release -- \
    compat --out "$work/compat.o"

# Compat defines one runtime function on purpose over the runtime's own
# (CompatEmitter.DeliberateOverrides): weaken the runtime's copy so the
# link keeps compat's, as SharpProspero's linker does.
cp "$runtime"/*.a "$runtime"/*.o "$work/runtime/"
"$llvm/llvm-objcopy" --weaken-symbol=_ZN15GCToEEInterface14LogErrorToHostEPKc \
    "$work/runtime/libRuntime.WorkstationGC.a"

# Need_sceLibc: compat holds its address only to put the C module in a
# module's import table. The eboot ships libc.prx already and nothing reads
# the holder once it is local, and no stub publishes that name: point it at
# the holder itself.
"$llvm/ld.lld" -r -m elf_x86_64 -o "$work/prelink.o" \
    -u nh_radial_probe -u nh_gamepad_aim --defsym=Need_sceLibc=__sce_libc_marker \
    "$aot" "$work/runtime/libbootstrapperdll.o" "$work/compat.o" "$compat/runtime-compat.o" \
    --start-group "$work"/runtime/*.a --end-group

"$llvm/llvm-objcopy" --keep-global-symbol=nh_radial_probe \
    --keep-global-symbol=nh_gamepad_aim "$work/prelink.o" "$work/local.o"

# The frame index and the end of the code, which compat hands the unwinder,
# under the names NetHack's linker script (ps5-pie.ld) provides. That
# script places .eh_frame after all code, so its start bounds the code.
renames=(--redefine-sym=__GNU_EH_FRAME_HDR=__eh_frame_hdr_start
         --redefine-sym=__GNU_EH_FRAME_HDR_END=__eh_frame_hdr_end
         --redefine-sym=_etext=__eh_frame_start)
while read -r name; do
    renames+=("--redefine-sym=$name=${name#__sp_device_}")
done < <("$llvm/llvm-nm" -u "$work/local.o" | awk '{print $NF}' | grep '^__sp_device_' | sort -u)
"$llvm/llvm-objcopy" "${renames[@]}" "$work/local.o" "$work/renamed.o"

# The runtime's assembly declares names it never references (_RhpNewFast
# beside RhpNewFast, ...). An unreferenced undefined name costs a normal
# link nothing, but the eboot converter takes every undefined name for an
# import and refuses one no system module publishes: drop the ones no
# relocation uses.
mapfile -t unused < <(comm -23 \
    <("$llvm/llvm-nm" -u "$work/renamed.o" | awk '{print $NF}' | sort -u) \
    <("$llvm/llvm-readelf" -r -W "$work/renamed.o" | awk 'NF >= 5 && $1 ~ /^[0-9a-f]+$/ {print $5}' | sort -u))
strips=()
for name in "${unused[@]}"; do strips+=("--strip-symbol=$name"); done
"$llvm/llvm-objcopy" "${strips[@]}" "$work/renamed.o" "$output"
echo "Dropped ${#unused[@]} unreferenced undefined names"

globals=$("$llvm/llvm-nm" --defined-only --extern-only "$output" | awk '{print $3}' | sort | tr '\n' ' ')
[[ $globals == "nh_gamepad_aim nh_radial_probe " ]] ||
    { echo "unexpected global definitions: $globals" >&2; exit 1; }
echo "Wrote $output (exports: $globals)"
