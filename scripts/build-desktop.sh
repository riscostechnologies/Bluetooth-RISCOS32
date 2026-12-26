#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Copyright (C) RISC OS Technologies 2026
# Build the !Bluetooth desktop package: the icon bar task, the Configure
# plug-in, their sprites, and the modules they load.  Output:
#   build/desktop/app          the tree as it is installed
#   build/desktop/Bluetooth.zip  the same tree, with RISC OS filetypes
#
# Environment:
#   RISCOS_CC   GCCSDK cross gcc (default ~/gccsdk/cross/bin/arm-unknown-riscos-gcc)
#   MKZIP       RISC OS zip builder (default hd4-new/mkzip.py)
#   BLUETOOTH_DESKTOP_DIR  output directory (default build/desktop)
set -eu
cd "$(dirname "$0")/.."
cc=${RISCOS_CC:-$HOME/gccsdk/cross/bin/arm-unknown-riscos-gcc}
bin=$(dirname "$cc")
mkzip=${MKZIP:-$HOME/Downloads/hd4-new/mkzip.py}
desktop_dir=${BLUETOOTH_DESKTOP_DIR:-build/desktop}
app=$desktop_dir/app
mkdir -p "$desktop_dir/inc" "$desktop_dir/o" "$app/!Bluetooth/Modules" "$app/!BTSetup"
for m in SharedULib USBDriver DWCDriver
do
    [ -f "desktop/modules/$m,ffa" ] || {
        echo "desktop/modules/$m,ffa is missing: see README, 'Third-party modules'" >&2
        exit 1
    }
done

for header in btsettings btstack btwimp
do
    cp "client/h/$header" "$desktop_dir/inc/$header.h"
done

for source in btsettings btwimp btstack btbar btsetup
do
    "$cc" -std=gnu99 -Wall -Wextra -Werror -O2 \
        -I"$desktop_dir/inc" -Ibuild/include -x c -c "client/c/$source" \
        -o "$desktop_dir/o/$source.o"
done
"$cc" -static "$desktop_dir/o/btbar.o" "$desktop_dir/o/btstack.o" \
    "$desktop_dir/o/btsettings.o" "$desktop_dir/o/btwimp.o" \
    -o "$desktop_dir/BTBar.elf"
"$cc" -static "$desktop_dir/o/btsetup.o" "$desktop_dir/o/btsettings.o" \
    "$desktop_dir/o/btwimp.o" -o "$desktop_dir/BTSetup.elf"
"$bin/elf2aif" "$desktop_dir/BTBar.elf" "$app/!Bluetooth/!RunImage,ff8"
"$bin/elf2aif" "$desktop_dir/BTSetup.elf" "$app/!BTSetup/!RunImage,ff8"

# The module the task loads, and the USB stack it needs.
cp build/module/BluetoothVoice.elf "$app/!Bluetooth/Modules/BTVoice,ffa"
# GCCSDK binaries need SharedUnixLibrary; not every machine has it (the
# Titanium did not), so both applications carry a copy.
mkdir -p "$app/!BTSetup/Modules"
cp "desktop/modules/SharedULib,ffa" "$app/!Bluetooth/Modules/SharedULib,ffa"
cp "desktop/modules/DWCDriver,ffa" "$app/!Bluetooth/Modules/DWCDriver,ffa"
# USBDriver 1.35: the ROM's 1.33 is older than the task accepts.
cp "desktop/modules/USBDriver,ffa" "$app/!Bluetooth/Modules/USBDriver,ffa"
cp "desktop/modules/SharedULib,ffa" "$app/!BTSetup/Modules/SharedULib,ffa"

python3 desktop/mksprites.py "$app"
rm -f "$app/!Bluetooth/LoadUSB,feb"
cp 'desktop/!Help,fff' "$app/!Bluetooth/!Help,fff"
# Only package the redistributable firmware listed in the manifest. The
# source directory may also contain locally supplied, non-redistributable
# firmware, which must never be picked up by a directory-wide copy.
rm -rf "$app/!Bluetooth/Firmware"
mkdir -p "$app/!Bluetooth/Firmware"
while IFS= read -r leaf || [ -n "$leaf" ]
do
    case "$leaf" in
        ''|'#'*) continue ;;
        */*|.|..) echo "Invalid firmware manifest entry: $leaf" >&2; exit 1 ;;
    esac
    cp "desktop/firmware/$leaf" "$app/!Bluetooth/Firmware/$leaf"
done < scripts/firmware-manifest.txt
cp 'desktop/appfiles/Bluetooth/!Run,feb' 'desktop/appfiles/Bluetooth/!Boot,feb' "$app/!Bluetooth/"
cp 'desktop/appfiles/Bluetooth/BTReport,feb' 'desktop/appfiles/Bluetooth/ReportProg,fd1' "$app/!Bluetooth/"
cp 'desktop/appfiles/BTSetup/!Run,feb' 'desktop/appfiles/BTSetup/!Boot,feb' "$app/!BTSetup/"
version=$(sed -n 's/.*VERSION_TEXT "\([^"]*\)".*/\1/p' client/c/btbar | head -1)
sed "s/VERSION/$version/" 'desktop/appfiles/BTSetup/Messages,fff' > "$app/!BTSetup/Messages,fff"

rm -f "$desktop_dir/Bluetooth.zip"
python3 "$mkzip" "$app" "$desktop_dir/Bluetooth.zip" Bluetooth >/dev/null
ls -l "$desktop_dir/Bluetooth.zip"
