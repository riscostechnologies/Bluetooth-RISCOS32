# Native RISC OS USB backend contract

## Purpose and selection

`BluetoothVoice` already drives the NetBSD-derived controller, ACL, L2CAP,
SDP, RFCOMM, HFP and SCO state machines through the ticketed `host_bridge`
contract. The native backend must implement that same contract with USBDriver
and DeviceFS. Protocol owners must not contain separate native and emulator
state machines.

At module initialisation, transport selection is ordered as follows:

1. Inspect the private emulator bridge. Select it only when its ABI and raw USB
   result are usable.
2. Enumerate `Service_USB` records and select a supported native Bluetooth
   controller only when the complete native operation table is present.
3. Otherwise publish zero capabilities and return `BackendUnavailable` from
   `BluetoothVoice_Connect`.

A detected controller alone is not enough to advertise playback, capture, HFP
or native transport. The module publishes those capabilities only after event,
command, ACL and SCO operations can all be opened, pumped, cancelled and closed.

## Controller discovery and ownership

The backend enumerates `Service_USB` reason `Connected`, copies the selected
record through `btv_usb_service_decode`, and releases every provider-owned RMA
record with `OS_Module` reason 7. It accepts the standard Bluetooth class tuple
E0/01/01 and the descriptor roles validated by `btv_usb_select`; it does not
bind only by the current `USBn` enumeration name.

One module workspace owns one controller. `open` claims the selected HCI
interface at alternate 0 in this order:

- event IN, interrupt;
- ACL IN, bulk;
- ACL OUT, bulk.

If opening a stream fails, already-opened streams are closed. The backend then
tries other discovered controllers with asynchronous control support. If none
can be opened, the bridge tries an available built-in Pinebook Pro or Raspberry
Pi radio. The actual selected controller identity is used for firmware startup.
The fallback has host tests but has not yet been verified on physical hardware.

If an opened native radio fails before Ready, the module records its current
DeviceFS name only when another suitable USB controller or built-in radio is
available. On the next start, discovery skips recorded names; the desktop's
existing retry loop normally requests that start. Names are temporary, bounded
to eight, and cleared after Ready, cancellation, exhaustion, or an alternative
open failure. An adapter that fails after Ready is not excluded. A pending USB
control request still prevents reuse of its native workspace until it drains;
the exclusion does not relax that ownership rule. Host tests exercise these
decisions and simulated selection, but not physical hot-plug or startup.

All DeviceFS special fields use the shared `btv_usb_stream_path` builder. Its
semicolon-separated output is the only supported pathname construction path.
Each stream handle is retained until the final ticket using it has drained.

The implementation in `port/c/native_usb` provides module-safe `Service_USB`
discovery, transactional event/ACL stream open and rollback, ticketed control,
bulk and isochronous I/O, plus SCO alternate stream ownership. `host_bridge`
selects this backend when the emulator's private transport SWI is absent, so
the public BluetoothVoice SWIs can operate directly through DeviceFS. Physical
qualification remains required before this path is described as supported.

The native backend requires DeviceFS capability bits 0 and 1 from extension
call `0x80000009`. These identify the patched USBDriver asynchronous control
and completed-request release paths.
The stock USBDriver 1.31 implementation ignores R6 poll mode and enters a
synchronous default-pipe request; that request froze the physical i.MX6 during
HCI Reset. A first patched implementation still entered EHCI from inside the
DeviceFS call and also froze the iMX6. The corrected implementation copies the
request and defers controller submission to an OS callback after
`DeviceFS_CallDevice` returns. The probe refuses control commands when either
required capability is absent. Its `--control-safety` gate exercises the same
deferred path first with a read-only USB device-descriptor request.

The bundled USBDriver 1.35 (`desktop/modules/USBDriver`, SHA-256
`a854ea45f846164b5dd0e39649fb108bec73b6b7e5aacd26eaa64be45547f1c1`)
contains the asynchronous and release extensions. Inspection of this binary
shows that the control-IN path permits short transfers, while its completion
interface exposes only a status byte and releases the underlying transfer. It
does not expose the actual byte count. A successful status therefore cannot
establish that an input buffer was filled. MediaTek vendor register and WMT
reads need a length-reporting interface before they can be used safely; do
not infer a length by inspecting unchanged buffer bytes or private driver
memory. This observation has not been tested against a physical MediaTek
controller.

The matching 1.35 source was recovered from the local `BlueToothSource` tree.
The original, unmodified `usbmodule` had SHA-256
`564fe54c696a63326c03a61e8eaf88145d287528902209d689dc9ace69d3ecc1`;
`port/usbdriver-colin/usbmodule` contains the experimental modifications and
therefore has a different hash. The original build output matches the bundled
binary. The existing
OUT path copies the payload into a driver-owned transfer buffer before USB
submission; a queued start is cancelled on detach. In contrast, the existing
control-IN path gives the transfer the caller's buffer, and detach can orphan
an active transfer if its host controller does not complete abort immediately. Any new control-IN
interface must also isolate the input buffer until completion or cancellation,
not merely add a length field.

The extended driver uses its own input buffer to keep a late transfer from
writing into a released Bluetooth client buffer. This does not by itself prove
that USBDriver's device and pipe objects survive an asynchronously completing
host-controller abort: the recovered USBDriver `dev/usb/c/usbdi` stops its
abort loop if the host does not dequeue a transfer, while `usb_subr` can then
free the pipe and device during disconnect. The inspected DWC, EHCI and NHUSB
XHCI source paths call their completion routine during abort, but other
versions or controllers may differ. The host tests simulate client-buffer
ownership; they do not prove controller DMA, pipe and device lifetimes on
hardware. Those
lifetimes must be qualified before distributing the extended driver.

Device removal marks every outstanding ticket as an I/O failure and prevents
new submissions. The module listens for `Service_DeviceDead` and matches its
R2 DeviceFS handle to the handle captured from `GetHandles2`; USBDriver dying
or dead notifications invalidate the selected native device as well. It does
not dereference or release a control-status address after either notification.
The next foreground pump drains failed completions and transitions the session
to failed/disconnected state.

## Non-blocking ticket operations

The public module SWIs must not block RISC OS. The backend therefore maps the
existing bridge operations to fixed workspace tickets:

| Bridge operation | Native operation |
| --- | --- |
| `inspect` | Copy and validate `Service_USB` records without opening a stream. |
| `open` | Open the three interface-0 streams and initialise ticket queues. |
| command `submit` | Copy the HCI command, issue the USB class request with R6 bit 0, and retain the returned pollable status byte. |
| event/ACL input `submit` | Reserve the next read ticket for its persistent DeviceFS stream. |
| ACL output `submit` | Copy data into ticket storage and wait for sufficient DeviceFS buffer space before writing. |
| `poll` | Inspect control status or DeviceFS buffer space, perform only a bounded available read/write, and return `Pending` or one completion. |
| `cancel` | Mark the ticket cancelled, stop new I/O, and retain it until the underlying request is no longer active. |
| `close` | Refuse while tickets remain, then close SCO and HCI streams and clear copied device state. |

The implementation uses a monotonically increasing nonzero ticket identifier
and a fixed slot count. A slot is not reused until its completion has been
returned exactly once. Caller buffers are never retained: output and command
payloads are copied at submission, and input is copied into
`btv_host_bridge_completion` at poll time.

USBDriver control status values 0, 2 and 4 remain pending. Value 1 completes
successfully; stall, timeout, inactive and unknown values complete with an I/O
error. USBDriver 1.31 can execute the request synchronously despite R6 bit 0
and return no R7 status pointer; a successful SWI in that case is an immediate
completion. A foreground warning threshold never frees a request whose
USBDriver status is still active; its copied payload and ticket remain owned
until a terminal status is observed.

A close is bounded even when USBDriver never completes a control request.
After its poll limit, the backend closes stream handles but quarantines the
request's copied payload and status pointer. It refuses to rediscover or reuse
that native workspace, and module finalisation returns Busy, until later polling
can release every terminal request or the USB device/driver death service has
invalidated the provider. A timed-out disconnect similarly keeps its command
buffer and stops sending further disconnects. Device-death notifications still
reach a quarantined native backend after selection has fallen back to a built-in
radio. These paths have host simulations; physical unplug and driver-restart
behaviour remains unverified.

## Voice streams

`voice(alternate)` validates interface 1 through the copied descriptors before
calling `USBSetInterface`. Alternate zero closes SCO streams and releases voice
bandwidth. Alternates 1 through 5 open isochronous IN and OUT endpoint 3 using
the shared path builder and the packet size advertised by that exact alternate.

SCO submission preserves the bridge packet contract for the fixed-size CVSD
schedule: up to 32 packet records with calculated byte offsets and lengths.
DeviceFS exposes a byte stream rather than per-packet USB completion status, so
the native backend can report only successful fixed-size records; a stream I/O
failure fails the whole ticket. Four input and four output tickets may be
outstanding because `bridge_sco` pipelines four slots per direction.
Cancellation drains every slot before changing the alternate or closing the
controller. Physical loss and short-packet behaviour are still unverified.

## Physical qualification gates

Qualification on each physical board runs in this order:

1. `--transport-open`: open and close event plus ACL streams without commands.
2. `--hci-control`: pollable HCI Reset and Read Local Version using event input.
3. `--hci-version`: combined event, ACL and controller bootstrap gate.
4. Inquiry with the headset kept out of pairing mode until the inquiry command
   is ready.
5. Timed pairing, authentication, encryption, SDP, RFCOMM and HFP negotiation.
6. Bidirectional SCO playback/capture, disconnect, reconnect and unplug recovery.

An earlier gate cannot qualify a later one. The i.MX6 result does not qualify a
Pi 4, Titanium or emulator.

### Experimental USBDriver control reads

The `port/usbdriver-colin` files are an experimental extension to the source
matching the bundled USBDriver 1.35. They are not built into the installer.
The Bluetooth module has a capability-gated vendor control interface and an
experimental MediaTek startup sequence. The bundled provider lacks the
required capability, so the sequence does not run with the current installer.
Existing chipset support remains unchanged.

A future client must first check capability bits 0, 1 and 2. Bit 2 indicates
that the provider owns the DMA buffer for asynchronous control input and
supports `DeviceCall_USB_RequestLength` (`0x8000000b`). After a successful
request, pass its status-byte pointer in r3; r4 returns the actual byte count.
Query before releasing the request. Pending, failed, released or foreign
requests return an error. A zero-byte successful transfer is valid. Input data
is copied to the client only on successful completion; a detached controller
uses driver-owned storage rather than the client's memory. Correct cancellation
also depends on the host controller completing or safely draining transfers
before USBDriver frees its device and pipe structures, as described above.

The host suite exercises the control functions and the native transport
against a fake USB provider, including older capability sets, short reads,
partial writes, release failures and delayed cancellation. The candidate has compiled
using Norcroft and support objects from the matching original build, but it
has not been validated on RISC OS hardware. The connected MediaTek startup
sequence is also untested on hardware. Do not substitute the candidate for the
bundled USBDriver until it has been tested on target devices.

The candidate can be rebuilt separately from the recovered original 1.35 build
tree and NorcroftUniversal:

```sh
USB_DRIVER_TREE="/path/to/recovered/usbdriver-colin" \
  bash scripts/build-usbdriver-experimental.sh
```

`DDE_ROOT_DIR` and `DDE_VENV` select the toolchain and Python environment. The
script verifies the original bundled driver and the 16 unchanged support
objects by SHA-256, copies that tree into a new directory under `build`, then
recompiles the modified `usbmodule` and links it against those objects. The
full recovered build tree is required; it is not all present in this
repository. The object checks do not validate every source header or the
Norcroft toolchain, so changes to either require requalification. No shipping
module is overwritten. The candidate still identifies itself as USBDriver
1.35, so keep it separate until hardware qualification.
