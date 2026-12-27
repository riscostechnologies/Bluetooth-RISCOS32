# Third-party code

The third-party files below retain their own licences and copyright notices.
Source notices appear in the files; firmware notices accompany the binaries.
Other project files follow their own headers and the terms in `LICENSE`.

## Atheros AR3011 firmware

`desktop/firmware/ath3k_1,ffd` is the unmodified `ath3k-1.fw` from
linux-firmware, Copyright (c) 2008-2010 Atheros Communications, Inc. Its
redistribution terms and disclaimer are in `desktop/firmware/Atheros,fff`,
which is also installed alongside the firmware. The transfer layout was
checked against NetBSD's `aubtfwl(4)` implementation.

## NetBSD Bluetooth stack (BSD licences)

Derived from NetBSD's `sys/netbt` (hci_unit.c, hci_event.c, hci_link.c,
l2cap_*.c, rfcomm_*.c, sdp). Copyright (c) 2005 Iain Hibbert, (c) 2006
Itronix Inc., (c) 2009 The NetBSD Foundation, Inc. See also
`docs/NETBSD-NOTICE.md`.

    port/c/acl_link        port/c/l2cap_dispatch  port/c/rfcomm_msc
    port/c/acl_receive     port/c/rfcomm_control  port/c/rfcomm_mux
    port/c/acl_transmit    port/c/rfcomm_credit   port/c/rfcomm_pn
    port/c/hci_bootstrap   port/c/rfcomm_frame    port/c/sdp_data
    port/c/hci_commands    port/c/rfcomm_mcc      port/c/sdp_query
    port/c/l2cap_channel                          port/c/sdp_record

## RISC OS USBDriver code (Apache License 2.0)

`port/c/hid_input` ports the key table and event order of RISC OS 5's
USBDriver `build/c/usbkboard` and `build/c/usbmouse`, Copyright 2003
Tematic Ltd, under the Apache License, Version 2.0
(http://www.apache.org/licenses/LICENSE-2.0). That file is distributed
under the Apache License 2.0.

The experimental files `port/usbdriver-colin/usbmodule` and
`port/usbdriver-colin/USBDevFS` are based on the matching source and header
for the bundled USBDriver 1.35, also Copyright 2003 Tematic Ltd and licensed
under Apache 2.0. Their original notices are retained and modifications are
marked in each file. They are not included in the Bluetooth installer.

## Raspberry Pi built-in Bluetooth transport (MIT)

`port/c/ro5_bridge` and `port/h/ro5_bridge` are adapted from the Phoenix
RISC OS project's BluetoothVoice-ro5 contribution, Copyright (c) 2026
Phoenix RISC OS project, under the MIT licence. Their SPDX and copyright
notices are retained in those files.

    MIT License

    Copyright (c) 2026 Phoenix RISC OS project

    Permission is hereby granted, free of charge, to any person obtaining a
    copy of this software and associated documentation files (the
    "Software"), to deal in the Software without restriction, including
    without limitation the rights to use, copy, modify, merge, publish,
    distribute, sublicense, and/or sell copies of the Software, and to
    permit persons to whom the Software is furnished to do so, subject to
    the following conditions:

    The above copyright notice and this permission notice shall be included
    in all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
    OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
    MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
    IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
    CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
    TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
    SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## MediaTek Bluetooth firmware protocol (ISC)

The experimental MediaTek firmware planner in `port/c/hci_bootstrap` uses
[MediaTek's btmtk.c](https://github.com/torvalds/linux/blob/master/drivers/bluetooth/btmtk.c)
as a reference for section and WMT packet formats. It is not connected to a
live controller. Copyright (C) 2021 MediaTek Inc. ISC licence:

    Permission to use, copy, modify, and/or distribute this software for any
    purpose with or without fee is hereby granted, provided that the above
    copyright notice and this permission notice appear in all copies.

    THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
    WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
    MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
    ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
    WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
    ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
    OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## MediaTek Bluetooth firmware (MediaTek redistribution licence)

The `mtk_7902_1_1`, `mtk_7922_1_1`, `mtk_7961_1_2` and
`mtk_7961_1a_2` files in `desktop/firmware` are unmodified binary firmware
from the MediaTek directory of linux-firmware, obtained from the installed
`linux-firmware-mediatek` package version `20260915.git1522c78a-0ubuntu1`.
They are for use with MediaTek chipsets and are distributed under MediaTek's
terms in `desktop/firmware/MediaTek`, which accompanies them. The upstream
licence text has Git blob ID `6886c61bab1bec4c1a653abd2324adac4f296fcb`.
These firmware files are not covered by this project's `LICENSE`.

## Cypress Bluetooth firmware (Cypress redistribution licence)

`desktop/firmware/bcm20703_hcd` is the unmodified `brcm/BCM-0bb4-0306.hcd`
from linux-firmware; upstream also names it for USB ID `0a5c:6410`. It is
copyright Cypress Semiconductor Corporation and distributed under the terms
of `desktop/firmware/Cypress`, which is included in the installed firmware
folder. It is not covered by this project's `LICENSE`.

## Realtek Bluetooth firmware (Realtek redistribution licence)

The firmware and config files named `rtl8761bu_*`, `rtl8761cu_*`, `rtl8761a_*`,
`rtl8723a_fw`, `rtl8723b_*`, `rtl8723d_*`, `rtl8821a_*`, `rtl8821c_*`,
`rtl8822b_*`, `rtl8822cu_*`, `rtl8851bu_*`, `rtl8852au_*`, `rtl8852bu_*`,
`rtl8852cu_*`, `rtl8852btu_*` and `rtl8922au_*`
under `desktop/firmware/` are unmodified Realtek patch files from the
linux-firmware repository (`rtl_bt/`). Config aliases are included as
copies of their original target files. Copyright (c) 2010 Realtek
Semiconductor Corporation; redistributable in binary form under the terms in
`desktop/firmware/Licence`, which ship with them. They are not covered by
`LICENSE`.

The installed `rtl8852cu_fw` is an unmodified copy of the upstream
`rtl8852cu_fw_v2.bin` (the local name matches its config-file prefix).

## FreeBSD rtlbtfw (BSD-2-Clause)

The Realtek RTBTCore format and controller-identification support uses
[FreeBSD rtlbtfw](https://cgit.freebsd.org/src/tree/usr.sbin/bluetooth/rtlbtfw)
as a reference. Copyright (c) 2013 Adrian Chadd; 2019 Vladimir Kondratyev;
2023 Future Crew LLC. All rights reserved. Intel USB identification and
version-response formats also reference
[FreeBSD iwmbtfw](https://cgit.freebsd.org/src/tree/usr.sbin/bluetooth/iwmbtfw)
by the same authors, under the same licence below.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Modules not in this repository

The desktop package bundles three binary modules that are not part of this
source tree and are not covered by `LICENSE`. Put them in `desktop/modules/`
before building the package (see README):

- `SharedULib,ffa` - SharedUnixLibrary 1.16, from GCCSDK / UnixLib.
- `USBDriver,ffa` - RISC OS Open USBDriver 1.35 (Raspberry Pi and, on
  request, compatible systems such as Titanium).
- `DWCDriver,ffa` - RISC OS Open DWCDriver, 0.40 with the CM4 changes
  (Raspberry Pi only).


## Fuchsia legacy Intel Bluetooth firmware loading (BSD 2-Clause)

The legacy Intel BSEQ container and manufacturer-mode startup in
`port/c/hci_bootstrap` follow the Fuchsia Intel Bluetooth driver.

Copyright 2017, 2019 The Fuchsia Authors.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

   * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Intel Bluetooth firmware

The Intel firmware and configuration files are unmodified redistributable
binaries from linux-firmware. The seven `ibt_old_*` files are from the
installed `linux-firmware-intel-wireless` package
`20260915.git1522c78a-0ubuntu1.1`; their original filenames and hashes are
listed in `docs/HCI-BOOTSTRAP.md`. Their licence is reproduced below.

Copyright © 2014, Intel Corporation.
All rights reserved.

Redistribution.  Redistribution and use in binary form, without
modification, are permitted provided that the following conditions are
met:

* Redistributions must reproduce the above copyright notice and the
  following disclaimer in the documentation and/or other materials
  provided with the distribution.
* Neither the name of Intel Corporation nor the names of its suppliers
  may be used to endorse or promote products derived from this software
  without specific prior written permission.
* No reverse engineering, decompilation, or disassembly of this software
  is permitted.

Limited patent license.  Intel Corporation grants a world-wide,
royalty-free, non-exclusive license under patents it now or hereafter
owns or controls to make, have made, use, import, offer to sell and
sell ("Utilize") this software, but solely to the extent that any
such patent is necessary to Utilize the software alone, or in
combination with an operating system licensed under an approved Open
Source license as listed by the Open Source Initiative at
http://opensource.org/licenses.  The patent license shall not apply to
any other combinations which include this software.  No hardware per
se is licensed hereunder.

DISCLAIMER.  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING,
BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
DAMAGE.
