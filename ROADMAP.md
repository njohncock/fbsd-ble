# Roadmap

**Final state, 22 December 2026.** The project stopped here as a proof
of concept (PROVENANCE.md, D38). This file is kept as a record.

| Milestone | Final state |
|---|---|
| M0. References and a baseline | Done |
| M1. Design | Drafted; never formally reviewed |
| M2. LE pairing (SMP) | Works on hardware: legacy and Secure Connections pairing, Just Works and Passkey Entry, stored keys. Not done: devices with resolvable private addresses (no test device used them). |
| M3. GATT client | Done |
| M4. HOGP in `bthidd` | Works on hardware: a mouse and a keyboard. Not done: Battery level, Protocol Mode. |
| M5. Reconnection and daily use | Works on hardware: auto-connect, device sleep, laptop suspend and resume. Not done: upstreaming. |
| Later goals | Not started |

The first goal is Bluetooth LE mice and keyboards (HOGP). The milestones
build on what FreeBSD already has (PROVENANCE.md, K1 and K3): LE connections,
the ATT and SMP fixed channels as L2CAP sockets, and every HCI event
visible to a root daemon on a raw HCI socket. What is missing is in user
space: LE security (SMP, key storage, starting encryption), a GATT
client, and HOGP in `bthidd`.

Each milestone ends with PROVENANCE.md updated and the change reviewed
against `style(9)`. Protocol facts are cited from the specification (S1,
S5) as they are used.

## M0. References and a baseline

**Done 2026-12-19.** Results in `docs/baseline.md`: everything up to
GATT discovery works with the stock kernel (apart from bugs K8 and K9);
the test mouse needs bonding and encryption (K12, D4).

- Download the specifications into `refs/` (README.md) and record their
  versions in PROVENANCE.md.
- On real hardware (the development laptop's Intel AX201), check what works
  today with the in-tree tools: `hccontrol le_enable`, `le_scan`,
  `le_connect` to an LE mouse or keyboard, and an L2CAP socket on the ATT
  channel. Write down what happens in `docs/baseline.md`.
- Get the LE devices to test with: at least one LE-only mouse and one
  LE-only keyboard, and note how each pairs (Just Works, passkey, LE Secure
  Connections or legacy) and whether it uses a random address.

## M1. Design

**Drafted 2026-12-19** in `docs/design.md`, for review.

`docs/design.md`, before any code:

- **Where LE security lives.** Probably `hcsecd`: it already owns pairing
  and keys, and the LE events it needs arrive on the same raw HCI socket
  as the PIN and Link Key requests it answers today (K3). It gains
  an SMP side on the SMP fixed channel. Classic behaviour and
  `hcsecd.conf` stay as they are; LE keys go in their own file beside
  `/var/db/hcsecd.keys`, so the existing file format does not change.
- **Cryptography.** SMP needs AES-128, AES-CMAC and, for LE Secure
  Connections, P-256 ECDH (S1, Vol 3 Part H). Two routes, both available
  without new dependencies: the controller's own HCI commands (LE Encrypt,
  LE Read Local P-256 Public Key, LE Generate DHKey, which FreeBSD already
  defines or receives), or `libcrypto` from the base system's OpenSSL.
  Choose one, with reasons, in the design.
- **Addresses and privacy.** Many LE keyboards and mice use resolvable
  private addresses, which change. The host must store each device's
  Identity Resolving Key (distributed during pairing) and resolve the
  address when the device returns, in software or with the controller's
  resolving list.
- **The GATT client.** Where it lives (inside `bthidd` first, or a small
  library in `lib/libbluetooth` if other programs will need it) and its
  interface.
- **Reconnection.** A paired LE device announces itself by advertising
  when it wakes. Who scans for it, who connects, and how this fits with
  `bthidd`'s existing client and server roles.
- **Configuration.** How an LE device is described in `bthidd.conf` and
  `hcsecd.conf`, and how `bthidcontrol` and `bluetooth-config` learn about
  LE, compatibly with the existing syntax.

## M2. LE pairing (SMP)

**In progress.** Written and tested offline, 2026-12-19:

- the SMP cryptographic functions and P-256, `hcsecd/btsm_crypto.c`,
  against the specification's sample data (PROVENANCE.md, D13);
- the Security Manager as Central, `hcsecd/btsm.c`, against a simulated
  device (D16);
- `hcsecd` itself: LE connections, pairing, encryption with stored keys,
  the LE key file and the waiting interval after failures
  (`hcsecd/le.c`, `hcsecd/le_keys.c`; D17, D18).

On hardware, 2026-12-19: the test mouse paired (LE legacy pairing, Just
Works) and its key was saved; protected values became readable
(PROVENANCE.md, K28).

Reconnecting encrypted the link with the saved key, without pairing
again (K29).

The bonded mouse keeps its address across sleep and channel switches
(K30), so it needs no IRK.

The stuck pending connection a missed connection attempt leaves behind
(K8) is fixed in the kernel (D23); `bthidd` still cancels it on a stock
kernel (D21).

Still to do: address resolution for devices that use resolvable private
addresses (D12), with a device that does. `hcsecd` secures LE links that
were already open when it started (D26, K43); `bthidd` still drops a link
left unencrypted for 30 s (D24).

- Pairing over the SMP channel: LE legacy pairing and LE Secure
  Connections, Just Works and Passkey Entry, with the host as DisplayOnly
  so it never needs an answer (design D8).
- Key distribution: store the LTK, IRK and identity address per device.
- Start encryption (HCI_LE_Enable_Encryption) when a bonded device
  connects; as Central the host never receives the Long Term Key Request
  (PROVENANCE.md, K13).
- Pairing the same way as classic devices: a `device` entry in
  `hcsecd.conf`, SIGHUP, then a connection; the passkey for keyboards
  logged with syslog (design D8).

## M3. GATT client

**Done 2026-12-19.** `bthidd/gatt.c`: every item below, and the GAP
Service our side must serve (PROVENANCE.md, D19). Tested offline and
on the test mouse, unencrypted and encrypted: full discovery, long
reads, notifications enabled, mouse reports received (K32, K33).

- ATT requests and responses: MTU exchange, Find Information, Read By
  Type, Read By Group Type, Read, Read Blob, Write, notifications.
- GATT procedures: primary service discovery, characteristic and
  descriptor discovery, enabling notifications through the Client
  Characteristic Configuration descriptor.

## M4. HOGP in `bthidd`

**Status: working on hardware (2026-12-19, K35).** The test mouse moves
the pointer through `bthidd -u`. Done: HID Service setup, Report
References, notifications, Input Reports to `hid_interrupt()`, LED output
through `hogp_output()` (offline tests only; the mouse has no LEDs).
`bthidcontrol scan` and `query` set up LE devices without development
tools (D22, K37). Not done: Battery level (the mouse refuses the read,
K33); Protocol Mode is left at its default (Report mode).

- For an LE device: find the HID Service, read its Report Map (the HID
  report descriptor), map each Report characteristic to its report ID and
  type, enable notifications on the input reports, and hand each
  notification to `bthidd`'s existing report handling, so keyboards and
  mice come out through `vkbd`/`sysmouse` or `uinput` as they do for
  classic devices.
- Output reports (keyboard LEDs) and Protocol Mode where needed.
- Battery level from the Battery Service, for later use by desktop tools.

## M5. Reconnection and daily use

**In progress.** Installed on the test machine with
`tools/local-install.sh` (K38); the mouse works through the stock rc
scripts. Accept-list reconnection (D11, D23) with the kernel fixes K8,
K9 and K19 ran on hardware on 2026-12-19, booted once from a copy of the
kernel (`/boot/kernel.fbsd-ble`, by `nextboot`): after K41's `hcsecd`
fix the mouse came back by itself after being switched off and on.
`bthidd` gives up on a link left unencrypted (D24).
On 2026-12-19 the machine rebooted onto the installed modules (D25)
through the stock boot path: `hcsecd` put the mouse on the accept list
and it reconnected about 1 s after a button press; the `nextboot` kernel
copy is gone.
`hcsecd` securing a link that opened while it was stopped (D26) worked
on hardware the same day: started 3 s after the mouse's unencrypted
link opened, it had the link encrypted and `bthidd` ready within 1 s.
Sleep works on hardware (2026-12-20): the mouse's own idle sleep (a
click reconnects it in about 1 s) and the laptop suspending to S3 and
resuming (`ubt0` re-attached, auto-connect re-armed, mouse back 10 s
after resume, nothing restarted).
D28's LE connection defaults (7.5-15 ms interval, 2 s supervision
timeout) ran on hardware after a reboot on 2026-12-20: the mouse
reconnected and the pointer feels good. The mouse's own parameter
request (8.75 ms, latency 32, 3 s timeout) arrived on reconnect and was
accepted, with no change in feel.

Manual pages for everything changed or added are up to date: `hcsecd.8`,
`hcsecd.conf.5`, `bthidd.8`, `bthidcontrol.8`,
`bluetooth.device.conf.5`, `ng_hci.4` and `ng_btsocket.4` (2026-12-19).

Not done when the project stopped:

- `bthidd.conf(5)`, which does not exist in FreeBSD either.
- Sending the work upstream: split into reviewable changes, post to
  reviews.freebsd.org, and coordinate with the Foundation's laptop project
  (PROVENANCE.md, K2).

## Later goals (not started)

- **Classic Secure Simple Pairing** in `hcsecd`: the IO Capability, User
  Confirmation, Passkey and Simple Pairing Complete events (K4). Coordinate
  with Li-Wen Hsu's pending "SSP mode" and link security work (K2) before
  starting.
- LE audio and other profiles are out of scope for now.
