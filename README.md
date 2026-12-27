# Bluetooth for RISC OS (32-bit)

A Bluetooth host stack for 32-bit RISC OS 5 that works through a USB
Bluetooth adapter or supported built-in radios. Version 1.50 (development).

- **Audio:** plays the computer's sound through Bluetooth speakers and
  headphones (A2DP, SBC).
- **Input:** works with Bluetooth mice and keyboards, both classic (HID)
  and Low Energy (HID over GATT, with LE Secure Connections pairing).
- **Controls:** supports common game-controller axes and keyboard volume and
  mute controls, including unsigned axis ranges and controls in separate or
  wider report fields.
- **Keyboard reports:** supports keyboard bitmap reports, including more
  than six simultaneous keys, over classic Bluetooth and Low Energy.
- **Battery:** shows reported Low Energy battery percentages and follows
  updates when the device supports battery notifications.
- **Reconnection:** paired devices come back by themselves at start-up and
  when they wake. Disconnecting a device cancels its pending connection and
  retry attempts; its per-device automatic reconnect setting is also honoured
  while a start-up attempt is pending.

## Download and install

The repository contains development version 1.50. It recognises Bluetooth
service UUIDs in 32- and 128-bit advertising lists and standard HID
characteristics encoded as 128-bit UUIDs. These changes have host simulations;
physical-device testing is still needed. The currently published installer is
version 1.49.

Download [Bluetooth 1.49 development](https://www.riscostechnologies.co.uk/downloads/Bluetooth-1.49-dev.zip),
unpack the archive on RISC OS and double-click `!Install`. The
[downloads page](https://www.riscostechnologies.co.uk/content/downloads/miscellaneous#bluetooth-091)
also offers the earlier 1.03 release.

Version 1.49 adds all eight experimental BCM20702 USB firmware filenames to
the installer ReadMe. It retains the 1.48 device-list background fix and
short-event checks during discovery and pairing, alongside the wider adapter
and input support described below. These development changes have host tests;
the newer chipset paths still need physical RISC OS testing.


Tested on a Raspberry Pi CM4 under RISC OS 5.31 with a TP-Link UB400
(CSR8510) adapter. Realtek RTL8761B adapters, such as the TP-Link UB4A and
UB500, are sent Realtek's patch at start-up. Firmware for additional
Realtek USB chipsets is in `desktop/firmware` and is installed in
`!Bluetooth.Firmware`.

## Controller transports

| Machine | Controller | Requirements |
|---|---|---|
| RISC OS 5 machine with USB | CSR8510, RTL8761B, or another standard HCI USB adapter | A working DeviceFS USB stack with asynchronous control. Some chipsets need a separate firmware loader. |
| Pinebook Pro | Built-in BCM4345C5 on RK3399 UART0 | A legally obtained `BCM4345C5` HCD patch in `!Bluetooth.Firmware`. |
| Pi 4, Pi 400, CM4 | Built-in BCM4345C0 on PL011 UART0 | A legally obtained `BCM4345C0` HCD patch in `!Bluetooth.Firmware`. It is not included in the source or installer, and this new transport still needs hardware smoke testing. |
| Titanium | Passed-through USB adapter | USBDriver 1.35 or later; `!Bluetooth` detects an insufficient driver and offers the bundled update. |

When several USB Bluetooth adapters are present, discovery prefers one whose
USBDriver supports the required asynchronous control. If none does, a
supported built-in radio is tried before reporting an unsuitable USB driver.

The Pi built-in transport currently polls its UART instead of using receive
interrupts. Its throughput and responsiveness, especially for audio and
mice, remain unverified and may be limited.

On Titanium, accept `!Bluetooth`'s driver-update offer when it appears. It
restarts USBDriver and XHCIDriver, so keyboards, mice and USB storage may be
unavailable briefly.

USB discovery accepts the standard Bluetooth class on either the device or
its HCI interface. Experimental support also recognises Bluetooth functions
identified by an interface association in a composite USB device and accepts
high-speed USB HCI data endpoints. These paths have host tests but have not
yet been tested with physical hardware. High-speed SCO voice is not supported.
An adapter does not need a separate SCO voice interface for mice, keyboards
or A2DP. Recognition of an adapter's USB layout does not guarantee that its
chipset firmware or all of its features are supported; some vendor-specific
firmware loaders have not yet been added. If the first suitable USB adapter
cannot be opened, the stack tries other suitable USB adapters, including
supported boot-only controllers, then an available built-in Pinebook Pro or
Raspberry Pi radio. If an opened USB radio
fails during startup and another radio is available, the next start tries an
alternative; the desktop normally retries automatically. A lone radio stays
eligible for retry, and a radio is not switched after reaching Ready. These
startup fallback paths have host tests but need physical-device testing.
If a USB control
request does not finish while stopping, the stack closes its streams but keeps
the request buffer until USBDriver finishes or the device is removed. The
module cannot be unloaded while that buffer is still in use.

MediaTek MT7902, MT7921/MT7961 and MT7922 firmware is included for an
experimental startup path. The bundled USBDriver does not yet provide the
control-read interface this path requires, so these controllers are not
supported by the current installer. The replacement driver and startup path
have passed host simulations but still need physical RISC OS hardware tests.
For a recognised controller, `BTReport` notes if the driver lacks the needed
control reads and startup tries the existing firmware instead.
See `docs/HCI-BOOTSTRAP.md` and `docs/NATIVE-USB-BACKEND.md`.

Experimental Atheros AR3011 startup recognises the boot-only USB identity
`0cf3:3000` and includes its redistributable firmware. After upload, it waits
for a single `0cf3:3005` HCI adapter on the same USB bus. Other Atheros
families, including AR3012, are not covered by this loader. The complete
upload, removal and recovery paths have passed simulated USB tests; physical
AR3011 and RISC OS hardware testing is still needed.

Experimental Broadcom BCM20703A1 USB firmware loading is included for USB
IDs `0bb4:0306` and `0a5c:6410`, including their vendor-specific interface
layout. The package includes the unmodified Cypress firmware and licence.
The loader checks the USB identity and controller manufacturer, validates the
image, and waits for each HCI command to complete. The complete download has
been tested with a simulated controller; physical adapter and RISC OS hardware
testing is still needed.

Experimental recognition also covers the BCM20702 USB adapters listed below,
including Belkin, AzureWave and Dynex/Insignia models. These can use an HCD
file supplied by the owner; no firmware for them is included. Put the matching
file in `BootResources:!Bluetooth.Firmware` with the corresponding name below, then
restart Bluetooth. The file must be type Data (`&FFD`).

| USB ID | Firmware leaf |
| --- | --- |
| `0a5c:21e6` | `bcm_0a5c_21e6` |
| `0a5c:21e8` | `bcm_0a5c_21e8` |
| `0b05:17cb` | `bcm_0b05_17cb` |
| `0b05:17cf` | `bcm_0b05_17cf` |
| `050d:065a` | `bcm_050d_065a` |
| `13d3:3404` | `bcm_13d3_3404` |
| `0a5c:22be` | `bcm_0a5c_22be` |
| `19ff:0239` | `bcm_19ff_0239` |

Supply only firmware obtained lawfully for the exact adapter and board; the
USB and controller identity checks cannot verify its oscillator or board
configuration. The supported HCD format consists of Write RAM records followed
by a Launch RAM record. Without a file, startup tries the controller's existing
ROM or firmware, which may not work. These paths have host simulations but
have not been tested on physical RISC OS hardware.

Experimental Intel USB firmware loading is included for selected controller
identities, including matches for 8260, 8265, 9560, 9260 and newer families.
The package supplies the unmodified `ibt-11-5`, `ibt-12-16`, `ibt-17-0-1`,
`ibt-17-16-1`, `ibt-19-0-4`, `ibt-20-0-3`, `ibt-20-1-4`, `ibt-0040-0041`,
`ibt-0040-1020` and `ibt-0041-0041` firmware and board configurations;
recognised upstream aliases share the matching files. The loader checks
controller identity and image format, loads firmware through USB bulk
transfers, and applies a matching board configuration when present.
Controllers needing other firmware or unsupported acknowledgement modes stop
with an error. The loader has simulated USB tests but has not been verified
on physical Intel adapters or RISC OS hardware.

An experimental legacy Intel loader also recognises USB IDs `8087:07dc`,
`8087:0a2a` and `8087:0aa7`, used by some 7260, 7265 and 3168 adapters. It
selects one of seven supplied images from the exact controller revision;
other unpatched revisions stop with a firmware error. The downloads have been
simulated, but have not been tested on physical hardware.

The USB firmware loader includes experimental matches for Realtek RTL8761A,
RTL8723B, RTL8723D, RTL8821A, RTL8821C and RTL8822B, as well as RTL8761BU.
Their supplied patch files and ROM-section selection pass host tests; these
additional controllers have not yet been verified on RISC OS hardware.
Experimental RTL8723A USB support is also included. Its raw firmware has no
container metadata, so the loader accepts only the supplied image after a
length and CRC check and skips the unsupported ROM-version query. It has not
yet been tested on physical RISC OS hardware.
Experimental RTL8761CU support and its firmware are also included; the
controller has not yet been tested on RISC OS.

Experimental RTBTCore firmware support is also included for RTL8822CU,
RTL8851BU, RTL8852AU, RTL8852BU, RTL8852CU, RTL8852BTU and RTL8922AU. The matching
firmware and configuration files are supplied. The loader selects by HCI
identity, ROM revision and the controller's security selector; a controller
whose required ROM section or matching security header is absent is not sent
an incompatible patch. These chipsets have not yet been tested on RISC OS.
RTL8761CU and RTBTCore loading stop if the ROM-version query fails, rather
than choosing a patch for an unknown ROM.
If a recognised Realtek USB controller needs firmware that is missing or
unsuitable, startup now reports a firmware error; `BTReport` records details.
Controllers whose reported identity does not match a firmware entry can
still continue without a patch, including controllers already running a
firmware version that reports a different identity.
The included RTL8852BU firmware has sections for ROM versions 0 and 1; the
RTL8922AU firmware has a section for ROM version 1. Other revisions, or a
security selector requiring a header absent from the supplied image, stop
with an error.

Report-mode mice that use separate button and movement reports retain each
report's button state, including when a report is truncated. This prevents a
movement-only report from releasing a held button. The change has been tested
with simulated classic Bluetooth and Low Energy mice; physical-device testing
is still needed.

Low Energy keyboard LED updates retry when the transmit queue is full.
Boot-mode keyboards also receive an initial LED synchronisation and ignore
keyboard error codes in any key slot, preserving held keys until a valid
report arrives. These paths have host tests but need physical-device testing.

Short keyboard reports leave incomplete key or modifier groups unchanged;
complete groups can still update. Partially received pointer axes produce no
movement. These behaviors have host simulations for classic and Low Energy
input and have not yet been verified on physical hardware.

Low Energy connections negotiate an ATT MTU up to 517 bytes before HID
discovery or cached reconnection. This allows longer input notifications and
larger Report Map reads when the device supports them. Devices that decline
the exchange continue with the 23-byte default; an unanswered transaction
times out as described by the [Bluetooth ATT specification](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/host/attribute-protocol--att-.html).
Host simulations cover long, fragmented reports and reconnection;
physical-device testing is still needed.

Short consumer-control and game-controller reports similarly leave the
incomplete group unchanged, avoiding false key releases or stick movement.
Complete groups sharing a report can still update. Classic and Low Energy
host simulations cover this; physical-device testing is pending.

Consumer-control bitmaps can describe up to 16 controls across two stored
layouts, including volume and mute controls after the eighth bit. Up to four
simultaneous consumer usages are decoded; currently volume up, volume down
and mute have desktop actions. This change is tested in host simulations for
classic and Low Energy input; physical-device testing is still needed.

Older cached keyboard layouts that contain modifiers but no recognised keys,
and controller layouts with a misread unsigned range, are refreshed without
removing the bond. Some classic keyboards offering both an array and a bitmap,
or media keys omitted from an older cached layout, may need to be re-paired.

Low Energy devices with more than four input report characteristics are
rediscovered on reconnect, so no report is lost from a partially saved cache.
Earlier Low Energy caches are refreshed once without removing the bond.
Discovery skips unrelated characteristics while retaining the boundaries
needed to find each HID report's descriptors, and follows additional responses
when descriptor UUID sizes differ or a response is full, as specified by
[Bluetooth GATT](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-61/out/en/host/generic-attribute-profile--gatt-.html).
These paths have host simulations; physical-device testing is pending.

Low Energy pairing and bonded reconnection also retry their controller
commands when the shared command queue is full. Queued setup commands are
cancelled when their link fails or disconnects. Host simulations cover queue
pressure and late controller replies; physical-device testing is needed.

Low Energy pairing messages retry in order if the link transmit queue is
full. Device discovery waits for pairing output to be queued; failure and
disconnect clear retained pairing data. Full pairing and congestion paths
have host simulations and still need physical-device testing.

Low Energy HID and battery discovery retry setup requests when the link
transmit queue is full. Protocol-mode writes and subscription requests stay
in order, and unsolicited responses do not advance discovery. A prolonged
queue blockage stops setup; an optional battery search is abandoned without
disconnecting an established input device. Host simulations cover these
cases; physical-device testing is still needed.

Replies to a Low Energy device's ATT requests also wait for transmit-queue
space. This includes peer-initiated MTU exchanges; discovery resumes after
the reply is queued. Host tests cover congestion and simultaneous exchanges,
but these cases still need physical-device testing.

Low Energy input and Battery Level characteristics can also use indications.
The stack selects the advertised subscription mode, confirms indications
and retries confirmations if the link queue is full. Bonded input devices
retain their subscription modes across reconnects without changing the bond
file layout. This compatibility path has host simulations and needs physical
device testing.

Battery Service discovery follows additional characteristic and descriptor
responses, including expanded Bluetooth UUIDs. Notification setup is limited
to the Battery Level characteristic's own descriptors; a read-only battery
level remains available without notifications. These cases have host
simulations and need physical-device testing.

Diagnostics no longer record fragments of Low Energy pairing keys or display
pairing passkeys, and native USB traces retain packet headers rather than
input or pairing payloads. Existing reports and traces made with earlier
versions may contain pairing information and should be treated as sensitive.

If an adapter is detected but does not start, double-click `BTReport` inside
the installed `!Bluetooth` and send the resulting report. When the
controller answers the initial version query, the notes include its HCI
version, manufacturer, revision and LMP subversion, even if start-up fails
later. These identify the firmware needed for additional chipsets.

The software has three parts:

| Part | What it is |
|---|---|
| `BluetoothVoice` | The relocatable module: the protocol stack, the USB transport and the sound device. |
| `!Bluetooth` | The icon bar application: device list, pairing, connecting. |
| `!BTSetup` | The Configure plug-in. |

`!Install` puts all three into `!Boot` and adds the start-up entries.

## Repository layout

| Path | Contents |
|---|---|
| `port/c`, `port/h` | Module source: HCI, L2CAP, SDP, A2DP/SBC, AVRCP, HID, LE, the USB transport, the RISC OS glue. |
| `port/cmhg` | The module header (`modhead`), and the CMunge output it is built from. |
| `client/c`, `client/h` | `!Bluetooth` and `!BTSetup`. |
| `desktop/` | Application files, sprites, the PreDesk entry and the `!Install` installer. |
| `scripts/` | The three build scripts. |
| `test/btcore64` | Host-side tests of the protocol core. |
| `docs/` | Design notes. Some describe earlier hands-free (HFP) and Windows bring-up work. |

## Building

### What you need

- **The GCCSDK cross-compiler for RISC OS:** `arm-unknown-riscos-gcc`,
  4.7 or later, with `elf2aif`. The scripts look in
  `~/gccsdk/cross/bin`. Set `RISCOS_MODULE_CC` for the module and
  `RISCOS_CC` for the applications to use another path.
- **A host C compiler and OpenSSL** (`libssl-dev`) for the tests.
- **Python 3** for the sprite generator and the zip builder.
- **`mkzip.py`**, a zip builder that writes RISC OS filetypes into the
  Acorn extra field (ID `0x4341`). Set `MKZIP` to its path. Any tool that
  writes that field works: a plain `zip` loses the filetypes, and the
  applications will not run.

### Third-party modules

The package bundles three binary modules that this repository does not
contain. Put them in `desktop/modules/` before building the desktop part:

| File | What it is |
|---|---|
| `SharedULib,ffa` | SharedUnixLibrary 1.16 or later, from GCCSDK. |
| `USBDriver,ffa` | RISC OS Open USBDriver 1.35. |
| `DWCDriver,ffa` | RISC OS Open DWCDriver with the CM4 changes, 0.40. |

PreDesk automatically loads `USBDriver` and `DWCDriver` only on DWC-based
Raspberry Pi systems. On Titanium, if a detected adapter lacks the deferred
USB-control capability, `!Bluetooth` asks before replacing USBDriver and
restarting XHCIDriver. Other machines retain their existing USB stacks.

### Steps

Run these from the top of the repository:

```sh
SKIP=usb_probe sh scripts/build-module70.sh   # the module -> build/module/BluetoothVoice.elf
sh test/btcore64/run.sh                       # host tests (needs the module's headers)
sh scripts/build-desktop.sh                   # the applications -> build/desktop/app
sh scripts/build-package.sh                   # the installer zip -> build/package/Bluetooth-<version>.zip
```

For isolated staging, set `BLUETOOTH_DESKTOP_DIR` for both desktop and package
builds, and set `BLUETOOTH_PACKAGE_DIR` for the package build. The experimental
USBDriver has a separate build procedure in `docs/NATIVE-USB-BACKEND.md`.
The desktop build copies only the redistributable firmware listed in
`scripts/firmware-manifest.txt`; update that list when adding a redistributable
file. Locally supplied firmware is not included automatically.

The test run should report 0 failures in every suite.

Copy the zip to a RISC OS machine, unpack it, double-click `!Install` and
click Install.

### Changing the version

The module and client version appears in these places, which must agree:

- `port/cmhg/modhead.o`: the `BluetoothVoice<tab>1.NN` help string.
- `port/cmhg/modhead.h`.
- `client/c/btbar`: `VOICE_VERSION` and `VERSION_TEXT`.
- `client/c/btstack`: `VOICE_VERSION_NEEDED`.

`desktop/predesk/Bluetooth,feb` holds the version that the PreDesk entry
`RMEnsure`s. The installer fills this in from the module itself.

## Programmer's interface

### SWIs

SWI chunk `&D7BC0`; error base `&A79B00`. The SWIs below are called by
number. All take R0 = 0 (flags) and return their results in R1 onwards.

| SWI | Offset | Name | Purpose |
|---|---|---|---|
| `&D7BC8` | 8 | Core | Start, stop and read the stack; settings and diagnostics. |
| `&D7BC9` | 9 | Scan | Look for devices. |
| `&D7BCA` | 10 | Devices | List known and found devices. Offset 7 does the same. |
| `&D7BCB` | 11 | Connect | Pair if needed, then connect. |
| `&D7BCC` | 12 | Disconnect | Drop a device's connection. |
| `&D7BCD` | 13 | Keys | Read, load or forget pairings. |
| `&D7BCE` | 14 | Audio | Audio stream state and statistics. |
| `&D7BCF` | 15 | Adapter | Is a usable adapter plugged in? |
| `&D7BD0` | 16 | Diagnostics | Mix a test tone into the audio stream. |

Offsets 0 to 6 belong to an earlier hands-free interface and now return
"SWI not known".

### Core (`&D7BC8`)

R1 selects the reason.

| R1 | Action | Registers |
|---|---|---|
| 0 | Start the stack. | |
| 1 | Stop the stack. | |
| 2 | Read the state. | Out: see below. |
| 3 | Bring-up detail. | Out: R1 to R7, diagnostic words. |
| 4 | Packet trace. | In: R2 buffer, R3 size. Out: R3 bytes written. |
| 5 | Log saved at the last failure. | In: R2 buffer, R3 size. |
| 7 | Answer the pairing question. | In: R2 = 1 accept, 0 refuse. R3 = passkey typed, for a passkey question. |
| 8 | Who the pairing question is about. | In: R2 points to 6 bytes for the address. |
| 9 | Discoverable. | In: R2 = 1 on, 0 off. |
| 15 | Reconnect devices at start-up. | In: R2 = 1 or 0. |
| 16 | Reconnect one device automatically. | In: R2 address, R3 = 1 or 0. |
| 18 | Bluetooth on at start-up. | In: R2 = 1 or 0. |
| 22 | Save changed pairings and names now. | |
| 30 | The stack's notes, oldest first. | In: R2 buffer, R3 size. Out: R3 bytes written. |

The other reasons are used by `!Bluetooth` and `!BTSetup` for sound output,
mouse buttons and volume. See the comments in `port/c/module_core`.

Reason 2 returns:

| Register | Meaning |
|---|---|
| R1 | State: 0 off, 1 starting, 2 configuring, 3 ready, 4 stopping, 5 failed. |
| R2 | The error that stopped the stack, or 0. |
| R3 | A number that changes whenever the device list, links, pairings or profiles change. |
| R4, R5 | Passkey display: R4 changes when there is a new passkey, R5 is the passkey. |
| R6 | The last problem code, or 0. |
| R7 | Non-zero while scanning. |
| R8 | The pairing question: bits 0 to 7 kind (0 none, 1 confirm a number, 2 type a number); bits 8 to 30 a generation that changes with each question; bit 31 set when discoverable. |
| R9 | The number to confirm, for kind 1. |

### Scan (`&D7BC9`)

In: R1 = seconds to scan, 1 to 60. R1 = 0 stops a scan. The stack must be
ready.

### Devices (`&D7BCA`)

In: R2 = word-aligned buffer, R3 = its size in bytes.

The buffer is filled with a word holding the number of entries, then a word
holding the generation, then 96-byte entries. Connected devices come first,
then paired ones, then those found by the last scan.

| Offset | Size | Contents |
|---|---|---|
| 0 | 6 | Address, least significant byte first. |
| 6 | 2 | Flags: see below. |
| 8 | 1 | Signal strength (RSSI), signed. |
| 9 | 1 | Address type (LE: 0 public, 1 random). |
| 10 | 3 | Class of device. |
| 13 | 1 | Link: 0 none, 1 connecting, 2 connected. |
| 14 | 1 | Profile state. |
| 15 | 1 | Security level. |
| 16 | 64 | Name, zero-terminated. |
| 80 | 2 | LE appearance. |
| 82 | 1 | Battery level in per cent (LE devices), or 255 when unknown. |

Flags: `&001` audio sink, `&002` hands-free, `&004` HID, `&008` keyboard,
`&010` mouse, `&020` Low Energy, `&080` paired, `&100` connected.

### Connect (`&D7BCB`)

In: R1 = address (6 bytes); R2 = profile, 1 A2DP, 2 HID, 3 LE HID; R3 bit 0
= Low Energy, bits 8 to 15 = address type. Pairs first if the device is not
paired; any question is reported through Core reason 2.

### Disconnect (`&D7BCC`)

In: R1 = address. The device is not reconnected automatically afterwards.

### Keys (`&D7BCD`)

| R1 | Action |
|---|---|
| 0 | Read: R2 buffer, R3 size. Out: R3 bytes used, R4 entry size. |
| 1 | Load: R2 buffer, R3 bytes, in whole entries. |
| 2 | Forget: R2 = address. Also disconnects the device. |

The module keeps the pairings in `Choices:Bluetooth.Keys` itself;
applications do not need to load or save them.

### Audio (`&D7BCE`)

| Register | Out |
|---|---|
| R1 | A2DP state. |
| R2 | Audio packets sent. |
| R3 | Underruns. |
| R4 | Sound device state. |
| R5 | Late packets. |
| R6 | Sound level meter. |
| R7 | ACL packets sent. |
| R8, R9 | Transport counters: see `port/c/module_core`. |

### Adapter (`&D7BCF`)

Out: R1 = 1 when an adapter is plugged in, otherwise 0. R2 = 1 when the
loaded USB stack suits it. R3 = vendor ID, with the product ID in the upper
16 bits.

### Diagnostics (`&D7BD0`)

In: R1 = tone length in milliseconds, up to 5000. Out: R1 = 1 when the tone
started.

### Files

| File | Contents |
|---|---|
| `Choices:Bluetooth.Keys` | Pairings, written by the module. |
| `Choices:Bluetooth.Names` | Device names, one line each: address, space, name. |
| `Choices:Bluetooth.NoAuto` | Devices not to reconnect automatically, one address per line. |
| `Choices:Bluetooth.Config` | Module settings (`Power=`, `Reconnect=`). When missing, Bluetooth is on and reconnects. |
| `Choices:Bluetooth.Settings` | `!BTSetup`'s settings. |

## Licence

BSD 2-Clause: see `LICENSE`. A few files derive from NetBSD (BSD licence) or
from RISC OS USBDriver (Apache License 2.0) and keep those licences: see
`THIRD-PARTY-NOTICES.md`.
