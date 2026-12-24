# M1 design: LE pairing and HID over GATT

Status: **the design as built for the proof of concept**, written
2026-12-19 as a draft for review and never formally reviewed; later
decisions are in PROVENANCE.md, which is the full record. Every
protocol fact cites the specification (PROVENANCE.md: S1 = Core v7.0, S5 = HOGP v1.2, S5a = HIDS
v1.1, S5b = Assigned Numbers); facts about FreeBSD cite the source (S2) or
the provenance log (Kn). Decisions are numbered Dn and logged in
PROVENANCE.md.

## 1. Goal and scope

A Bluetooth LE mouse or keyboard pairs once and then works like a USB one:
on every reconnection, the link is encrypted and its reports reach the
console (vkbd/sysmouse) or evdev (uinput), through the same code that
handles classic Bluetooth HID devices today.

In scope: the host as LE **Central**, LE legacy pairing and LE Secure
Connections, Just Works and Passkey Entry, bonding and key storage, a
GATT client, HOGP in `bthidd`. Out of scope for now: the host as LE
Peripheral, Out of Band pairing, LE audio, classic Secure Simple Pairing
(a later goal; ROADMAP.md).

## 2. What already exists (M0)

- **The kernel carries LE.** LE connections, the ATT (0x0004) and SMP
  (0x0006) fixed channels as L2CAP sockets, and ATT traffic work from user
  space (K1, K11).
- **Every HCI event reaches a raw HCI socket** (K3), including LE events
  the HCI node itself ignores.
- **An L2CAP socket can wait for encryption.** With the socket option
  `SO_L2CAP_ENCRYPTED`, a connect on the ATT or SMP channel stays in
  `NG_BTSOCKET_L2CAP_W4_ENC_CHANGE` until the HCI Encryption Change event
  for the link, then completes, or fails with `EPERM` if encryption failed
  (S2: `ng_btsocket_l2cap.c`, the L2CA_Connect and encryption-change
  handlers) (K14). Nothing in user space encrypts LE links yet: that is the
  missing piece.
- **The adapter can do the cryptography** (K15): the Intel AX201 supports
  HCI_LE_Encrypt, HCI_LE_Rand, HCI_LE_Read_Local_P-256_Public_Key,
  HCI_LE_Generate_DHKey, HCI_LE_Enable_Encryption, the LTK request
  replies, and address resolution in the controller (LL Privacy).
- **`bthidd` already turns HID reports into input events.** `hid_interrupt()`
  (S2: `bthidd/hid.c`) takes a classic HID DATA packet (`0xa1`, report ID,
  report), parses it with the report descriptor through `libusbhid`, and
  feeds vkbd, sysmouse or uinput.

## 3. Who does what

```
                    ATT socket, SO_L2CAP_ENCRYPTED          raw HCI socket
   bthidd  ───────────────────────────────┐        ┌──────────────── hcsecd
   (HOGP: GATT client,                    │        │       (security: classic PIN and link
    reports → hid.c)                      ▼        ▼        keys as today; LE pairing (SMP),
                                     kernel: ng_hci / ng_l2cap   LE keys, starting encryption)
                                                   ▲
                                 SMP socket ───────┘
```

### D5. `hcsecd` owns LE security

`hcsecd` already owns pairing and link keys for classic Bluetooth, and
listens on a raw HCI socket (S2: `hcsecd/hcsecd.c`). It gains:

1. **Events.** Its HCI filter adds the LE Meta event (0x3E), Encryption
   Change [v1] (0x08) and Encryption Key Refresh Complete [v1] (0x30) (S1,
   Vol 4, Part E, §7.7.65, §7.7.8, §7.7.39). The three classic events and their
   handling stay as they are.
2. **On an LE connection where the host is Central** (LE Connection
   Complete, role Central; §7.7.65.1): if a bonded key exists for the
   peer, start encryption with HCI_LE_Enable_Encryption (LTK, EDIV, Rand;
   §7.8.24; S1, Vol 3, Part H, §2.4.4.2). The Central starts encryption;
   the LE Long Term Key Request event goes only to a Peripheral's host
   (Vol 3 Part H §2.4.4; Vol 4 Part E §7.7.65.5) (K13). If no key exists
   and the peer is configured for LE pairing, run SMP pairing (section 4).
3. **SMP.** One L2CAP socket on the SMP fixed channel per LE connection,
   opened by `hcsecd` when the connection appears. It also receives a
   device's Security Request (Vol 3 Part H §3.6.7, §2.4.6), which HOGP
   devices should send (S5 §8.1).
4. **Keys** in a new file (section 5), written when they change.

Why not a new daemon: two programs answering security events for the same
links would race, and the configuration of which devices may pair, and
how, already lives in `hcsecd.conf`. Why not the kernel: the existing
design puts security policy, keys and PIN handling in user space, and
SMP's timing (a 30 s transaction timer, Vol 3 Part H §3.4) suits a
daemon.

### D6. `bthidd` speaks HOGP

`bthidd` already owns HID devices. For an LE device it:

1. Opens an ATT socket to the device with `SO_L2CAP_ENCRYPTED` set. The
   kernel creates the connection; `hcsecd` encrypts or pairs it (D5); the
   connect completes once the link is encrypted (K14), as HOGP requires
   (S5 §8.2; D4).
2. Runs GATT discovery (section 6) once per device and caches the result:
   the HID Service's Report characteristics, each one's Report Reference
   descriptor (Report ID and Type; S5a §2.5.3.2, readable without
   authentication), the Report Map, and the Protocol Mode.
3. Enables notifications on each Input Report by writing 0x0001 to its
   Client Characteristic Configuration descriptor (UUID 0x2902; S1, Vol 3,
   Part G, §3.3.3.3, §4.12.3).
4. For each Handle Value Notification (Vol 3 Part F §3.4.7.1; Part G
   §4.10.1) on an Input Report, builds the classic DATA packet
   `0xa1, report ID, report` and calls the unchanged `hid_interrupt()`.
   This is the "translation layer" HOGP describes: the Report ID from the
   Report Reference descriptor "is prepended to data received by the
   Report Host … before being passed to a USB HID Class driver" (S5
   §4.8.1).
   Keyboard LED output reports go back with Write Without Response or Write
   to the Output Report characteristic.

So the descriptor parsing, key mapping, mouse handling, vkbd, sysmouse and
uinput code is shared by classic and LE devices.

## 4. Pairing

### D8. The same steps as classic pairing

Classic pairing today: a `device` entry in `/etc/bluetooth/hcsecd.conf`
gives the address and a PIN; `hcsecd` reloads it on SIGHUP; when
something connects (a daemon such as `bthidd`, or `hccontrol
create_connection`), the controller asks for the PIN and `hcsecd`
answers from that entry; the link key goes to `/var/db/hcsecd.keys`.
Requests from devices without an entry are refused (S2:
`hcsecd/hcsecd.c`, `hcsecd.conf.5`).

LE pairing follows the same steps, with no new program, socket or
command:

1. **The same entry.** An LE device gets an ordinary `device` entry with
   its address. The entry is the permission to pair, exactly as now; the
   kind of link tells `hcsecd` which protocol to use, so no new keyword
   is needed. `pin` is not used for LE (below).
2. **The same reload.** SIGHUP, as today.
3. **The same trigger: something connects.** When an LE link appears
   (bthidd opening its ATT socket, or `hccontrol le_connect`) or the
   device sends a Security Request (Vol 3 Part H §3.6.7), `hcsecd` looks
   up the entry. With an entry and no key, it pairs; with a key, it
   starts encryption (D5); with no entry, it refuses (Pairing Failed,
   reason 0x05 "Pairing Not Supported", §3.5.5), as it refuses PIN requests today.

### Method: the host never asks the user anything

Phase 1 exchanges IO capabilities and authentication requirements (Vol 3
Part H §2.1, §3.5.1), and Table 2.8 (§2.3.5.1) picks the method. `hcsecd`
declares itself **DisplayOnly** (§2.3.2): it can show a number, but needs
no answer. As initiator, Table 2.8 then gives:

- **Mice** (typically NoInputNoOutput), and devices with a display:
  **Just Works**, no user step at all.
- **Keyboards** (KeyboardOnly or KeyboardDisplay): **Passkey Entry**,
  "initiator displays, responder inputs": the user types the number on
  the keyboard, as they type a PIN on a classic keyboard today.

So no device ever needs a yes/no answer from the host (Numeric
Comparison never arises), and a daemon without a terminal can pair
everything. `hcsecd` requests bonding and sets the Secure Connections
flag: LE Secure Connections when the device supports it, LE legacy pairing
otherwise (§2.3.5.1, Tables 2.6 and 2.7); many current mice and keyboards
are LE legacy only.

**The passkey cannot come from the config file.** A classic keyboard's
PIN can be fixed in `hcsecd.conf`, but for LE the spec says the displaying
device "shall display a randomly generated passkey" and "a new passkey
shall be generated randomly for each pairing procedure" (§2.3.5.3,
§2.3.5.6.3). `hcsecd` generates it and sends it to the clients of a
root-only local socket, `/var/run/hcsecd.pipe`, as
`passkey aa:bb:cc:dd:ee:ff 042913`, the way devd(8) hands events to its
clients; a client that connects while a pairing waits is sent its
passkey at once. `bthidcontrol query` connects to it while it pairs and
prints `Type 042913 and Enter on aa:bb:cc:dd:ee:ff`. The passkey is not
logged: until the pairing ends it is a secret, and `/var/log/messages`
is readable by every user. (Revised by D36; the first version logged it
with syslog.) (A `pin` in an LE device's entry is ignored, with a
warning in the log.)

### D7. Cryptography from the base system's `libcrypto`

SMP needs AES-128 (function e; Vol 3 Part H §2.2.1), AES-CMAC (§2.2.5;
RFC 4493) and, for Secure Connections, P-256 ECDH. Two routes exist
without new dependencies:

| | libcrypto (OpenSSL 3.5 in base) | The controller (HCI_LE_Encrypt, HCI_LE_Generate_DHKey, …) |
|---|---|---|
| Works with | any adapter | adapters with the LE 4.2 commands (the AX201 has them, K15) |
| Code | direct calls (EVP AES-128-ECB, EVP_MAC CMAC, EVP_PKEY EC P-256) | asynchronous HCI round trips inside the event loop; CMAC built on LE_Encrypt by hand |
| Testing | offline, against the sample data in Vol 3 Part H Appendix D | needs the hardware |
| Build | needs `MK_OPENSSL`; base programs like `ppp`, `ntpd` and `bhyve` already link libcrypto (K16) | none |

**Decision: libcrypto**, with random numbers from `arc4random_buf(3)`.
Built without OpenSSL (`WITHOUT_OPENSSL`), `hcsecd` keeps all classic
behaviour and refuses LE pairing; already-bonded devices still work, since
starting encryption needs no cryptography in the host. The controller
route stays a possible later fallback.

## 5. Keys and device identity

### D9. LE keys beside the classic keys

`/var/db/hcsecd.le.keys`, mode 0600, one entry per bonded device:
identity address and type; the LTK, EDIV, Rand and key size it gave
(Vol 3 Part H §3.6.2, §3.6.3) or the Secure Connections LTK; whether the
key is authenticated (MITM) and Secure Connections; the device's IRK
(§3.6.4) if distributed. The classic `/var/db/hcsecd.keys` format does not
change. LE keys cannot simply be added to that file: an older `hcsecd`
reads any line starting with an address as a classic link key (S2:
`read_keys_file()` in `hcsecd/parser.y`), so it would load a wrong key for
that device, and drop the LE lines when it next saves. To the user both
files are one store, managed by `hcsecd`; forgetting a device (removing
its entry and keys) works the same for both.

`hcsecd` writes the file when a key is added or removed. Classic link
keys today are written only on exit and on SIGHUP (K18), so a crash or
power loss loses pairings made since; LE keys do not repeat that.

### Changing addresses

A device that uses resolvable private addresses distributes its IRK and
identity address (§3.6.4, §3.6.5); the host recognises it again with
the ah function (§2.2.2; Vol 3 Part C §10.8.2.3).

**D12. Resolve addresses in the controller, with software as the
fallback.** `hcsecd` loads each bonded device's identity address and IRK
into the controller's resolving list and enables address resolution
(Vol 4 Part E, the resolving list commands; the AX201 supports LL Privacy,
K15). The controller then resolves a returning device's private address
itself and applies the Filter Accept List to its identity address (Vol 6
Part B §4.7), which is what reconnection (D11) needs. Controllers without
LL Privacy fall back to resolving in software with ah, from advertising
reports, and connecting to the current address.

The test mouse changed an address it calls public while unbonded (K10).
It has a switch for two Bluetooth channels and a 2.4 GHz receiver (K20),
which suggests one stable address per channel once bonded, with a new one
each time a channel enters pairing mode. To confirm in M2: pair, then
sleep, wake and switch channels, and record the addresses.

## 6. The GATT client

### D10. A small GATT client inside `bthidd` first

Only the procedures HOGP's discovery needs (S5 §4.5, §4.6), as in
`tools/attprobe`:
MTU exchange (Vol 3 Part G §4.3.1), primary service discovery (§4.4.1),
characteristic discovery (§4.6.1), descriptor discovery (§4.7.1, ATT Find
Information, Part F §3.4.3.1), read and read long (§4.8.1, §4.8.3),
write descriptor (§4.12.3, ATT Write Request, §3.4.5.1), and
notifications (§4.10.1). If another program needs GATT later, the client
moves to a library (`lib/libbluetooth` or a new private library), behind
the same interface.

Discovery results are cached in `/var/db/bthidd.hids` beside the classic
devices' data, so reconnection skips discovery. A Service Changed
indication (UUID 0x2A05; Part G §7.1) clears the cache.

## 7. Configuration, compatibly

Existing files and keywords keep their meaning.

- **`hcsecd.conf`**: unchanged format. An LE device's entry is an
  ordinary `device` entry (D8); only `pin` has no meaning for it. If one
  address has both a classic and an LE identity, the one entry covers
  both.
- **`bthidd.conf`**: a `device` entry for an LE device says
  `transport le;` (and `address_type random;` if needed) instead of
  `control_psm`/`interrupt_psm`; its `hid_descriptor` comes from the
  Report Map. `bthidcontrol` gains a GATT query, the LE counterpart of its
  SDP `query`, which prints such an entry. So adding an LE mouse is the
  same two entries as adding a classic one today.

## 8. Reconnection

After bonding, a HOGP device reconnects by advertising: one that sets
NormallyConnectable in HID Information "shall be in the GAP Undirected
Connectable Mode whenever it is not connected to any HID Host" (S5
§3.1.7; Appendix A describes the connection behaviour). The host must be
ready to connect when it does.

**D11. Let the controller reconnect: a background connection on the
Filter Accept List, kept by the kernel.**

- The HCI node keeps one LE Create Connection pending with the initiator
  filter policy set to the Filter Accept List (Vol 4 Part E §7.8.12; Vol 6
  Part B §4.3.4) whenever the list is not empty. The controller then
  connects to whichever bonded device advertises first, with no scanning
  and no work in the host until it does.
- User space says which devices belong there: `hcsecd` adds a device when
  it bonds and removes it when it is forgotten (HCI LE Add/Remove Device
  To/From Filter Accept List, which `hccontrol` already sends as
  `le_add_device_to_white_list`). With D12, entries are identity
  addresses.
- The kernel owns the pending command because it alone sees every
  connection request: before an LE connection asked for by a socket it
  cancels the background one (HCI_LE_Create_Connection_Cancel), and it
  re-arms it after any LE connection completes or fails. Without that,
  the background connection would refuse every other LE connection with
  Command Disallowed (K8).
- A connection made this way arrives as one the kernel did not request,
  the case `le_connection_complete()` already handles by announcing it to
  L2CAP; that path needs the fix K19 first. `hcsecd` sees the LE
  Connection Complete and starts encryption (D5); `bthidd` sees it too and
  opens its ATT socket on the now-existing connection (D6).
- The kernel's part is switched on by a node setting (a netgraph control
  message, like the other `ng_hci` settings), off by default, so nothing
  changes for users who do not use LE devices.

No reconnection scan means no conflict with interactive scans: `hccontrol
le_scan` and other scans run while the background connection waits. The
AX201 reports every LE state combination as supported (K20), and a scan
worked during a pending connection in M0. Controllers that cannot scan
while initiating would need the kernel to pause the background connection
during a scan; that is left until such a controller is seen.

## 9. Open questions

1. The test mouse's address behaviour after bonding (K10, K20): deferred
   until the first pairing in M2.

Decided since the first draft: pairing through the existing `hcsecd`
steps (D8, revised), reconnection (D11) and address resolution (D12).

## 10. Kernel changes, each its own reviewable patch

- K5: `ng_hci_le_connection_complete_ep.latency` is 2 octets.
- K6: `hccontrol` names LE link types.
- K8: send HCI_LE_Create_Connection_Cancel when an LE connection times out.
- K9: fail an LE connection at once when the controller refuses the
  command.
- K19: accept an LE connection the kernel did not request (L2CAP answers
  with the right link type), needed by D11.
- D11: the background Filter Accept List connection, owned by `ng_hci`.

## 11. Milestones after this design

- **M2:** the SMP library code with Appendix D test vectors; LE legacy
  and Secure Connections pairing in `hcsecd` with Just Works; key file;
  starting encryption on reconnection; passkeys in syslog;
  kernel fixes K8 and K9. Test: pair the test mouse, reconnect encrypted,
  read HID Information.
- **M3:** the GATT client in `bthidd` with its cache.
- **M4:** HOGP report delivery into `hid.c`; Passkey Entry for keyboards.
- **M5:** automatic reconnection (D11, D12), manual pages, upstreaming.
