# BluetoothVoice changes

## Development build 1.50 (27 Dec 2026)

* Recognise standard Bluetooth service UUIDs in 32- and 128-bit advertising
  and inquiry lists, so input and audio devices can be classified.
* Discover standard HID characteristics encoded as 128-bit Bluetooth UUIDs,
  including when declaration widths change within a service.
* Host simulations cover scan classification, pairing, report delivery,
  cached reconnect and unrelated UUIDs. Physical-device testing is needed.

## Development build 1.49 (27 Dec 2026)

* List all eight experimental BCM20702 USB firmware filenames in the
  installer ReadMe, including the four adapters added in 1.47.

## Development build 1.48 (27 Dec 2026)

* Match device-row backgrounds and text to the Devices dialog colour.
* Check complete Low Energy advertising reports, including all signal-strength
  bytes, before reading or processing any report.
* Ignore truncated classic inquiry and pairing events without reading missing
  fields, clearing prompts or automatically confirming a pairing.
* Host simulations and address/undefined-behaviour sanitizer tests cover
  truncated events. Physical-device testing remains outstanding.

## Development build 1.47 (27 Dec 2026)

* Recognise four additional documented BCM20702 USB identities, including
  Belkin, AzureWave, Broadcom and Dynex/Insignia adapters.
* Select optional owner-supplied, board-matched firmware only after checking
  the controller manufacturer and expected revision. No additional firmware
  is included.
* Host simulations cover the USB layouts, missing and malformed images, and
  matching and mismatched revisions. Physical-device testing is outstanding.

## Development build 1.46 (27 Dec 2026)

* Retry Low Energy pairing and encryption setup commands when the shared
  controller command queue is full, clearing retained parameters on failure.
* Cancel queued setup commands on failure or disconnect and ignore the reply
  to a cancelled in-flight command. Report unanswered setup commands to the
  pairing state instead of silently waiting for a separate timeout.
* Host simulations cover pairing, bonded reconnect, full queues, disconnect,
  late replies and timeout. Physical-device testing remains outstanding.

## Development build 1.45 (27 Dec 2026)

* Remove pairing-key fragments and passkeys from diagnostic notes and text
  reports. The pairing interface still displays a passkey when needed.
* Limit native USB packet traces to transport headers and safe internal
  notes, clearing the unused bytes whenever a trace slot is reused.
* Host tests cover diagnostic output and trace truncation; physical-device
  testing remains outstanding. Older reports may contain pairing data.

## Development build 1.44 (27 Dec 2026)

* Retry Low Energy pairing and key-distribution messages when the transmit
  queue is full, preserving their order before starting GATT discovery.
* Bound and defer early peer messages until queued pairing output is sent;
  clear retained pairing data on failure or disconnect.
* Host simulations cover complete pairing with congestion at several stages,
  passkey entry, key distribution, timeout and cleanup. Physical-device
  testing remains outstanding.

## Development build 1.43 (27 Dec 2026)

* Retain replies to peer-initiated ATT requests when the link queue is full.
  Pending confirmations and peer replies take priority over deferred discovery.
* Complete peer MTU negotiation only once the reply is queued, including
  overlapping exchanges. Reject malformed MTU requests and bound stalls.
* Host simulations cover queue pressure, both MTU response orders, invalid
  requests, timeout and disconnect. Physical-device testing is outstanding.

## Development build 1.42 (27 Dec 2026)

* Support indication-only Low Energy input and Battery Level characteristics,
  while preferring notifications when both modes are advertised.
* Preserve each input report's subscription mode in the existing bond layout;
  validate the saved flags before using a cache.
* Retry indication confirmations when the link queue is full, and avoid
  discarding cached HID handles for known input or battery indications.
* Host simulations cover indications, mixed modes, reconnect, invalid cache
  flags and queue congestion. Physical-device testing remains outstanding.

## Development build 1.41 (27 Dec 2026)

* Retry Low Energy HID and battery setup requests when the link transmit
  queue is full. Keep protocol-mode and subscription messages in order.
* Ignore unmatched or premature responses, clear queued work on disconnect,
  and bound queue stalls without dropping an established input device for
  an optional battery search.
* Host simulations cover queue pressure, retries, response ordering, timeout
  and disconnect. Physical-device testing remains outstanding.

## Development build 1.40 (27 Dec 2026)

* Retry Low Energy keyboard LED changes when the ACL transmit queue is full;
  boot-mode keyboards also synchronise the initial LED state.
* Ignore a boot-keyboard report when any key slot contains a keyboard error
  usage, preserving held keys and modifiers until a valid report arrives.
* Host simulations cover congestion, retries and errors in every key slot.
  Physical-device testing remains outstanding.

## Development build 1.39 (27 Dec 2026)

* Include recognised boot-only adapters in USB fallback when another radio
  is busy or fails startup. Prefer already-running HCI adapters, and require
  asynchronous control for either type.
* Host simulations cover mixed HCI and AR3011 adapters, multiple boot
  devices, unavailable control and service-record errors. Physical-device
  testing remains outstanding.

## Development build 1.38 (27 Dec 2026)

* Add experimental Atheros AR3011 boot-only USB discovery and firmware
  upload, with the unmodified redistributable firmware and its licence.
* Check the exact image and boot interface, handle removal and wait for one
  matching runtime adapter on the same bus before starting Bluetooth.
* Host simulations cover complete uploads, premature unplug, failures,
  timeouts and ambiguous re-enumeration. Physical hardware testing is needed.

## Development build 1.37 (27 Dec 2026)

* Discover Low Energy Battery Level characteristics and their descriptors
  across multiple ATT responses, including expanded Bluetooth UUIDs.
* Restrict notification setup to the Battery Level characteristic's own
  descriptor range. Malformed battery discovery leaves input working and
  never writes to an unrelated characteristic's notification setting.
* Host simulations cover paged and read-only battery services, mixed UUIDs,
  unrelated responses, malformed data and neighbouring characteristics.
  Physical-device testing remains outstanding.

## Development build 1.36 (27 Dec 2026)

* Continue Low Energy HID descriptor discovery across multiple ATT replies,
  including replies that switch between 16-bit and 128-bit UUIDs. Recognise
  Bluetooth descriptors encoded as expanded 128-bit base UUIDs.
* Refresh earlier LE descriptor caches once without discarding pairing keys,
  since earlier discovery could omit input reports. Reject malformed pages
  rather than subscribing to the wrong descriptor.
* Host simulations cover both descriptor orders, mixed UUID widths, old bond
  migration and invalid responses. Physical-device testing is outstanding.

## Development build 1.35 (27 Dec 2026)

* Preserve all Low Energy input reports on reconnect. Devices with more than
  four inputs rediscover their layout instead of saving a truncated cache;
  ambiguous older caches refresh without discarding the bond. Complete new
  four-report caches and compatible smaller older caches reconnect quickly.
* HID discovery ignores unrelated characteristics without losing descriptor
  boundaries, including boundaries set by 128-bit UUIDs. Too many relevant
  characteristics fail explicitly instead of binding the wrong descriptors.
* Host simulations cover multi-report reconnects, old cache migration and
  long characteristic lists. Physical-device testing remains outstanding.

## Development build 1.34 (27 Dec 2026)

* Negotiate Low Energy ATT MTUs up to 517 bytes before HID discovery or
  cached reconnection. Report Map reads use the negotiated size, and larger
  HID notifications can pass through ACL fragmentation and reassembly.
* Use the 23-byte default when an exchange is declined or invalid, handle
  peer-initiated and overlapping exchanges, and stop on transaction timeout.
* Host simulations cover long Report Maps, a fragmented 504-byte keyboard
  report, default-size devices and reconnects. Physical testing is pending.

## Development build 1.33 (26 Dec 2026)

* Extend the experimental MediaTek identity gate to ten documented MT7921
  and MT7922 USB identities, while retaining exact controller-revision and
  safe-control-read checks. BTReport records when the provider cannot run
  the firmware loader and the controller's existing firmware is tried.
* Host tests cover the capability gate, the reported 13d3:3610 composite
  layout and a simulated complete startup. The bundled USBDriver still lacks
  the necessary control-read extension; physical qualification is pending.

## Development build 1.32 (26 Dec 2026)

* Fix UART packet-length overflow when receiving an oversized ACL packet;
  discard the packet and resume parsing at its boundary.
* Validate the full HCD file before sending firmware records to Pinebook Pro
  or Raspberry Pi built-in radios. Empty and truncated files now fail with a
  diagnostic. The Pi loader also stops when a firmware command is refused.
* Build installers from a firmware manifest so locally supplied firmware is
  not accidentally included in a distributable package.
* Host tests exercise maximum-length H4 packets, malformed HCD files and the
  Pi startup failure and success paths. Hardware testing remains outstanding.

## Development build 1.31 (26 Dec 2026)

* Recognise four documented BCM20702A1 vendor-class USB identities. Each can
  use its own optional owner-supplied HCD, after the controller reports the
  expected Broadcom manufacturer and LMP revision; invalid images are rejected.
  If the file is absent, startup tries the existing controller firmware.
* Host tests cover descriptor selection, the complete startup path with and
  without an image, wrong chip identity and malformed images. The additional
  devices and user-supplied firmware have not been tested on RISC OS hardware.

## Development build 1.30 (26 Dec 2026)

* Incomplete consumer-control and game-controller groups no longer invent
  releases or zero-valued axes. A complete group in the same report can still
  update, and recognised short classic reports do not fall back to boot mode.
* Host tests cover classic and Low Energy paths, including held keys and
  controller directions. Physical-device testing is still needed.

## Development build 1.29 (26 Dec 2026)

* If a USB radio opens but fails while starting, the next start prefers an
  available alternative USB or built-in radio. A lone radio is still retried;
  exclusions are temporary and clear when startup succeeds or is cancelled.
  Failures after Ready do not silently move an active session.
* Host tests cover multiple radios, missing or busy alternatives, record
  release failure and the module's startup-state transitions. Physical RISC OS
  testing is pending.

## Development build 1.28 (26 Dec 2026)

* Extend the experimental legacy Intel loader to USB ID `8087:07dc` and six
  more exact firmware revisions. Commands with multiple expected events wait
  for all of them before continuing, with an inactivity timeout.
* All seven supplied firmware files pass complete host simulations; the 7260
  and 7265 paths also run through the core in simulated USB tests. Physical
  Intel adapter and RISC OS hardware testing remains outstanding.

## Development build 1.27 (26 Dec 2026)

* Add experimental firmware loading for the legacy Intel 7265/3168 USB IDs
  `8087:0a2a` and `8087:0aa7`, limited to the one supported unpatched firmware
  revision. Already-patched matching controllers continue without a download;
  unknown revisions and missing or altered images stop safely.
* Host simulations exercise the entire supplied image, startup, and error
  handling. Physical adapter and RISC OS hardware testing is still needed.

## Development build 1.26 (26 Dec 2026)

* Consumer-control bitmaps with more than eight controls use both existing
  layout slots, allowing volume and mute keys past the eighth bit to work.
  The stored pairing format is unchanged. Older cached layouts that missed
  these controls may need re-pairing so the descriptor is read again.
* Parser, classic HID and Low Energy host simulations pass; physical-device
  testing is pending. This does not add support for further radio chipsets.

## Development build 1.25 (26 Dec 2026)

* Incomplete keyboard key or modifier groups leave their previous state alone,
  while complete groups can still update. This prevents short classic and Low
  Energy reports from releasing unreceived keys.
* A partially received pointer axis contributes no movement rather than using
  an incomplete value. Full rollover errors remain rejected.
* Host and sanitizer tests pass; physical RISC OS hardware testing is pending.

## Development build 1.24 (26 Dec 2026)

* Report-mode mice retain button state across separate report IDs and preserve
  button bits missing from a short report, for both classic and Low Energy HID.
* Wheel conversion uses bounded arithmetic; extreme mouse values and oversized
  option variables no longer overflow the mouse processing arithmetic.
* These changes have host and sanitizer tests, but have not been verified on
  physical RISC OS hardware. The experimental MediaTek driver remains separate.

## Desktop app 0.44 (15 Oct 2026)

* The legacy PreDesk `LoadUSB` script is inert. The icon bar task loads USB
  drivers only after checking for an adapter. Saving settings removes the old
  PreDesk entry. This avoids replacing USBDriver during boot without restoring
  the Pi 4's DWC controller.
* The app refuses to replace a loaded BluetoothVoice older than 0.34, whose
  finalisation can abort on a machine without an adapter. It also treats an
  adapter-check error as absence instead of proceeding with a USB swap.
* These changes are built and staged but not yet verified on hardware.

Written from the code and the test suite, not from memory.  "Verified on
hardware" means a fix confirmed on a real machine; "observed" is something seen there. Everything else is covered by
the host simulation (`test/run_bt_core.sh`, `scripts/test-core.sh`) only.

## Observed on hardware (Titanium, 23 Sep 2026)

* **0.26 - role change.**  `AudioDiag` reports `role master`: the core no
  longer allows a role switch, so it stays master of the link.  This did
  not by itself raise the packet rate.
* **0.28 - quitting mid-stream took the machine down**, once: it still
  answered ping but never reached the desktop again.  The cause given under
  0.29 is a diagnosis from the code, not something reproduced; the earlier
  "NULL POINTER" quit on 0.15 had a different cause (an unsafe unregister
  order) and is not the same fault.

## Fixed in code, not yet verified on hardware

* **0.28 - A2DP capped at 50 packets/s.**  Measured: `sent 50 (50/s)
  nocredit 50 free 0/10`, one `ACL>` then one `EVT 0x13` (count 1) forever.
  Cause: one Event IN transfer in flight, polled once per 2 cs pump, so the
  core learned of at most one finished packet per pump.  Now
  `BTC_EVENT_SLOTS` (8) transfers are queued.  `OS_CallEvery` cannot tick
  faster than 2 cs (the kernel rejects a period of 0), so the answer is to
  drain more per pump, not to pump faster; `BTC_PUMP_MS` is checked at
  build time.
* **0.31 - receive path capped the same way.**  One ACL IN transfer meant
  50 incoming packets/s shared across every link, below what one mouse
  sends.  `BTC_ACL_IN_SLOTS` (4) are now queued.
* **0.29 - audio device released from a callback.**  Handing the controller
  back means `Sound_SelectDefaultController`/`OS_Hardware`, which cannot run
  while SoundDMA fills a buffer.  The callback now sets a flag and the next
  SWI does it in the caller's foreground.
* **0.27 - USB stack only swapped when an adapter is present** (new Core
  SWI reason 15), so a machine without one never has its keyboard and mouse
  restarted at start-up.
* **0.32 - automatic reconnection of bonded devices** (`bt_reconnect`,
  ported from the 64-bit tree).  Low Energy input devices, then classic
  input devices, then speakers.  The call is made again when the desktop
  hands over the bonds, because here they arrive after the core starts.
* **0.33 - report-mode mouse "feel"** (`hid_input`, ported from the 64-bit
  tree): gentle acceleration, sub-pixel remainders, wheel notches, natural
  scrolling, extra buttons that start applications.
* **0.34 - `Mod_Final` aborted on a machine with no adapter.**  Found on a
  Pi 4 (offset &243F0 of 0.30, in `btp_le_link_closed`) and mapped from a
  rebuilt 0.30.  `core->profiles` is set only by `btc_start()`, so a core
  that never started has none, and finalisation dereferenced it, leaving a
  `DEADDEAD` module.  `btp_shutdown` now returns early.
* **0.35 - the Audio SWI had the same flaw** in `btp_a2dp_status`, so
  `AudioDiag` or any audio status poll aborted on such a machine.

## Application (!Bluetooth 0.43)

* `DWCDriver` is in the controller-restart list.  The Pi 4's USB is DWC
  OTG; without it a USB-stack swap would kill USBDriver and restart nothing.
* The status line names a saved speaker by its saved name, not its address.
* Core failures read as sentences, with the hex code kept on the end.

## Test changes worth knowing

* The fake transport no longer completes a transfer in the pump that
  submitted it, and can report one finished packet per event (as the
  DM-40BT's controller does).  With `BTC_EVENT_SLOTS` set to 1 the
  simulation reproduces the 50 packets/s measured on the hardware; with 8 it
  carries 173 against the 172 a 44.1 kHz stream needs.
* `shutdown_never_started` reproduces both no-adapter crashes under UBSan.

## Not done

* LE Secure Connections (`p256`, `hid_report`, and the larger `bt_le`) from
  the 64-bit tree: about 1900 lines across pairing and input, not worth
  landing without an adapter to test against.
* Nothing in 0.27-0.35 has run against a real Bluetooth adapter.
