#!/usr/bin/env bash
# Copyright (c) RISC OS Technologies 2026. All rights reserved.
# Closed source — not for redistribution.
# Build an isolated experimental USBDriver from the matching original objects.
# This does not modify the supplied source tree or the shipping USBDriver.
set -euo pipefail
project_root="$(cd "$(dirname "$0")/.." && pwd)"
base="${USB_DRIVER_TREE:?Set USB_DRIVER_TREE to the recovered usbdriver-colin tree}"
dde_root="${DDE_ROOT_DIR:-$HOME/Downloads/NorcroftUniversal}"
export DDE_VENV="${DDE_VENV:-$HOME/.local/share/dde-linux/venv}"
[ -x "$dde_root/dde" ] && [ -x "$DDE_VENV/bin/python" ] || {
    echo "NorcroftUniversal or its Python environment is missing" >&2; exit 1;
}
[ -f "$base/build/rm32/USBDriver" ] || { echo "Original USBDriver build is missing" >&2; exit 1; }
if [ -n "$(find "$base" -type l -print -quit)" ]; then
    echo "Original tree contains symbolic links; use a self-contained copy" >&2; exit 1
fi
expected_driver=a854ea45f846164b5dd0e39649fb108bec73b6b7e5aacd26eaa64be45547f1c1
actual_driver="$(sha256sum "$base/build/rm32/USBDriver" | cut -d' ' -f1)"
[ "$actual_driver" = "$expected_driver" ] || { echo "Original USBDriver does not match the bundled 1.35 build" >&2; exit 1; }
# These are the unchanged original 1.35 objects. The only rebuilt C unit is
# usbmodule; the hash checks prevent mixing support objects from other builds.
(
    cd "$base/build/o"
    sha256sum -c --status <<'OBJECTS'
2287e8f1062c1c00cf5ad8ba606c8a413aea5e3f72d628f2307f85bd11930b8d  USBDriverHdr
c41f271a4a0c36b4bd8b7690c25f2eba6ac3f13b46b33f9a14f2536b98be1cb3  port
e3d1912d9c5145a87bbc2cd47b18b0373a3c3ed5aad701d352f2bde66e28e41b  usb
b2b985691833fc0161bbd332f9ce8c72a4b9e47278bac1c2df045690013698d9  usbdi
1c94f6737da220f5ed0e7d873599d1b9d8f9e25a70706452de5997c8bb411504  usb_subr
eea6c440d47c325474a00e2504b8c829995e8eb421b280eb1096e3bd093c3c07  usbdi_util
b770e80d955dfa07374fe07e673d1c60c149213bd8287f853c2b670acf5cde2a  usb_quirks
0e9510702c3b480b967234db593842d87b6bec8340dfd4433d7cc0b1e4dd98b9  uhub
3fe91e92e15b011843663254afb58fd26d133a8948254be833c6b5963b3ae519  usbmouse
be1016102675cc5bb5f5104ff73ab89eab94320cd3cc6d548638ad0fcb235f7b  usbkboard
bd1f91c408ab9a37ec3c733e0de3f0b58567cdd030c525f67e7430278c84014c  hid
a93dea402fab9b1950c84a4dacf9b0f84ff352ea8241fac09862730aa2c87b95  bufman
b7285c751e92811b3d74047e602548e338cd06c013c31d94cec6139d739a8213  triggercbs
ad341599716f40c2f07b2162e8b12d819d276ca15e65038370a28b653a7f496d  call_veneer
33840c5b343b7ebb2cf9b262f6d39ef32ea263df862ee5ab637cc60e53a9fe0b  callx
cbcaa921eaff03d9fa78e714f7c9ddda85b922b811ccef635dfd08b3d875685e  callx_veneer
OBJECTS
) || { echo "Original USBDriver support objects do not match the bundled build" >&2; exit 1; }
mkdir -p "$project_root/build"
work="$(mktemp -d "$project_root/build/usbdriver-candidate.XXXXXXXX")"
cp -a "$base/." "$work/"
cp "$project_root/port/usbdriver-colin/usbmodule" "$work/build/c/usbmodule"
cp "$project_root/port/usbdriver-colin/USBDevFS" "$work/build/h/USBDevFS"
mkdir -p "$work/build/compat/debuglib/h"
cp "$dde_root/Export/APCS-32/Lib/DebugLib/h/DebugLib" "$work/build/compat/debuglib/h/debuglib"
export DDE_ROOT="$work" DDE_MACHINE=CortexA9
export DDE_CPATH="$work/build/compat,$work/build/h,$work,$dde_root/Export/APCS-32/Lib/TCPIPLibs,$dde_root/Export/APCS-32/Lib/OSLib/Core,$dde_root/Export/APCS-32/Lib/OSLib/Computer,$dde_root/Export/APCS-32/Lib/OSLib/User,$dde_root/Export/APCS-32/Lib/callx,$dde_root/Export/APCS-32/Lib/DebugLib,$dde_root/Export/APCS-32/Lib/tboxlibs"
cd "$dde_root"
rm -f "$work/build/o/usbmodule" "$work/build/rm32/USBDriver"
if ! ./dde cc -c -fa -DKERNEL -D_KERNEL '-D__P(A)=A' -DKLD_MODULE \
    -DDISABLE_PACKED -DBUILD_RAM -Ibuild,dev.usb -Otime -apcs 3/32/fpe2/swst/fp \
    -D__CONFIG=32 -zM -zps1 -wp -o build.o.usbmodule build.c.usbmodule > "$work/build.log" 2>&1; then
    cat "$work/build.log" >&2; exit 1
fi
objects=(USBDriverHdr usbmodule port usb usbdi usb_subr usbdi_util usb_quirks uhub usbmouse usbkboard hid bufman triggercbs call_veneer callx callx_veneer)
args=(); for name in "${objects[@]}"; do args+=("build.o.$name"); done
if ! ./dde link -rmf -rescan -C++ -o build.rm32.USBDriver "${args[@]}" C:CLib.o.stubs C:AsmUtils.o.AsmUtilszm >> "$work/build.log" 2>&1; then
    cat "$work/build.log" >&2; exit 1
fi
[ -s "$work/build/rm32/USBDriver" ] || { echo "Linker produced no driver" >&2; exit 1; }
sha256sum "$work/build/rm32/USBDriver"
echo "Experimental candidate: $work/build/rm32/USBDriver"
echo "Not included in the installer; this build still identifies itself as USBDriver 1.35."
