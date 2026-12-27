# NetBSD controller initialization port

`port/c/hci_bootstrap` adapts the controller-discovery portion of NetBSD's
`hci_unit.c` revision 1.16 and `hci_event.c` revision 1.26. The immutable originals
and their hashes are in `upstream/netbsd` and `upstream/manifest.json`. The port
retains their licence notice, including the notice covering the copied legacy
command mask. Binary distributions containing this code must include
`docs/NETBSD-NOTICE.md`.

The sequence issues Reset, Read BD_ADDR, Read Buffer Size, Read Local Supported
Features, applicable extended feature page reads, Read Local Version and, for
HCI 1.2 or later, Read Local Supported Commands. Older controllers use NetBSD's
legacy command mask with `commands_reported` false. That distinction prevents
the inferred mask from being mistaken for a controller response.

## Execution and ownership

NetBSD queues commands in mbufs and waits on its initialization condition
variable. This adaptation instead has one outstanding HCI command and uses
caller-owned state. The caller serializes every operation in a deferred worker
context. There are no dummy locks, sleeps, allocation, or IRQ-context callbacks
inside the shared state machine.

When used with the shared `hci_commands` scheduler, enable
`btv_hci_bootstrap_use_scheduler` before the first submission. This delegates
the credit gate to the controller-wide scheduler; see `HCI-COMMANDS.md`. The
standalone default retains the internal credit behavior described below.

Start is only valid for a fresh, exclusively owned controller. The owner must
first tear down old links, cancel and drain old USB transfers, and discard old
events. Resetting while old traffic can still enter the same state machine is
not supported. This component does not yet implement NetBSD's link teardown.

Call `tick` before requesting a command. `command` peeks without reserving a
credit, so a busy transport can retry it. Immediately after successful USB
submission, call `sent` before delivering any received events. Report a failed
USB command transfer through `abort`, even if the controller response has
already arrived; an ambiguously delivered command must not be retransmitted.

Only validated Command Complete/Command Status events update command credits.
The advertised value replaces the allowance rather than adding to it. An
unrelated opcode or successful Command Status does not finish the current
command. The power-up-noop option starts with zero credits until an event
advertises availability. The current Windows diagnostic uses the normal
one-credit startup; it does not detect or configure controller-specific quirks.

The owner supplies a wrapping 32-bit monotonic millisecond counter and must
service the state machine regularly. A stage has a five-second deadline and
the whole sequence a thirty-second deadline. Repeated unrelated events cannot
extend those deadlines. Successful stage completion or command submission
updates the stage clock; the overall clock remains fixed.

## BCM20703 USB patch loading

For USB identities `0bb4:0306` and `0a5c:6410`, the owner opts in to the
experimental BCM20703 sequence. It resets the controller, checks its Broadcom
manufacturer identity, and obtains the included HCD image. The entire image
must contain bounded Write RAM records followed by one Launch RAM record before
the minidriver command is sent. Each record waits for a successful matching
Command Complete; an error or uncertain USB transfer stops the download. The
sequence waits 50 ms after the minidriver and 250 ms after the final record,
then resumes standard initialization. Image ownership is released after
completion or shutdown. The complete supplied image and failure paths have
host simulations; physical hardware remains unverified.

The HCD command framing and timing follow the published
[LM Technologies firmware patch guide](https://wiki.lm-technologies.com/firmware-patch-guide-lm506/).

The same path recognises BCM20702A1 USB IDs `0a5c:21e6`, `0a5c:21e8`,
`0b05:17cb` and `0b05:17cf`, whose Bluetooth interfaces use the vendor-class
layout. The first two are documented in [device output](https://morfikov.github.io/post/brak-bluetooth-w-thinkpad-t430/)
and [an adapter report](https://remoxly.roxlu.com/2019/058/setting-up-a-bluetooth-headset-on-arch-linux);
the ASUS identities are documented in [a BT400 report](https://gist.github.com/ssledz/69b7f7b0438e653c08c155e244fdf7d8)
and [a motherboard report](https://bbs.archlinux.org/viewtopic.php?id=183814).
Additional identities are [Belkin `050d:065a`](https://lkml.rescloud.iu.edu/hypermail/linux/kernel/1502.2/00674.html),
[AzureWave `13d3:3404`](https://lists.ubuntu.com/archives/kernel-team/2015-March/054083.html),
[Broadcom `0a5c:22be`](https://upd.dev/torvalds/linux/blame/commit/b6cfa1c29afb6d527652938b0eb8db17b194bddc/drivers/bluetooth/btusb.c)
and [Dynex/Insignia `19ff:0239`](https://lkml.rescloud.iu.edu/1503.0/02711.html).
After Reset, these profiles require Broadcom manufacturer `0x000f` and the
expected LMP subversion before any image is considered: `0x410e` for the
Dynex/Insignia BCM20702B0 and `0x220e` for the other listed adapters. The owner
may provide a lawful, board-matched HCD in `BootResources:!Bluetooth.Firmware`,
using the corresponding leaf in the README table and file type `&FFD`. No such
files are included.
An absent optional file continues with the existing controller firmware; a
present but malformed file stops startup. The identity check does not prove an
image's oscillator or board compatibility. These new profiles have simulated
tests only and are not verified on physical hardware.

## Experimental legacy Intel USB startup

USB IDs `8087:07dc`, `8087:0a2a` and `8087:0aa7` identify older Intel
Bluetooth devices. After an initial reset, the legacy version query identifies
the hardware and whether it already has a patch. An unpatched controller must
report one of the exact hardware and firmware versions in the filenames below
(values are hexadecimal); other versions fail before entering manufacturer
mode. Already-patched `37.7.10` and `37.8.10` controllers skip the download.
Reports of a [7260 with 07dc](https://battlepenguin.com/tech/review-clearfog-pro/)
and a [7265 with 0a2a](https://lists.openwall.net/linux-kernel/2021/12/02/978)
show these version and image combinations on physical devices, though not on
RISC OS.

The unmodified images are from the installed `linux-firmware-intel-wireless`
package `20260915.git1522c78a-0ubuntu1.1`:

| RISC OS leaf | Original Intel firmware filename | SHA-256 |
| --- | --- | --- |
| `ibt_old_701` | `ibt-hw-37.7.10-fw-1.0.1.2d.d.bseq` | `8f9c63fec0e007cc46962fb7b337b40d6096e24e7bd3d23e292078d414306d53` |
| `ibt_old_702` | `ibt-hw-37.7.10-fw-1.0.2.3.d.bseq` | `c8c35356321afec51f1f557997e53bbe38368797ebd72b23db33ee1bf073de44` |
| `ibt_old_781` | `ibt-hw-37.7.10-fw-1.80.1.2d.d.bseq` | `6b613734e16ca3fd1d5bfeab9ce46f0ac4dde5c1fd0eba91df597b5194360c60` |
| `ibt_old_782` | `ibt-hw-37.7.10-fw-1.80.2.3.d.bseq` | `566f46e1531eac3aacde0213a0800f95952eee059d4af1354a3ab2d14df000d6` |
| `ibt_old_812` | `ibt-hw-37.8.10-fw-1.10.2.27.d.bseq` | `c5a52ca5ef578669cf3696096541f2608ba12af792dccf32a9accaa806964f94` |
| `ibt_old_813` | `ibt-hw-37.8.10-fw-1.10.3.11.e.bseq` | `25c925605ebb06751719a17543f4421f7dc26c5f4074abce0ec6fbe67feeb8e1` |
| `ibt_old_3168` | `ibt-hw-37.8.10-fw-22.50.19.14.f.bseq` | `4a95c20b26d159452c56ef888a18c6e08f9b71611d2cd66d02c6e2725767de61` |

Before enabling manufacturer mode, the loader checks the selected image's
length, CRC and complete command/event framing. It sends one command at a
time and waits for all of that command's expected events, then exits
manufacturer mode with patch activation. The caller retains the image until
the sequence finishes or stops.

Host tests exercise all seven complete images through the bootstrap and three
through the core,
including missing or changed firmware and controller rejection. This path has
not been verified on a physical Intel adapter or RISC OS machine. The BSEQ
container and startup sequence are described in Fuchsia's BSD-licensed
[firmware loader](https://fuchsia.googlesource.com/fuchsia/+/refs/heads/compat/33/src/connectivity/bluetooth/hci/vendor/intel/firmware_loader.cc)
and [device setup](https://fuchsia.googlesource.com/fuchsia/+/refs/heads/compat/33/src/connectivity/bluetooth/hci/vendor/intel/device.cc).

## Experimental MediaTek USB startup

The startup sequence identifies selected MT7902, MT7922 and MT7961 controllers
from their registers, chooses a matching firmware revision, and validates the
entire section table before sending anything. Each WMT command waits for USB
completion, its HCI acknowledgement and the WMT control reply in any order.
Busy sections are retried after 100 ms, up to 20 attempts; ambiguous output
failures, malformed replies and timeouts stop the download. After the sections,
startup waits for activation, writes the endpoint reset option and enables the
Bluetooth function before starting standard HCI discovery. The image stays
owned until startup completes or the transport closes.

This path is gated by these USB Bluetooth identities and the extended
USBDriver control-read capability:

* `0489:e0c8`, `0489:e0d8`, `04ca:38e4`;
* `0e8d:0616`, `0e8d:7902`, `0e8d:7961`;
* `13d3:3567`, `13d3:3579`, `13d3:3585`, `13d3:3605`, `13d3:3606`,
  `13d3:3607`, `13d3:3610`, `13d3:3614` and `13d3:3615`.

The identifiers are documented in the USB IDs database for
[`0e8d:0616`](https://usb-ids.gowdy.us/read/UD/0e8d/0616) and
[`13d3:3567`](https://usb-ids.gowdy.us/read/UD/13d3/3567),
[MediaTek's 2024 hardware-ID submission](https://lists.infradead.org/pipermail/linux-mediatek/2024-April/078492.html),
the [MT7902 device report](https://lists.openwall.net/linux-kernel/2026/04/20/1060),
and the [MT7922 adapter report](https://lkml.iu.edu/2501.3/01806.html).
The register values and revision must also match a supported image. The
bundled USBDriver does not have the required capability, and neither the driver
extension nor this startup path has been tested on physical RISC OS hardware.
When that capability is absent, `BTReport` notes that the stack tried the
controller's existing firmware. The current installer therefore does not
provide a MediaTek firmware loader.

Unmodified firmware images and the MediaTek redistribution notice are supplied
in `desktop/firmware`. The firmware loader looks in the installed or application
Firmware folder using these RISC OS leaf names:

| Leaf | Unmodified firmware image |
| --- | --- |
| `mtk_7902_1_1` | `BT_RAM_CODE_MT7902_1_1_hdr.bin` |
| `mtk_7922_1_1` | `BT_RAM_CODE_MT7922_1_1_hdr.bin` |
| `mtk_7961_1_2` | `BT_RAM_CODE_MT7961_1_2_hdr.bin` |
| `mtk_7961_1a_2` | `BT_RAM_CODE_MT7961_1a_2_hdr.bin` |

The supplied files come from `linux-firmware-mediatek`
`20260915.git1522c78a-0ubuntu1`; their SHA-256 values are:

```text
mtk_7902_1_1   4f53b5e02fbd933172e18caf952bda410a877eaad00561781528cb4aff58dc38
mtk_7922_1_1   299942dbec7d34af030670ea59f9f7b4fd5c64e738b9e0157d76f4dd3beb190f
mtk_7961_1_2   7a440a0f7404c73a2f03d8cc0475ac9f7fdc931b494dce37705e7d578153dbae
mtk_7961_1a_2  671d18fd594a73bc4747c1922b17271878c8bb26fa8fd122238e797d52e337e9
```

Host checks simulate complete startup and verify every emitted firmware byte
using the supplied images. A separate integrated simulation drives the actual
core, native ticket handling and USBDriver control functions together; the
host controller and DeviceFS calls remain simulated. To test other unmodified versions, set
`BTV_MTK_FIXTURE_DIR` to a directory containing the four upstream filenames
above before running `sh test/btcore64/run.sh`. The formats and WMT commands are referenced against
ISC-licensed [MediaTek btmtk.c](https://github.com/torvalds/linux/blob/master/drivers/bluetooth/btmtk.c).
See `NATIVE-USB-BACKEND.md` for the separate driver qualification requirement.

## Returned information

Snapshot publishes copied information only after every required response has
been validated. It includes the controller address in Bluetooth wire order,
ACL/SCO payload sizes and buffer counts, local version fields, features and
supported commands. Those are advertised controller properties. They do not
establish the host transport's capacity or usable audio formats.

Like the pinned NetBSD code, the port stores feature pages 0 through 2 and walks
all advertised extended pages. It keeps the original base-feature reply for
page zero. Higher pages are consumed without storing their unknown contents.
Replies must identify the requested page and maintain a consistent maximum;
the page counter cannot wrap after page 255.

`BTV_BOOT_DISCOVERED` means the controller information was obtained. It does not
mean a functional Bluetooth stack. Packet-type/policy masks, ACL/SCO credit
accounting, link management, pairing, L2CAP, SDP, RFCOMM, profiles and audio remain
outside this component. The RISC OS module still advertises no usable backend.

## Transport integration and evidence

The standalone Windows probe now has an explicit `--initialize-controller`
mode. It uses this state machine through the same DLL API and receive assembler
as the version diagnostic. Unlike `--read-version`, initialization sends HCI
Reset and discards existing controller link state. It requires an already
WinUSB-owned dongle. The build never invokes this mode against real hardware.

The x86 and x64 transport tests run this complete sequence with a simulated
controller. The simulation returns HCI events before USB command completion;
the host must wait for both and drain its requests before publishing success.
Printed controller values in those tests are fixtures.

Shared tests also cover the extended-page sequence, all truncated response
lengths, controller rejection at every stage, absolute credits, zero-credit
startup, pending Command Status, legacy fallback, invalid feature pages and
millisecond-counter wrap. Strict host C89, address/undefined-behaviour sanitizer
checks, EABI cross-build and execution of the same code in the isolated RISC OS
guest passed on 9 September 2026. `build/evidence/core-guest.txt` records the
guest run. No physical reset, discovery, pairing or audio success is claimed.
