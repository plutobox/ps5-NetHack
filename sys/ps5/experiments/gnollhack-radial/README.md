# GnollHack radial C interface experiment

This standalone project compiles GnollHack's radial sources and
`GHGamepadAimStepper` directly from the pinned submodule by default. It was written against GnollHack
commit `734245aaf95d323cf73b1bd84cfe6a9c5c66aa32`. See the
[GnollHack license](https://github.com/hyvanmielenpelit/GnollHack/blob/master/LICENSE.md).

On an x86-64 Linux build host with the .NET 8 SDK and NativeAOT prerequisites,
run from this directory. Set `GnollHackRoot` to an absolute checkout path.

```sh
dotnet publish -c Release -r linux-x64 -p:GnollHackRoot="$HOME/GnollHack"
publish_dir="$PWD/bin/Release/net8.0/linux-x64/publish"
cc smoke.c "$publish_dir/RadialProbe.so" -Wl,-rpath,"$publish_dir" -o /tmp/nh-radial-smoke
/tmp/nh-radial-smoke
```

The probe opens an eight-slot menu, feeds it a stick sample, and asks the
upstream state machine to confirm the selection. The build is independent
of GnollHack's C engine and SkiaSharp renderer. Linux is the host ABI test.
The PS5 build below uses the same sources with SharpProspero's compat layer.

## Managed GnollHack library on PS5

Only the GnollHack files the build uses are checked out: the eight C#
sources `GnollHackSources.props` lists and `LICENSE.md`. `fetch-gnollhack.sh`
fetches the pinned commit alone, without history or other file contents,
and sparse-checks-out those nine files (about 12 MB of git data, 176 KB on
disk). `.gitmodules` marks the submodule `update = none`, so a plain
`git submodule update --init` skips it; `make gnollhack` runs the script.

```sh
bash sys/ps5/experiments/gnollhack-radial/fetch-gnollhack.sh
```

The console refuses to load a module a title ships:
`sceKernelLoadStartModule` returns `0x80020016` for every module in the
title's own `sce_module`, including a minimal C module with one export and
no imports (2026-12-03). So the library is linked into the eboot instead.

`build.sh` compiles the unmodified GnollHack sources ahead of time with
NativeAOT (`linux-x64`), through the same source manifest as the Linux
probe. `link-object.sh` then links that object, Microsoft's NativeAOT
runtime archives and SharpProspero's compat object (which answers the
runtime's glibc calls with the console's libc and kernel) into one
relocatable object, `out/libghmanaged.o`. Every symbol but the two exports
(`nh_radial_probe`, `nh_gamepad_aim`) is local, so compat's stand-ins for
`fcntl`, `strerror` and others never replace the console's for NetHack.
SharpProspero is tested at commit `5dfdb4b0b166e83dc9ae275001afb695f12c7174`
with .NET SDK 10.0.404. The build also needs PowerShell and Clang.

From `sys/ps5`, with the GnollHack submodule initialized and one regular
`make -f Makefile.native package` done (it leaves the `libc.prx` the C#
build expects):

```sh
make -f Makefile.native gnollhack          # build.sh, link-object.sh, then the title
make -f Makefile.native gnollhack-deploy   # upload it
```

`Makefile.native` sets every path: `SHARPPROSPERO_ROOT` (a checkout at the
commit above, `~/projects/SharpProspero`), `SHARPPROSPERO_TOOLS` (`dotnet/`
with .NET SDK 10.0.404 and `pwsh/`, `~/projects/SharpProspero-tools`),
`LLVM_CONFIG` (LLVM 18) and `PS5_SDL2_PREFIX` (SDL2 with PS5 audio).
Override any of them on the command line. The title is `PPSA92971`
(`GNOLLHACK_TITLE_ID`), beside the regular one.

With the object, `package-native.sh` adds it to the link, gives the link
script a TLS header (the .NET runtime has thread-locals) and keeps the
runtime's `__modules` table with the writable data. NetHack calls the
radial smoke test at startup with five samples: check
`/data/nethack-ps5.log` for `GnollHack managed radial: PASS (5 samples)`,
then `GnollHack gamepad: Aim and Confirm backend registered`, after which
gameplay uses the upstream aim stepper when the option is enabled. Verified
on a PS5 (2026-12-03). Without the object, the stick uses direct movement.

To run the existing controller tests with the Linux build of the library, set
`GNOLLHACK_GAMEPAD_LIBRARY` to the absolute path to the published
`RadialProbe.so` when running `make -C sys/ps5/pad test` from the repository root.
