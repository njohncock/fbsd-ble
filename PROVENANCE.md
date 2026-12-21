# Provenance

Where every piece of knowledge and every decision in this project comes
from. The goal is code that could be merged into the FreeBSD base system,
so each source must be one whose use cannot stop that.

## Rules

- **Allowed sources:** the Bluetooth SIG's published specifications (read
  as references; their text is not copied), the FreeBSD source tree
  (BSD-licensed), public-domain material, and code under licences
  compatible with FreeBSD's base system: BSD, MIT, ISC, Apache 2.0 (see S3
  for its limits here).
- **Excluded sources:** anything under the GPL family (GPL, LGPL, AGPL);
  anything with no licence (all rights reserved, whoever wrote it); and
  anything whose licence is unclear. In particular, BlueZ and the Linux
  kernel's Bluetooth code are not opened, read or searched, and no web page
  quoting them is used. A source whose licence is not yet checked is not
  used. Excluded sources are listed below with the reason.
- **Status information is not code.** Project pages, issue trackers and
  mailing lists may be read to learn who is doing what (so work is not
  duplicated). They are listed as sources when they shape a decision.
- **Every fact traces to a source.** Protocol details (packet formats,
  opcodes, state machines, cryptographic functions) are taken from the
  specification and cited by volume, part and section. Knowledge from
  memory or experience is checked against an allowed source before it is
  relied on, and that source is cited.
- **Code is written, not copied,** unless it comes from the FreeBSD tree
  itself. If code from S3 or another permissive source were ever adapted
  rather than only consulted, the file says so and keeps its notices, and
  this log records it.

## Sources

| Id | Source | Version / where | Licence | Status |
|---|---|---|---|---|
| S1 | Bluetooth Core Specification | **v7.0, version date 2026-11-02** (Core Specification Working Group), 3810 pages. `refs/Core_v7.0.pdf`, SHA-256 `23757eead2262efd99e2a85786e25a60cfa1350db23c448314655258adf80343`. Downloaded by the user from bluetooth.com/specifications on 2026-12-19; not committed. Cited as "Core v7.0, Vol N, Part X, §n". | © Bluetooth SIG; free to read and implement, not to redistribute | In use |
| S2 | FreeBSD source tree, `main` | commit `0f194ebbc0396b2eb838eeb36275a8ed40bd1529` (2026-12-18), from `https://git.freebsd.org/src.git`, sparse clone of the Bluetooth paths; imported under `freebsd/` | BSD-2-Clause (SPDX lines checked on import: 155 BSD-2-Clause, no other licence, no GPL text) | In use |
| S2h | FreeBSD source on the development machine | `/usr/src` (`stable/15` at `06c2e9b7685b`): used for `git log`, and for reading build files outside the Bluetooth paths (e.g. which base programs link libcrypto). Its files are not imported, because that tree carries a local, unpublished patch to `ng_ubt_intel.c` | BSD-2-Clause | In use (history and reading only) |
| S3 | Apache NimBLE (`apache/mynewt-nimble`) | commit `aadc1b104ab97fce8cd12dfb9baa2f9553e8ebaa` (`HEAD` on 2026-12-19). One file read: `nimble/host/src/ble_sm_sc.c`, SHA-256 `50b53e8e91be40ec84f75b37c9b8fd4924e55beb64c86e5a25f34bf006ceb8a7`, licence header checked first (Apache License 2.0, ASF). Only the passkey-bit selection was looked at (K25); no code copied. | Apache 2.0, with some files under other licences: each file's licence is checked before it is read | Used for one fact (K25) |
| S4 | FreeBSD `style(9)` manual page | FreeBSD 15.1 (`man 9 style`) | BSD-2-Clause | In use, for code style |
| S5 | HID over GATT Profile (HOGP) | **v1.2, version date 2026-04-21** (HID Working Group), 64 pages. `refs/HOGP_v1.2.pdf`, SHA-256 `dd35da33c68ab7a002dd4af5d136511e2721931852ec24fcf351f150f13bfce3`. Downloaded 2026-12-19. | © Bluetooth SIG, as S1 | In use |
| S5a | HID Service (HIDS) | **v1.1, version date 2026-04-21** (HID Working Group), 33 pages. `refs/HIDS_v1.1.pdf`, SHA-256 `6aedf9a034670c5ea69e151290732122bdf88f6f78eec92605062197cf1a9982`. Downloaded 2026-12-19. | © Bluetooth SIG, as S1 | In use |
| S5b | Assigned Numbers | **version date 2026-12-09**, 448 pages (UUIDs, AD types, appearance values, company IDs). `refs/Assigned_Numbers.pdf`, SHA-256 `3da270cedd8ba5158fdc96fe6f48bd7f5f158a37a1adb3a7ed367e5a8d4d7a9e`. Downloaded 2026-12-19. | © Bluetooth SIG, as S1 | In use |
| S5c | Core Specification Supplement 16; Battery Service 1.1; Device Information Service 1.2; Scan Parameters Profile 1.0 and Service 1.0 | from bluetooth.com/specifications (by hand into `refs/`) | © Bluetooth SIG, as S1 | To download (not needed until M4) |
| S6 | FreeBSD Foundation Laptop Support and Usability project | `github.com/FreeBSDFoundation/proj-laptop`: README, monthly updates 2026-04 to 2026-07, issues #44 and #113; the Foundation blog post "FreeBSD Closes the Laptop Gap: Year One Project Update" (2025-12-18); the 2024 Q4 status report. Read 2026-12-19. | Project status pages (no code used) | Read |
| S7 | FreeBSD commit lists for the Bluetooth paths on `main` | `cgit.freebsd.org/src/log/` for `sys/netgraph/bluetooth`, `usr.sbin/bluetooth`, `lib/libbluetooth`, and bug 265066's commit mails (`4ae0fa8a2f8b`). Read 2026-12-19. | Status information | Read |
| S8 | "martinfilla/bluetooth", FreeBSD Wiki | `wiki.freebsd.org/martinfilla/bluetooth`, last edited 2026-08-13 by martinfilla; saved by the user from a browser (the wiki blocks automated access) and read 2026-12-19. An orientation guide to the stack: users' setup, the node topology, source layout and naming, and "Where Help Is Needed". No code. | Wiki text, no licence stated (the "GPL licensed" footer is the MoinMoin wiki software's, not the page's). Used for orientation only; every claim taken from it is checked against S2. | Read |
| S9 | OpenSSL 3.5 manual pages | The base system's copies, `/usr/share/openssl/man` (OpenSSL 3.5.9): `EVP_EncryptInit(3)`, `EVP_MAC(3)`, `EVP_MAC-CMAC(7)`, `EVP_PKEY-EC(7)`, `EVP_PKEY_fromdata(3)`, `EVP_PKEY_public_check(3)`, `EVP_PKEY_derive(3)`, `EVP_PKEY_Q_keygen(3)`, `EVP_PKEY_get_octet_string_param(3)`. Read 2026-12-19, for the libcrypto calls in `btsm_crypto.c`. | Apache 2.0 (OpenSSL); documentation of the interface, no code copied | In use |

### Excluded

| Id | Source | Why |
|---|---|---|
| X1 | BlueZ; the Linux kernel's Bluetooth code | GPL. Never opened. |
| X2 | `github.com/takawata/FreeBSD-BLE` and its fork `rhaberkorn/FreeBSD-BLE` | Userland LE tools (`lesecd`, `lepair`, `lehid` with a working HOGP mouse) by Takanori Watanabe, who wrote FreeBSD's in-tree LE support. Neither repository has a licence (checked 2026-12-19: no licence on GitHub, no `LICENSE` or `COPYING` file), so the code is all rights reserved and could not go into FreeBSD. Its code has not been read. Only the landing pages were seen: the folder names above and the README's first paragraph. **Could become usable** if the author adds a BSD licence: asking him is the user's decision. |

## Log

Newest last. Each entry: what was learned or decided, and its sources.

### K1. What FreeBSD's stack already does for Low Energy (2026-12-19)

From reading S2 (paths relative to `freebsd/`):

- HCI: LE command opcodes 0x0001–0x001f and 0x0023/0x0024 are defined
  (`sys/netgraph/bluetooth/include/ng_hci.h`), including LE Start
  Encryption (0x0019) and the Long Term Key Request reply and negative
  reply (0x001a, 0x001b). The LE meta event (0x3e) is parsed for
  connection complete, advertising report and connection update
  (`hci/ng_hci_evnt.c`); Long Term Key Request and Read Remote Features
  Complete are marked "TBD" there and dropped by the HCI node.
- Connections: LE links use link types 0x02/0x03 (public, random address;
  `ng_hci.h`). `hccontrol le_connect` makes one
  (`usr.sbin/bluetooth/hccontrol/le.c`).
- L2CAP: the fixed channels for ATT (CID 0x0004) and SMP (CID 0x0006) are
  carried (`include/ng_l2cap.h`, `l2cap/ng_l2cap_*.c`), reached from user
  space through L2CAP sockets with `l2cap_bdaddr_type` set to an LE type
  and `l2cap_cid` set to the fixed channel (`socket/ng_btsocket_l2cap.c`).
  A socket option blocks until the link is encrypted (S2h: commit
  `3a601a238175`, 2015-10-27, "Bluetooth LE Security Management channel
  support").
- Classic Secure Simple Pairing: the HCI messages are defined (S7: commit
  `4ae0fa8a2f8b`, 2025-01-27, "ng_hci: add support for Bluetooth Secure
  Simple Pairing", PR 265066), and the HCI node passes the IO Capability
  Request and Simple Pairing Complete events on (`hci/ng_hci_evnt.c`).
  Nothing in user space answers them: `hcsecd` handles only PIN Code and
  Link Key requests (`usr.sbin/bluetooth/hcsecd`).
- User space: `bthidd` handles classic HID. It parses HID report
  descriptors with the base system's `libusbhid` and makes keyboards and
  mice through `vkbd`/`sysmouse` or, with `-u`, through `uinput` and evdev
  (`usr.sbin/bluetooth/bthidd/hid.c`, `btuinput.c`).

History from S2h: the stack by Maksim Yevmenkin (2001–2004); Low Energy
work by Takanori Watanabe (2015–2020) and Hans Petter Selasky (2020).

### K2. Who else is working on FreeBSD Bluetooth (2026-12-19)

From S6 and S7:

- The Foundation's laptop project has one Bluetooth task (issue #113, under
  #44). It was paused in June 2026 because the stack is "unstable and
  unreliable" (christosmarg, 2026-07-09). Li-Wen Hsu (lwhsu, 2026-09-16)
  reports fixes in testing and not yet in review: a kernel paging
  parameter that fails about a third of first connections, `hccontrol` LE
  scan and "SSP mode" fixes, an rc script fix, and work on "the security
  side of link handling" and kernel panics, to follow disclosure. Fixed and
  committed: `bthidd` could not load its kernel modules (`b5fe1bc5c6e4`).
- Nothing in S6 or S7 covers GATT, SMP, HOGP or an SSP agent in user
  space. Recent `main` commits (S7) are fixes, device IDs and firmware
  loaders, plus `hccontrol` LE advertising data (`2c6feab25329`).

Consequence: the first goal (LE mice and keyboards) is not duplicated.
Changes near lwhsu's pending work (`hccontrol` SSP mode and LE scan, link
security, paging) should wait for it, or be coordinated with him.

### D1. Work as changes to FreeBSD's own files (2026-12-19)

Sources: the project's goal (an upgrade, backwards compatible, mergeable)
and S2. The FreeBSD Bluetooth sources are imported unchanged under
`freebsd/`, laid out as in the FreeBSD tree, from `main` (S2): patches for
FreeBSD are made against `main`. All work is commits on top, so
`git diff` against the import commit is the patch set for FreeBSD. When
`main` moves, the import is refreshed in its own commit.

### D2. Language, style, licence and libraries (2026-12-19)

Sources: S2, S4, and the project's goal. Code is C, in `style(9)`. New
files carry `SPDX-License-Identifier: BSD-2-Clause` and a copyright line
like the existing files. Only libraries in the base system are used.

### D3. The first goal goes through `bthidd` (2026-12-19)

Sources: K1, and the role of HOGP in S5 (to be confirmed against S5 in M1). LE mice and keyboards carry the same HID reports as classic
ones, so `bthidd`'s report handling and its `uinput` output can serve
both. The plan, in `ROADMAP.md`: answer LE security in user space (SMP and
the Long Term Key Request), add a GATT client, then teach `bthidd` HOGP.

### K3. User space sees every HCI event, the dropped ones too (2026-12-19)

From S2: `ng_hci_rcvdata()` in `sys/netgraph/bluetooth/hci/ng_hci_main.c`
calls `ng_hci_mtap()` (`hci/ng_hci_misc.c`) on every incoming packet before
processing it, and `ng_hci_mtap()` sends a copy to the raw hook, where raw
HCI sockets read it. So the LE Long Term Key Request event, which the HCI
node itself drops (K1), reaches a daemon on a raw HCI socket (subject to
that socket's filter), as PIN Code requests reach `hcsecd` today. Answering
it needs no kernel change.

### K4. Which classic SSP events the HCI node rejects (2026-12-19)

Pointed to by S8 ("Where Help Is Needed"), checked against S2:
`ng_hci_process_event()` in `sys/netgraph/bluetooth/hci/ng_hci_evnt.c`
passes IO Capability Request (0x31) and Simple Pairing Complete (0x36)
through, but User Confirmation Request (0x33, defined in
`include/ng_hci.h`) and the other SSP events reach `default:`, which frees
the event and returns `EINVAL`. The raw copy has already been sent
(K3), so a user-space daemon still sees them; the kernel only logs the
error. Listing them with the events that "do not need post processing" is
a small kernel change for the SSP goal, near lwhsu's pending "SSP mode"
work (K2).

S8 also describes the SSP work as "mostly a userland task": extend
`hcsecd`'s event filter (three events today), handle the SSP events, and
add `write_simple_pairing_mode` to `hccontrol`. This matches K1 and K3.

### K5. LE Connection Complete: FreeBSD's structure is one octet short (2026-12-19)

S1, Core v7.0, Vol 4, Part E, §7.7.65.1: after Connection_Interval
(2 octets) comes Peripheral_Latency, **2 octets**, then
Supervision_Timeout (2 octets, N × 10 ms, 0x000A–0x0C80) and
Central_Clock_Accuracy (1 octet). S2: `ng_hci_le_connection_complete_ep`
in `sys/netgraph/bluetooth/include/ng_hci.h` declares `latency` as
`u_int8_t`, so `supervision_timeout` and `master_clock_accuracy` are read
one octet early. Seen on hardware (docs/baseline.md): a connection made
with timeout 0x0C80 printed as 327680 ms, i.e. 0x8000 × 10, the high octet
of the latency followed by the low octet of the timeout. Only `hccontrol`
(`le.c`, `handle_le_connection_event()`) reads those fields; the kernel
does not. Fix: `u_int16_t latency`, and convert with `le16toh()` where
printed.

### K6. `hccontrol` knows only two link types (2026-12-19)

S2: `hci_read_connection_list()` in `usr.sbin/bluetooth/hccontrol/node.c`
prints `link_type == NG_HCI_LINK_ACL ? "ACL" : "SCO"`, and
`hci_link2str()` in `util.c` knows only SCO (0) and ACL (1). So LE links
(types 0x02 and 0x03, `NG_HCI_LINK_LE_PUBLIC`/`_RANDOM` in `ng_hci.h`)
show as "SCO".
Seen on hardware (docs/baseline.md).

### K7. The test mouse (2026-12-19)

From its advertising data, decoded with S5b (Assigned Numbers §2.3 AD
types, §2.6 Appearance Values: 0x03C2 Mouse, §3.4: 0x1812 Human
Interface Device Service): an LE-only HOGP mouse, "KM BT5.0",
`13:08:ac:00:00:8a`, public address. Details in docs/baseline.md.

### K8. An LE connection timeout is not cancelled in the controller (2026-12-19)

S2: `ng_hci_lp_le_con_req()` (`hci/ng_hci_ulpi.c`) sends
HCI_LE_Create_Connection and arms the connection timeout
(`net.bluetooth.hci.connection_timeout`, 60 s here).
`ng_hci_process_con_timeout()` then sends LP_ConnectCfm with an error and
frees the connection, but sends no HCI_LE_Create_Connection_Cancel. S1,
Core v7.0, Vol 4, Part E, §7.8.12–13: a Create Connection stays pending in
the controller until it completes or is cancelled, and while one is
pending another is refused with Command Disallowed (0x0C). Seen on
hardware (docs/baseline.md): after one timed-out attempt to an address
the device no longer used, every later LE connection failed until
`tools/lecancel` sent the cancel (status 0x00).

### K9. A refused LE Create Connection is not reported (2026-12-19)

S2: `process_le_status()` in `hci/ng_hci_cmds.c` lists
NG_HCI_OCF_LE_CREATE_CONNECTION among the commands that "do not need post
processing" and ignores the status. So when the controller refuses it
(Command Disallowed, K8), the caller waits for the 60 s connection
timeout instead of failing at once. Also seen: after the cancel, the
kernel's entry for the refused attempt stayed in `read_connection_list`
as W4_CONN_COMPLETE until its timeout.

### K10. The test mouse changes its "public" address (2026-12-19)

Observed (docs/baseline.md): the mouse advertised as `13:08:ac:00:00:8a`,
`…:8f`, `…:3b` and `…:02:02` within an hour, each time with Address
type "Public Device Address", when it slept and woke or was switched off
and on. Reconnection therefore cannot rely on the address alone; what
identifies a bonded LE device is to be designed from S1 (Vol 3, Part H,
identity address and IRK distribution) in M1.

### K11. ATT and GATT discovery work over LE without security (2026-12-19)

Tested with `tools/attprobe` (written from S1, Vol 3, Parts F and G, and
S5b): an L2CAP socket with `l2cap_cid` 0x0004 and `l2cap_bdaddr_type`
BDADDR_LE_PUBLIC connects through the kernel's own LE connection, the MTU
exchange answers (server Rx MTU 23), and Read By Group Type and Read By
Type list the mouse's whole GATT database without pairing: GAP, GATT,
Device Information, HID (Protocol Mode, five Reports, Report Map, Boot
Mouse Input Report, HID Information) and Battery. The database is in
docs/baseline.md. Reading the HID values themselves, and their security
requirements, is the next test.

### K12. HOGP requires bonding and encryption; the mouse enforces it partly (2026-12-19)

S5, HOGP v1.2, §8.1: "HID Service characteristics shall require an
encrypted link for reading, writing, and notification", and the HID Device
should send a Peripheral Security Request (S1, Vol 3, Part H, §2.4.6);
Device Information, Scan Parameters and Battery characteristics should
have the same security level. §8.2: the HID Host "shall perform the
Bonding procedure" (S1, Vol 3, Part C, §9.4.4), should encrypt as early as
possible after reconnection, and shall refresh the key only when the
device asks. Seen on hardware (docs/baseline.md): the test mouse lets an
unencrypted link read its Report Map and Reports, but refuses HID
Information with Insufficient Authentication (0x05). An implementation
must bond and encrypt regardless (D4).

### D4. Pair and encrypt before using a HID device (2026-12-19)

From K12. The HOGP host in `bthidd` bonds with a new device, encrypts the
link on every connection before enabling notifications, and does not
depend on a device's leniency (K12's mouse) to read without encryption.
This makes M2 (SMP and LTK handling) the first implementation milestone.

### K13. In LE, the Central starts encryption (2026-12-19)

S1, Vol 3, Part H, §2.4.4 and §2.4.4.2: the Central's host gives the Link
Layer the LTK (with EDIV and Rand from LE legacy pairing, zero for Secure
Connections) and the Central initiates the encrypted session; the
Peripheral's host is asked for the key. Vol 4, Part E, §7.8.24
(HCI_LE_Enable_Encryption) is the Central's command; §7.7.65.5 (LE Long
Term Key Request event) reaches the Peripheral's host. So for HID devices,
where the computer is Central, the host sends LE Enable Encryption and
never receives the LTK Request. D3's plan to "answer the Long Term Key
Request" is corrected by D5.

### K14. The kernel already holds an LE socket until the link is encrypted (2026-12-19)

S2, `sys/netgraph/bluetooth/socket/ng_btsocket_l2cap.c`: with the socket
option `SO_L2CAP_ENCRYPTED` (`include/ng_btsocket.h`) set, a connect on the
ATT or SMP channel that completes on an unencrypted link goes to
`NG_BTSOCKET_L2CAP_W4_ENC_CHANGE` with a timeout; the encryption-change
handler then marks it connected, or fails it with `EPERM` and disconnects
if encryption failed. HCI Encryption Change is passed up from `ng_hci`
(`hci/ng_hci_evnt.c`, `encryption_change()` → `ng_hci_lp_enc_change()`).
Nothing in user space starts LE encryption today.

### K15. The development adapter's LE security support (2026-12-19)

From `hccontrol read_local_supported_commands` and
`le_read_local_supported_features` on the AX201 (HCI and LMP 5.2, Intel):
HCI_LE_Encrypt, HCI_LE_Rand, HCI_LE_Enable_Encryption, the LTK Request
Reply and Negative Reply, HCI_LE_Read_Local_P-256_Public_Key,
HCI_LE_Generate_DHKey [v1], the resolving list commands and
HCI_LE_Set_Address_Resolution_Enable; LE features include LE Encryption,
LL Privacy, LE Data Packet Length Extension and Remote Public Key
Validation.

### K16. libcrypto is in the base system and used by base programs (2026-12-19)

S2h: `/usr/include/openssl` (OpenSSL 3.5.9, Apache 2.0) ships with the
base system, and `usr.sbin` programs including `ppp`, `ntpd`, `bhyve`,
`pkg`, `certctl` and `auditdistd` link it (`LIBADD` contains `crypto` in
their Makefiles).

### K17. HOGP routes reports by Report Reference (2026-12-19)

S5a, HIDS v1.1, §2.5.3.2: each Report characteristic has a Report
Reference descriptor (UUID 0x2908, S5b) holding the Report ID and Report
Type (input, output, feature), readable without authentication. S5, HOGP
v1.2, §4.8.1: a host passing reports to a USB HID class driver prepends
the Report ID to the received data, and removes it from data sent to the
device. S2: `bthidd`'s `hid_interrupt()` (`usr.sbin/bluetooth/bthidd/
hid.c`) takes a classic DATA packet `0xa1`, report ID, report.

### K18. hcsecd saves link keys only on exit and SIGHUP (2026-12-19)

S2, `usr.sbin/bluetooth/hcsecd/hcsecd.c`: `dump_keys_file()` is called at
the end of `main()` and in `sighup()`; a Link Key Notification only
updates the in-memory list.

### D5–D10. The M1 design (2026-12-19)

`docs/design.md`, from K1–K18 and the sources cited there:
**D5** `hcsecd` owns LE security (SMP, LE keys, starting encryption as
Central); **D6** `bthidd` speaks HOGP and feeds reports to the existing
`hid_interrupt()`; **D7** SMP cryptography from the base system's
libcrypto, LE pairing disabled in `WITHOUT_OPENSSL` builds; **D8** a
UNIX-domain socket on `hcsecd` for pairing requests and passkey display;
**D9** LE keys in `/var/db/hcsecd.le.keys`, written on change; **D10** a
minimal GATT client inside `bthidd` first. Status: draft, for review.

### K19. An LE connection the kernel did not request does not reach L2CAP (2026-12-19)

S2: `le_connection_complete()` in `hci/ng_hci_evnt.c` handles an LE
connection with no pending request ("most likely … LE_Create_Connection
command from the RAW hook") by sending LP_ConnectInd upward.
`ng_l2cap_lp_con_ind()` in `l2cap/ng_l2cap_llpi.c` creates the connection
and answers with LP_ConnectRsp whose `link_type` is hard-coded to
`NG_HCI_LINK_ACL`, not the LE type it was given. Seen on hardware in M0:
after `hccontrol le_connect`, `ng_l2cap` logged "unexpected ACL data
packet. Connection does not exist, con_handle=2048". Exactly how the
mismatch loses the connection is to be traced when fixing it.

### K20. The adapter can scan while initiating; the mouse has three channels (2026-12-19)

`hccontrol le_read_supported_states` on the AX201 returns 0x3ffffffffff:
all 42 bits of the supported-states table (S1, Vol 4, Part E, §7.8.27),
which includes the scanning states combined with the Initiating state.
Observed in M0: an LE scan found the mouse while an LE connection was
pending. Reported by the user: the test mouse has a switch for two
Bluetooth channels and a 2.4 GHz receiver.

### K21. The controller can reconnect bonded devices by itself (2026-12-19)

S1, Vol 6, Part B, §4.3.4: an initiator filter policy makes the Link
Layer "process connectable advertising PDUs from all devices in the
Filter Accept List". §4.7: the resolving list holds peer IRKs with their
Identity Address; "the Filter Accept List and filter policies set by the
Host are applied to the associated Identity Address once the Resolvable
Private Address has been resolved", which "allows the Host to configure
the Link Layer to act on a request without awakening the Host".

### D11, D12. Reconnection and address resolution (2026-12-19)

From K8, K15, K19, K20 and K21, in `docs/design.md` sections 5 and 8.
**D11**: the kernel's HCI node keeps a background LE connection pending on
the Filter Accept List, cancelling it around socket-requested connections
and re-arming it afterwards; `hcsecd` maintains the list; no reconnection
scan. **D12**: address resolution in the controller's resolving list,
loaded by `hcsecd`, with software resolution (ah) as the fallback.

### K22. How classic pairing works today, and what LE allows (2026-12-19)

S2: `hcsecd` answers PIN Code and Link Key requests from the `device`
entries in `hcsecd.conf` (`hcsecd/hcsecd.c`, `hcsecd.conf.5`), refuses
devices without one, and reloads on SIGHUP; `read_keys_file()` in
`hcsecd/parser.y` reads every line that starts with an address as a
classic link key. S1, Vol 3, Part H, Table 2.8 (§2.3.5.1): an initiator
with DisplayOnly IO capability gets Just Works with NoInputNoOutput,
DisplayOnly and DisplayYesNo responders, and "Passkey Entry: initiator
displays, responder inputs" with KeyboardOnly and KeyboardDisplay ones,
so it never needs input. §2.3.5.3 and §2.3.5.6.3: "A new passkey shall be
generated randomly for each pairing procedure." §3.5.5: Pairing Failed
reason 0x05, Pairing Not Supported. `/etc/syslog.conf` (stock FreeBSD 15)
sends `*.notice` to `/var/log/messages`, mode 0644.

### D8 (revised). LE pairing uses the existing hcsecd steps (2026-12-19)

At the user's request, LE pairing is an extension of the existing
process, not a new one: the same `device` entry in `hcsecd.conf`, the same
SIGHUP reload, pairing when something connects; no new program, socket or
command. `hcsecd` declares DisplayOnly, so it never needs an answer, and
logs the random passkey for keyboards with syslog. Replaces the first
draft's control socket and pairing client. LE keys stay in their own file
(D9) because of `read_keys_file()` (K22).

### K23. The SMP cryptographic functions and their sample data (2026-12-19)

S1, Vol 3, Part H, §2.2.1 to §2.2.11: e is AES-128 (FIPS-197) with the
most significant octet of key and data first; ah, c1 and s1 are built on
e; f4, f5, f6, g2, h6 and h7 on AES-CMAC (RFC 4493), with multi-octet
integers fed to AES-CMAC most significant octet first. The SMP PDUs
carry fields least significant octet first (§3.3, Figure 3.1, and the
PDU figures of §3.5, e.g. Figure 3.8 for the public key). Sample data:
the examples in §2.2.3 (c1) and §2.2.4 (s1); Appendix D.1 to D.12 (AES-CMAC,
f4, f5, f6, g2, h6, ah, h7, and the key conversions of §2.4.2.4 and
§2.4.2.5); and Vol 2, Part G, §7.1.2, two P-256 data sets. §2.3.5.6.1: a
received public key shall be checked to be on the P-256 curve, with both
coordinates in 0 to p − 1 (curve values in Vol 2, Part H, §7.6), and the
debug key pair is data set 1's key A. S9: libcrypto's
`EVP_PKEY_public_check(3)` does the full public key validation of
SP 800-56A rev. 3 for EC keys.

### D13. SMP cryptography in hcsecd/btsm_crypto.c, in wire byte order (2026-12-19)

The functions of K23 and P-256 key generation and DHKey computation are
in `usr.sbin/bluetooth/hcsecd/btsm_crypto.[ch]`, on libcrypto (D7). Every
value is passed in the order it has in SMP PDUs and HCI commands, least
significant octet first, so the protocol code copies fields in and out
without reversing them; the functions reverse internally. ATF tests in
`hcsecd/tests/btsm_crypto_test.c` check every sample data set of K23 and
that invalid public keys are refused: 13 test cases, all passing with
kyua on FreeBSD 15.1, WARNS 6, clean under valgrind. Not yet built into
`hcsecd` itself: that comes with the pairing code. Upstream will also need
a `usr/tests/usr.sbin/bluetooth/hcsecd` entry in
`etc/mtree/BSD.tests.dist` (S2h), which is outside the imported paths.

### K24. FreeBSD main and the 15.1 test machine differ little in the Bluetooth paths (2026-12-19)

`freebsd/` is `main` (16-CURRENT, S2); the test machine runs 15.1 (S2h,
`stable/15`). `diff -r` of the imported paths against `/usr/src`:
the LE paths this work relies on are the same in both, apart from
cleanups. `ng_hci_evnt.c`, `ng_l2cap_evnt.c`, `ng_l2cap_ulpi.c`,
`hcsecd` and `bthidd` are identical. `ng_btsocket_l2cap.c`,
`ng_btsocket_hci_raw.c` and `ng_l2cap_llpi.c` differ only by `m_pullup()`
simplifications, a log-message length fix and a typo. Differences with
effect: `main`'s `ng_hci_main.c` notifies devd on INITIALIZED and
POWERED_OFF; `main`'s `ng_hci.h` corrects the `NG_HCI_EVMSK_*` bits from
Synchronous Connection Complete upward (15.1 has them one bit low, e.g.
LE Meta as 0x1000000000000000), though nothing in the tree uses them;
`hccontrol le_set_advertising_data` gains `-b`; the `ng_ubt` drivers and
the firmware loaders differ (and `/usr/src` carries the local AX201
patch). So code written against `main` can be tested on 15.1 by
rebuilding only the changed userland programs and kernel modules.

### D15. The prefix `btsm`, not `smp` or `lesm` (2026-12-19)

At the user's suggestions. First: in FreeBSD, SMP means symmetric
multiprocessing (`options SMP`, `<sys/smp.h>`, `<machine/smp.h>`,
`smp_rendezvous()`), and the Bluetooth code only uses the Security
Manager's SMP with a prefix (`NG_L2CAP_SMP_CID`,
`NG_L2CAP_L2CA_IDTYPE_SMP`, S2). Second: the names should not tie the
code to LE, in case the work grows into a wider update of the stack.
S1 shows the Security Manager is not LE-only: it also runs over BR/EDR on
fixed channel 0x0007 (Vol 3, Part A, Table 2.1) for cross-transport key
derivation with h6 and h7 (Vol 3, Part H, §2.3.5.7, §2.4.2.4, §2.4.2.5).
Classic pairing's own functions (f1, g, f2, f3, h3, h4, h5; Vol 2, Part
H, §7.7) belong to the controller, so a host-side classic SSP in
`hcsecd` needs no cryptography of its own (K4). So the files and names
use `btsm` ("Bluetooth Security Manager"): `btsm.[ch]`,
`btsm_crypto.[ch]`, `btsm_*()`, `BTSM_*`. Comments still call the
protocol SMP, as the specification does.

### K25. Which passkey bit each Secure Connections round uses (2026-12-19)

S1, Vol 3, Part H, §2.3.5.6.3 and Figure 2.4 (and Vol 2, Part H, Figure
7.6 for classic SSP) write the passkey as "ra = ra1 | ra2 | … ra20" and
commit to one bit per round, but do not say whether round 1 uses the least
or the most significant bit. S3, `ble_sm_sc.c`, takes bit *i* in round
*i* counting from the least significant (`tk[byte] & (1 << bit)` with the
passkey stored least significant octet first). `btsm.c` does the same.
To confirm against a real keyboard in M4.

### D14. Encryption keys shorter than 16 octets are refused (2026-12-19)

S1, Vol 3, Part H, §2.3.4 lets each device set a minimum key size of 7 to
16 octets and fail with "Encryption Key Size" below it. In Secure
Connections the DHKey check covers only the IOcap octets of the Pairing
Request and Response (§2.2.8, §2.3.5.6.5), not the maximum key size, so
an attacker could shorten the key unnoticed. `hcsecd` therefore requires
16 octets (`BTSM_MIN_KEY_SIZE`). If a real device only offers less, this
is revisited.

### D16. The Security Manager engine, `hcsecd/btsm.c` (2026-12-19)

The Central's side of SMP as a state machine with no I/O of its own
(PDUs in, callbacks out), so it is tested offline. From S1, Vol 3, Part
H: Pairing Request DisplayOnly, no OOB, AuthReq Bonding + MITM + SC +
CT2, maximum key 16, initiator distributes nothing, responder EncKey +
IdKey (§3.5.1, §3.6.1). The MITM flag makes the IO capabilities choose
the method (Tables 2.6, 2.7), so keyboards get Passkey Entry and
everything else Just Works (Table 2.8); legacy Passkey Entry is recorded
as unauthenticated and only Secure Connections Passkey Entry as
authenticated, as Table 2.8 says. Peer public keys are validated, the
debug key is refused (§2.3.5.6.1), a new key pair is made for every
pairing (§2.3.6), the 30 s timer follows §3.4, keys come in the order of
§3.6.1, and key PDUs that arrive before the encryption event is seen are
held, then replayed. Tests in `hcsecd/tests/btsm_test.c`: a simulated
Peripheral, written from the responder's side of the same sections, runs
legacy and Secure Connections, Just Works and Passkey Entry, and 16 kinds
of failure; the simulated controller checks that both sides derived the
same STK or LTK. 22 cases, all passing, valgrind clean; two planted bugs
were caught. The simulation shares this reading of the specification,
so interoperability is shown only by a real device (M2's hardware test).

### K26. HCI and Security Manager facts used by `hcsecd/le.c` (2026-12-19)

From S1 (Core v7.0):

- Vol 4, Part E, §7.8.24, HCI_LE_Enable_Encryption: Connection_Handle,
  Random_Number (8 octets), Encrypted_Diversifier (2), Long_Term_Key
  (16); already in `ng_hci.h` as `ng_hci_le_start_encryption_cp`.
- §7.7.65.1, LE Connection Complete: Status, Connection_Handle, Role
  (0x00 Central), Peer_Address_Type, Peer_Address, …
- §7.7.8 Encryption Change: Status, Connection_Handle,
  Encryption_Enabled. §7.7.39 Encryption Key Refresh Complete: Status,
  Connection_Handle; event code 0x30, which `ng_hci.h` lacked and now
  defines (`NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL`). §7.7.15 Command Status:
  Status, Num_HCI_Command_Packets, Command_Opcode.
- Vol 1, Part F, §2.6: error 0x06 is PIN or Key Missing, which a
  controller reports when the peer has lost the key.
- Vol 3, Part H, §2.4.4.2 and Table 2.9: for a bonded device, when
  encryption with the stored key fails, "Notify the user of a security
  failure. Do not automatically initiate a pairing/bonding procedure."
- §2.4.6: the Central may answer a Security Request by encrypting,
  pairing or rejecting, and shall ignore it while its own Pairing Request
  is unanswered or encryption is starting.
- §2.3.6: after a failed pairing a waiting interval shall pass before
  pairing again with the same device; it grows exponentially with each
  failure, should have a maximum, and shall "exponentially decrease to a
  minimum when no new failed attempts are made during a certain time
  period".

### K27. The SMP fixed channel through an L2CAP socket (2026-12-19)

S2, FreeBSD main: `ng_btsocket_l2cap_connect()` in
`socket/ng_btsocket_l2cap.c` accepts a connect with an LE
`l2cap_bdaddr_type`, `l2cap_psm` 0 and `l2cap_cid` 4 (ATT) or 6 (SMP),
and refuses other channel numbers on LE. `ng_btsocket_l2cap_bind()`
does not check the address type, and only refuses a second bind with the
same non-zero PSM, so one SMP socket per connection can be bound. In
`l2cap/ng_l2cap_ulpi.c` a fixed-channel socket's local channel id is the
connection handle, and received SMP data is delivered with the
connection handle as its channel, so each socket gets its own link's
PDUs. `ng_hci_lp_le_con_req()` in `hci/ng_hci_ulpi.c` creates LE
connections with `own_address_type` 0, the public address.

### D17. LE pairing needs the device's own `hcsecd.conf` entry (2026-12-19)

Chosen by the user from three options. The default entry
(00:00:00:00:00:00) applies only to BR/EDR devices. For LE there is no
PIN, so an entry is the permission to pair (D8); letting the default
entry grant it would make every installation, whose shipped
`hcsecd.conf` contains a default entry, pair with any LE device the host
connects to, including connections made only to read a device; using
the default entry's PIN as an "allow anyone" switch would give the PIN a
second meaning. A device without its own entry is left alone and its
Security Request answered with Pairing Not Supported. Documented in
`hcsecd.8` and `hcsecd.conf.5`.

### D18. LE connections in `hcsecd`: `le.c` and `le_keys.c` (2026-12-19)

- Built only when OpenSSL is (`MK_OPENSSL`, `-DHCSECD_LE`); without it,
  `hcsecd` is the classic daemon, unchanged. Checked both ways.
- The raw HCI socket also takes LE Meta, Encryption Change, Key Refresh,
  Disconnection Complete and Command Status. On an LE Connection Complete
  with this host as Central, a non-blocking L2CAP socket opens on the SMP
  fixed channel, bound to the node's public address, because the
  kernel connects from it (K27). LE connections the kernel did not
  request do not reach L2CAP yet (K19), so pairing needs connections
  made through L2CAP sockets until that is fixed.
- With stored keys: HCI_LE_Enable_Encryption. If that fails, log, with
  advice for 0x06, and never pair again by ourselves (Table 2.9, K26).
  Without keys and with an entry (D17): pair. A Security Request is
  answered with the stored key, or by pairing; a request for MITM
  protection the stored key lacks does not start a new pairing, because
  `hcsecd` always asks for MITM itself and would get the same kind of
  key again.
- Waiting after failures (§2.3.6): 2 s, doubling to at most 256 s,
  halved for every 300 s without a failure. During the wait a Security
  Request gets Pairing Failed, Repeated Attempts. Kept in memory only.
- The main loop becomes `poll()` over the HCI socket and the SMP sockets,
  with the Security Manager's 30 s timers as its timeout. SIGHUP now only
  sets a flag and the reload runs in the main loop, since freeing the
  configuration and key lists inside the signal handler could race with
  the loop walking them.
- `/var/db/hcsecd.le.keys` (D9): text, one line per device, keys in wire
  order, written at once through a temporary file, `fsync` and `rename`,
  mode 0600; unknown fields ignored for later versions, invalid lines
  dropped. Lines are keyed by the address the device connected from and
  its type; recognising devices that change address (D12) is still to
  do, and is stated in `hcsecd.8`.
- Tests: `tests/le_keys_test.c`, 5 cases (round trip, forgetting
  devices without entries, invalid lines, no file, waiting interval);
  valgrind clean, two planted bugs caught. `le.c` itself talks to the
  kernel and is tested on the hardware (M2).

### K28. First LE pairing on hardware: the test mouse (2026-12-19)

Observed, with the `hcsecd` of D18 run by hand (`-d`, a copy of the
configuration with an entry for the mouse) in place of the stock one,
and `tools/attprobe -w 15 -v` making the connection:

- `hcsecd` saw the LE connection (handle 2048, Central), opened the SMP
  channel and paired at once: "LE legacy pairing, unauthenticated,
  16-octet key". So the mouse does not support Secure Connections, and
  its IO capabilities gave Just Works. It accepted a 16-octet key (D14).
- The mouse distributed only its encryption key (LTK, EDIV, Rand), no
  IRK and no identity address. The line in `/var/db/hcsecd.le.keys`
  has `size=16 auth=0 sc=0` and no `irk` or `id`.
- Before pairing, reading HID Information (0x2a4a, handle 0x002d) was
  refused with Insufficient Authentication (0x05). After pairing it read
  `01 01 00 03`, and the mouse sent 244 Handle Value Notifications
  (opcode 0x1b, 10 octets each) during the 15 s hold.
- SIGHUP reloaded the configuration from the main loop (D18).
- The mouse advertised from `13:08:ac:00:02:8f`, then within minutes
  from `13:08:ac:00:02:4c`, both "public". A connection attempt to the
  old address timed out and left a connection pending in the controller
  (K8); the next attempt was refused until `tools/lecancel` cancelled it.
  The kernel's stale entry expired by itself about 40 s later.
- Without an IRK or identity address, nothing in the specification lets
  the host recognise the mouse at a new address (D12 depends on the
  IRK). Whether the bonded mouse keeps one address is the next thing to
  observe.

A build mistake hid the LE code in the first run: `CFLAGS+=` given on
`make`'s command line replaces the Makefile's own `CFLAGS+=` lines, so
`hcsecd.c` was compiled without `-DHCSECD_LE`, and the earlier check of
the build without OpenSSL was invalid too. Pass extra flags in the
environment (`env CFLAGS=... make`), and check the objects with `nm`.
Both builds were redone that way and checked.

### K29. Reconnecting the bonded mouse with its stored key (2026-12-19)

Observed after K28, with the mouse woken by moving it, not in pairing
mode:

- It advertised from the same address as when it paired,
  `13:08:ac:00:02:4c`, with different data: Flags `04` (no
  discoverable mode bit; `05` in pairing mode), Appearance and the name,
  no service UUID list.
- A new `hcsecd` process restored its keys from
  `/var/db/hcsecd.le.keys`, saw the connection, sent
  HCI_LE_Enable_Encryption with the stored LTK, EDIV and Rand, and got
  "Link … encrypted with its stored key", with no pairing. HID
  Information was readable at once, and 508 notifications arrived in the
  10 s hold while the mouse moved.
- An attempt made while the mouse had gone back to sleep timed out and
  left a connection pending (K8); `tools/lecancel` cleared it.

So the bonded mouse kept its address over sleep and wake, which fits the
guess in `docs/design.md` (one stable address per channel once bonded, a
new one each time a channel enters pairing mode). One observation; a
channel switch is still to be tried.

### K30. The mouse's addresses across a channel switch (2026-12-19)

Observed after K29. Switched to its other Bluetooth channel, which has
no bond, the mouse advertised from `13:08:ac:00:04:81` with Flags `05`
and the full pairing data (service UUID 0x1812, Appearance, name).
Switched back to the bonded channel, it advertised again from
`13:08:ac:00:02:4c` with Flags `04`, and `hcsecd` encrypted the link with
the stored key at the first attempt, without pairing (443 notifications
in the 10 s hold).

So each channel has its own address, and a bonded channel keeps its
address across sleep, wake and channel switches; the addresses seen
while unbonded changed when a channel entered pairing mode (K10). For
this mouse, keys stored by connection address are enough, and the IRK
it does not give is not needed. Devices that do use resolvable private
addresses still need D12.

### K31. ATT and GATT facts used by `bthidd/gatt.c` (2026-12-19)

From S1, Core v7.0, Vol 3:

- Part F §3.3.1: multi-octet fields least significant octet first;
  opcode bit 6 is the Command Flag. §3.3.2: one outstanding request per
  bearer; notifications and commands have no flow control. §3.3.3: a
  transaction not completed in 30 s fails, and nothing more is sent on
  that bearer. §3.2.9: an attribute value is at most 512 octets.
- §3.4: a server answers a request it does not support with
  ATT_ERROR_RSP, Request Not Supported (0x06), handle 0x0000; ignores a
  command it does not support; answers a malformed request with Invalid
  PDU (0x04). A server must support Find Information and Read.
  §3.4.1.1 and Table 3.4: the error response format and codes; an
  unknown code means the request failed for an unknown reason.
- §3.4.2: Exchange MTU; ATT_MTU is the smaller of the two Rx MTUs, and
  stays the default 23 if either is below it. §3.4.3.1-2, §3.4.4.1-6,
  §3.4.4.9-10, §3.4.5.1-3, §3.4.7.1-3: the request and response formats
  used, the truncation of values in Read By Type (ATT_MTU-4, at most
  253) and Read By Group Type (ATT_MTU-6, at most 251) responses, Read
  Blob ending with a short part, Invalid Offset or Attribute Not Long; a
  notification or indication with an invalid handle is ignored, and an
  indication is confirmed even then.
- Part G §4.3.1: Exchange MTU only once per connection; Request Not
  Supported means the default MTU. §4.4.1, §4.6.1, §4.7.1: discovery of
  services, characteristics and descriptors, and when each ends
  (Attribute Not Found, End Group Handle 0xFFFF, or the end of the
  range). §3.3.1: the characteristic declaration's value (properties,
  value handle, 2- or 16-octet UUID). §3.3.3.3: Client Characteristic
  Configuration bits, notification 0x0001, indication 0x0002. §7 and
  Table 7.1: a client must support Service Changed; a server whose
  database never changes has no Service Changed characteristic.
- Part C §12 and Table 12.1: an LE Central's GATT server shall contain
  the GAP Service with Device Name (at most 248 octets, §12.1) and
  Appearance. Part B §2.5.1: the Bluetooth Base UUID
  00000000-0000-1000-8000-00805F9B34FB.

### D19. The GATT client, `bthidd/gatt.c` (2026-12-19)

As D10 planned, inside `bthidd`, and built like `hcsecd/btsm.c`: no I/O,
PDUs in and callbacks out, so it is tested offline. Procedures queue and
go one request at a time; a callback may start the next. It implements
Exchange MTU, discovery of primary services, characteristics and
descriptors, Read and Read Long, Write, Write Without Response,
notifications and indications (confirmed after the callback).
Responses are checked: wrong lengths, handles going backwards or outside
the requested range, and wrong opcodes end the procedure with a protocol
error, and the bearer stays usable. After the 30 s timeout or a send
error every queued procedure fails and nothing more is sent.

The same object serves the GAP Service our side must have (K31): handles
1-5, the service, Device Name and Appearance, read-only. It answers
Exchange MTU, Find Information, Find By Type Value, Read By Type, Read,
Read Blob and Read By Group Type; other requests get Request Not
Supported, and unsupported commands are ignored. Writes are not
supported because nothing in it is writable. There is no GATT Service:
its only mandatory content applies to databases that change.

Tests in `bthidd/tests/gatt_test.c`: a simulated device written from the
server's side of Part F, with a database shaped like the test mouse's
(K11), and direct requests to our GAP Service; 18 cases, all passing,
valgrind clean. They found a real bug: an internal "send the next
request" result of 1 was also ATT error 0x01 (Invalid Handle), so that
error made the client repeat its request forever. Fixed by giving the
internal result a value outside 0-255. Planted bugs in the
end-of-discovery and long-read conditions were caught.

### K32. `bthidd/gatt.c` against the test mouse, unencrypted (2026-12-19)

`tools/gattprobe -v`, linking `bthidd/gatt.c`, with the stock `hcsecd`
(the link not encrypted). Discovery found six services, the same
database as K11 in more detail:

- GAP 0x0001-0x0007 (Device Name, read and write; Appearance;
  Peripheral Preferred Connection Parameters); GATT 0x0008-0x000b
  (Service Changed, indicate, with its CCC descriptor); Device
  Information 0x000c-0x0010 (Manufacturer Name "YiChip", PnP ID).
- HID 0x0011-0x002d: Protocol Mode (0x0013, value 01, Report Protocol);
  four Report characteristics with CCC and Report Reference descriptors
  (0x0015, 0x0019, 0x001d, 0x0021; notify), one Report with only a
  Report Reference (0x0025; read and write, so not an input report);
  Report Map (0x0028), read whole as 189 octets in nine parts; Boot
  Mouse Input Report (0x002a) with a CCC; HID Information (0x002d),
  refused with Insufficient Authentication (0x05).
- Battery 0x002e-0x0033: Battery Level (0x0030, read and notify) and,
  unusually, HID Control Point (0x0033) inside the Battery service
  rather than the HID service. Reading Battery Level returned ATT error
  0x0a, Attribute Not Found, which is not a listed answer to a Read
  Request for a valid handle (Part F §3.4.4.3); the mouse does this
  without encryption, to be seen again with it.

No timeouts or protocol errors. The Report Map's top-level
collections carry report IDs 1 to 4 (`85 01` … `85 04`), which the
Report Reference descriptors are to map to the four input Reports (M4).

### K33. `bthidd/gatt.c` against the test mouse, encrypted (2026-12-19)

`tools/gattprobe -e -v -n 15`, with the `hcsecd` of D18 run in place of
the stock one:

- With `SO_L2CAP_ENCRYPTED` the connect completed only after `hcsecd`
  had encrypted the link with the stored key, as K14 read from the
  kernel source: the first use of that path on hardware.
- HID Information, refused before (K32), read `01 01 00 03`. HOGP
  defines its fields; reading them is for M4.
- Report Reference descriptors (Report ID, Report Type): 0x0015 →
  `02 01`, 0x0019 → `01 01`, 0x001d → `03 01`, 0x0021 → `04 01`,
  0x0025 → `02 02`. With Report Type 1 as Input and 2 as Output (to be
  checked against HOGP in M4): four input reports with IDs 1 to 4, and
  an output report with ID 2. The Report Map's collections with those
  IDs: ID 1 a mouse (buttons, X and Y, wheel, AC Pan), ID 2 a keyboard
  with LED output, ID 3 consumer control, ID 4 system control.
- Writing 0x0001 to the six CCC descriptors of characteristics that
  notify succeeded. The Boot Mouse Input Report's descriptor already
  read `01 00` before we wrote it.
- While the mouse moved, 752 notifications arrived in 15 s, all on
  0x0019, the Report with ID 1, the mouse report; none on the Boot Mouse
  Input Report, as expected with Protocol Mode 01 (Report Protocol).
- Battery Level still answered Attribute Not Found (K32).

### K34. HOGP and HIDS facts used by `bthidd/hogp.c` (2026-12-19)

From S5 (HOGP v1.2) and S5a (HIDS v1.1):

- HOGP §4, Table 4.1: a Report Host discovers the HID, Device
  Information and Battery services (§4.5.1-4.5.3) and their
  characteristics (§4.6), reads the Report Map's descriptors (§4.7),
  enables notifications on every Report whose Report Reference says
  Input (§4.8), reads HID Information, ignores Boot report
  notifications (§4.12, §4.14), and reads PnP ID on connection, which
  it may cache (§4.16). Protocol Mode is optional for it (§4.11).
  §4.6.1.1-2: it discovers each Report's CCC and Report Reference
  descriptors, and the Report Map's External Report References.
- HOGP §4.8.1, translation layer: the Report ID is put in front of data
  from the device before a USB HID class driver sees it, and removed
  from data going to the device.
- HOGP §4.5: a Report Host supporting an ATT_MTU larger than the
  default shall exchange the MTU before service discovery.
- HIDS Table 2.7: Report Reference is Report ID, then Report Type (1
  Input, 2 Output, 3 Feature; 0 prohibited); the ID is nonzero when a
  type has more than one Report. HIDS §2.5.1 and Table 2.5: Input
  Reports have a CCC descriptor, Output and Feature Reports none; Write
  Without Response to an Output Report is Data Output. HIDS §2.4.1.1:
  Protocol Mode 0 Boot, 1 Report, the default after every connection.
  HIDS Table 2.16: HID Information is bcdHID (2), bCountryCode (1),
  Flags (bit 0 RemoteWake, bit 1 NormallyConnectable).

### D20. HOGP in `bthidd/hogp.c`, on the GATT client (2026-12-19)

Built like `gatt.c`: no I/O, tested offline. `hogp_start()` runs the
Report Host's setup in phases (services; characteristics; descriptors;
reads; notifications), each starting its procedures together and
moving on when the last one ends. After it, a notification of an Input
Report becomes `0xa1`, Report ID (if not 0), data, and
`hogp_output()` takes `0xa2`, Report ID, data, which are the packets
`bthidd`'s classic code already reads and writes (D6). Choices:

- The default ATT_MTU is kept, so §4.5's exchange is not needed. The
  mouse's reports fit in 20 octets, and a larger MTU depends on the
  kernel's L2CAP buffers, not yet checked.
- Only the first HID Service is used; the number found is reported.
- A Report without a readable, valid Report Reference is left out
  rather than failing the setup; setup fails if no Input Report is
  left, or if enabling notifications fails.
- External Report References are read but not followed: reports
  described in other services (a Battery Level in the Report Map) are
  not routed.
- Service Changed indications are not enabled: discovery runs on every
  connection, so there is no cache for them to clear. Caching (D10) is
  left for M5.

Tests: `bthidd/tests/hogp_test.c`, 11 cases on a simulated device laid
out like the mouse (K32, K33), in `tests/simdev.c`, now shared with
`gatt_test.c`. 29 tests in all pass, valgrind clean. They found two
bugs before the first commit: characteristic discovery handed its
per-service record to a callback expecting the HOGP object (memory
corruption), and a procedure gatt.c completes before returning could
end a phase early; both fixed. A planted bug removing the Report ID was
caught.

### D21. LE sessions in `bthidd` (2026-12-19)

`bthidd.conf` takes `transport le;` and `address_type public|random;`
(design §7); an LE entry needs no PSMs but still a `hid_descriptor`, the
device's Report Map. An LE session's ATT channel, opened with
`SO_L2CAP_ENCRYPTED` (K14), stands in for the classic interrupt channel
(`s->intr`; `s->ctrl` stays -1), so `server.c`'s select loop and
`session_close()` handle it unchanged; `le_session.c` runs `gatt.c` and
`hogp.c` on it (D19, D20). Choices:

- An LE device is always connected from our side, whatever
  `reconnect_initiate` says: a Peripheral cannot connect to a Central.
  `client_rescan()` leaves a connect pending until it succeeds or the
  kernel's connection timeout ends it, so the mouse is reached when it
  next advertises. This stands in for D11's accept-list reconnection
  until M5; its cost is one LE Create Connection pending at most times,
  which blocks other LE connections from this host while it waits.
- When an LE connect fails, `bthidd` sends HCI_LE_Create_Connection_Cancel
  on every adapter (K8), as `tools/lecancel` does. It can cancel another
  program's pending LE connection; the kernel fix for K8 removes the need.
- Errors seen inside GATT callbacks only mark the session; it is closed
  after `gatt_input()` returns, since `gatt_free()` must not run from a
  callback.
- The GAP Device Name we serve is the host name; Appearance is 0x0000.

### K35. The test mouse working through `bthidd` (2026-12-19)

New `hcsecd` (D16) and new `bthidd` (D21) in the foreground, `bthidd -d -u
-t 5`, a test config holding only the mouse entry (Report Map from K33),
for 120 s while the user used the mouse:

- First run: connected and encrypted, then `session_run()` failed:
  `/dev/vkbdctl` missing. The mouse's Report Map declares a keyboard
  (Report ID 2, with LED output), consumer keys (3) and system keys (4)
  besides the mouse (1), and `bthidd` opens a `vkbd(4)` for any device
  with keyboard or consumer usages, as `bthidd(8)` CAVEATS says; a classic
  device with the same descriptor would fail the same way. The user's
  description: a basic two-button wheel mouse; the manufacturer string is
  "YiChip", which fits generic firmware with a combined descriptor.
- After `kldload vkbd` (with the user's go-ahead): the first connect timed
  out (60 s, mouse not advertising); `bthidd` logged "Cancelled a pending
  LE connection on ubt0hci", status 0x00, confirming K8 from inside
  `bthidd`. The next connect succeeded, `hcsecd` encrypted the link with
  the stored key, and `bthidd` logged "HID over GATT ready: 4 input, 1
  output reports, vendor 0x1235 product 0xaa22". Two evdev devices
  appeared (`event10`, `event11`: the mouse and the idle keyboard), and the
  user confirmed the pointer moved with the mouse.

### K36. Facts behind `bthidcontrol scan`/`query` and LE at boot (2026-12-19)

- S1, Core v7.0, Vol 4, Part E, §7.7.65.2: HCI_LE_Advertising_Report
  gives each parameter as an array over Num_Reports reports (all
  Event_Types, then all Address_Types, Addresses, Data_Lengths, the data
  of each in turn, all RSSIs). FreeBSD's `ng_hci_le_advreport`
  (`ng_hci.h`) lays out one report after another, which agrees only when
  Num_Reports is 1. Event types 0x00, 0x01 are connectable advertising,
  0x04 a scan response; address types 0 and 2 are public (identity), 1
  and 3 random (identity). Vol 3, Part C, §11: advertising data is a run
  of AD structures, Length then AD type and data, ending at a zero Length.
- S5b (Assigned Numbers) §2.3: AD types 0x02/0x03 lists of 16-bit
  service UUIDs, 0x08 Shortened and 0x09 Complete Local Name, 0x19
  Appearance. §2.6.3: Appearance category 0x00F is HID, 0x03C0-0x03FF,
  with 0x03C1 Keyboard, 0x03C2 Mouse, 0x03C3 Joystick, 0x03C4 Gamepad,
  0x03C5 Digitizer Tablet, 0x03C7 Digital Pen, 0x03C9 Touchpad, 0x03CA
  Presentation Remote. §3.4.2: the HID Service is 0x1812.
- S2: `ng_btsocket_hci_raw.c` lets unprivileged sockets send
  LE_Set_Scan_Parameters and LE_Set_Scan_Enable and receive LE events,
  so scanning needs no root; seen: `bthidcontrol scan` as a user listed
  the test mouse as "13:08:ac:00:02:4c public mouse KM BT5.0" (its
  advertising carries Appearance 0x03C2).
- S2: `hccontrol le_enable enable` sets the HCI event mask to
  NG_HCI_EVENT_MASK_DEFAULT plus the LE Meta event, and the LE event mask
  to all; nothing did this at boot, so LE (connections, LTK requests,
  advertising) needed it by hand after every boot or replug.
  `rc.d/bluetooth`, run by devd for each adapter, configures it with
  `hccontrol` and is the same in stable/15 and main.
- `rc.d/bthidd` loads `uinput` (when evdev is on), `kbdmux`, `vkbd` and
  `ng_btsocket` before starting, and passes `-u` when evdev is on: the
  `vkbd` failure of K35 came from starting `bthidd` by hand.

### D22. LE in `bthidcontrol`, and LE events at boot (2026-12-19)

Users should not need the development tools (`gattprobe`, `lecancel`,
`hccontrol le_*`), so LE goes into the commands they already use:

- `bthidcontrol query` handles both kinds of device: it scans 5 s for
  the address over LE; if seen, it connects to the ATT channel with
  `SO_L2CAP_ENCRYPTED` (so `hcsecd` pairs it), runs `hogp.c` with the
  Report Map read, and prints an LE entry (name from the advertising,
  IDs from PnP ID, `battery_power` from a Battery Service,
  `normally_connectable` from HID Information); otherwise it falls back
  to the classic SDP query unchanged. LE first because an LE device is
  recognised in under a second while advertising, whereas an SDP attempt
  to an LE-only device costs a page timeout; classic queries pay up to
  5 s more.
- A new `bthidcontrol scan` lists LE HID devices nearby (advertising the
  HID Service or a HID Appearance) with address, address type, kind and
  name, so users need not read raw `hccontrol le_scan` output.
- `rc.d/bluetooth` runs `hccontrol le_enable enable` for each adapter,
  under a new `bluetooth.device.conf` knob `le_enable`, default YES; a
  refusal only warns, so adapters without LE still start. Imported
  unchanged first from main (0f194eb) via the GitHub mirror, with
  `bluetooth.device.conf.5`.
- Documented in `bthidcontrol(8)`, `bthidd(8)` (a Low Energy section and
  a four-step EXAMPLES walkthrough), `bluetooth.device.conf(5)`, the
  sample `bthidd.conf` and README.md.

### K37. `bthidcontrol query` against the test mouse (2026-12-19)

New `hcsecd` in the foreground (D16), then the new `bthidcontrol -a
13:08:ac:00:02:4c query` as the user: it found the mouse advertising
("KM BT5.0", public), connected, `hcsecd` encrypted the link with the
stored key, and the query printed an entry in about 3 s. The entry is
identical to the one written by hand for K35, every field and all 189
Report Map octets. The `rc.d/bluetooth` change (D22) is not yet tested:
running it resets the controller.

### K38. Installed on the test machine (2026-12-19)

`tools/local-install.sh` built `d2d0a8d` and installed it over pkgbase
FreeBSD-bluetooth 15.1 (stock files kept in `/var/db/fbsd-ble/stock`),
with the user's go-ahead. Config: the mouse's `hcsecd.conf` entry,
`/etc/bluetooth/bthidd.conf` from `bthidcontrol query` (K37),
`bthidd_enable=YES`. `service bluetooth restart ubt0` ran the new
`rc.d/bluetooth`: after the controller reset, LE advertising reports
arrived, so the script had switched LE events on (D22); page scan and the
local name were set up as before. Then `service hcsecd restart` and
`service bthidd start` (started with `-u`; it loaded `vkbd`); the
installed `bthidd` logged "HID over GATT ready" 18 s later, and the user
confirmed the mouse works.

### K39. A fresh pairing with the installed build (2026-12-19)

The mouse was forgotten (its `hcsecd.conf` and `bthidd.conf` entries and
LE key removed, `bthidd` stopped with no device left), then paired again
the documented way: an `hcsecd.conf` entry, `bthidcontrol query` for its
`bthidd.conf` entry, and `bthidd` restarted. In pairing mode the mouse used a new address,
13:08:ac:00:08:a6 (as K10). `hcsecd` logged "Paired with 'KM BT5.0'
(13:08:ac:00:08:a6): LE legacy pairing, unauthenticated, 16-octet key",
the first pairing since K28 made by the installed build, and `bthidd`
logged "HID over GATT ready" 2 s later; the user confirmed the mouse
works. Nothing of the old address was left in either file or the LE key
file.

### K40. The kernel's LE connection paths, read for D11 (2026-12-19)

S2, `sys/netgraph/bluetooth`, read before changing them:
- `ng_hci_lp_le_con_req()` always sends LE Create Connection with
  `filter_policy = 0` for the one address asked for: no program can ask
  for the Filter Accept List through a socket.
- `le_connection_complete()`, for a connection nobody requested, gave the
  descriptor a connection timeout, sent LP_ConnectInd, then changed its
  handle and opened it without removing the timeout; and it set no
  NOTIFY flag, so LP_ConnectCfm never went up. `ng_l2cap_lp_con_ind()`
  answered with LP_ConnectRsp of link type ACL, which `ng_hci_lp_con_rsp()`
  matches against nothing (the descriptor is LE, and already open). So
  the L2CAP connection never got a handle: K19's "Connection does not
  exist, con_handle=2048". The stray timeout later finds no descriptor
  with the old handle (an alert, no harm).
- `ng_hci_process_command_status()` passes no status to
  `process_le_status()`, which ignores a refused LE Create Connection:
  the request waits for its connection timeout (K9).
- The SET ioctls on raw HCI sockets send their node message without
  waiting (`ng_btsocket_hci_raw_send_ngmsg`); the GET ones wait for the
  answer (`..._send_sync_ngmsg`).
- HCI commands from the raw hook join the node's one command queue
  (`ng_hci_main.c`), behind the node's own.
- S1 Vol 4 Part E §7.8.12: Initiator_Filter_Policy 0x01 connects to any
  device on the Filter Accept List, the peer address being ignored;
  §7.8.13: after a successful LE Create Connection Cancel, an LE
  Connection Complete event with Unknown Connection Identifier (0x02)
  follows the Command Complete; Command Disallowed if none is pending;
  §7.8.16: the list cannot change while an LE Create Connection that uses
  it is pending (Command Disallowed).

### D23. LE auto-connect: how D11 is built (2026-12-19)

- **The node initiates one LE connection at a time.** `ng_hci` keeps
  `le_initiating`/`le_background`. A requested connection is created
  deferred (`NG_HCI_CON_LE_DEFERRED`) and sent by `ng_hci_le_initiate()`
  when nothing is pending; a pending background connection is cancelled
  first. Every LE Connection Complete event ends the pending initiation,
  as does a refused command (K9, which also fails the request at once).
  Two programs connecting at once used to get Command Disallowed; now
  the second waits its turn.
- **K8 in the kernel:** a requested LE connection that times out is
  cancelled (LE Create Connection Cancel) before its descriptor is freed.
  `bthidd`'s own cancel (D21) stays, for the stock kernel.
- **K19:** an LE connection nobody requested is announced
  (LP_ConnectInd) and confirmed (LP_ConnectCfm, which carries the handle)
  at once, with no timeout; `ng_l2cap` does not answer LP_ConnectInd for
  LE links. It stays up with no channels, like any incoming connection.
- **The setting is a node message**, `NGM_HCI_NODE_{GET,SET}_LE_AUTOCONNECT`
  (120, 121), with raw-socket ioctls beside role switch's. HCI_Reset and
  a lost driver clear it.
- **`hcsecd` owns the Filter Accept List:** bonded devices (an LE key
  with an LTK) that `hcsecd.conf` lists, checked at start, after a
  pairing or reload, and every 30 s (which also restores it after an
  adapter reset). To change it: auto-connect off, GET (so the node has
  cancelled first), clear and add, retrying Command Disallowed while the
  cancelled initiation winds down, then on. It switches auto-connect off
  when it stops, so nothing connects that it could not encrypt.
- **Background scan: 30 ms in every 60 ms** (0x0030/0x0060), our choice:
  a woken device is found within a few of its advertising intervals
  without scanning continuously. Connection parameters as the kernel's
  requested connections.
- **`bthidd`** leaves no connect pending while an adapter auto-connects:
  a raw HCI socket tells it when a configured LE device connects, and it
  then opens the session (the socket's connect finds the connection). Its
  rescan also opens one for a device already connected. On a kernel
  without the setting (the GET ioctl fails) both daemons behave as before.
- Upstreaming will need `ng_hci(4)` to list the two messages, and
  `ng_btsocket(4)` the ioctls; not imported here.
- **Review for use after free, overruns and endless waits** (same day,
  before any hardware run) found no use after free or overrun, and four
  waits, now fixed: an LE Connection Complete event that could not be
  read left the node believing an initiation pending, so every later LE
  request waited and timed out (the flags are now cleared first); more
  generally, a Command Disallowed answer to our cancel now ends an
  initiation the node still believed pending, unless an LE Create
  Connection is still queued; a background connection the controller
  fails (other than cancelled) or refuses switches auto-connect off
  instead of being retried at once, which could loop, and `hcsecd`'s
  periodic check switches it on again; `hcsecd` stops a list update at
  the first command the controller does not answer (2 s), instead of
  trying each entry, and times its checks by the monotonic clock.
- `ng_btsocket` cannot be unloaded (its `MOD_UNLOAD` answers EBUSY), so
  its new ioctls need a reboot to test; `ng_hci` and `ng_l2cap` can be
  swapped once the adapter's nodes are shut down.

### K42. A stuck LE link after `hcsecd` restarts, and HCI_Disconnect (2026-12-19)

- **Seen on the test machine, 22:04-22:07:** `hcsecd` was not running
  when the mouse's link opened, and was started a minute later. Nothing
  encrypted the link, so `bthidd`'s ATT socket stayed in
  `NG_BTSOCKET_L2CAP_W4_ENC_CHANGE`, whose only limit is the socket
  timeout, `net.bluetooth.l2cap.ertx_timeout` (300 s;
  `ng_btsocket_l2cap_process_timeout`). The mouse was dead for about
  three minutes, until it was switched off.
- **A lost link reads as a connect:** when the link dropped, the socket
  became writable with `SO_ERROR` 0 (`ng_btsocket_l2cap_process_l2ca_discon_ind`
  sets none), so `bthidd` started GATT and its first send failed with
  EPIPE. `getpeername(2)` answers ENOTCONN once `SS_ISCONNECTED` is clear
  (`kern_getpeername`), which tells the two apart.
- **HCI_Disconnect** (Core v7.0, Vol 4, Part E, 7.1.6): OGF 0x01,
  OCF 0x0006; Connection_Handle (2 octets), Reason (1 octet, one of 0x05,
  0x13-0x15, 0x1A, 0x29, 0x3B). The controller answers with Command
  Status, and Disconnection Complete follows.

### D24. `bthidd` gives up on a link that is not encrypted (2026-12-19)

- A session waiting for its ATT socket (W4INTR) whose device has an open
  LE link (the node's connection list) for 30 s is abandoned: the socket
  is closed and the link dropped with HCI_Disconnect, Reason 0x13 (Remote
  User Terminated Connection; 0x05, Authentication Failure, could make a
  device discard its bond). With auto-connect (D23) the device comes
  back on a new link, which `hcsecd` sees and encrypts. 30 s is our
  choice: encryption with a stored key takes about a second (K42).
- A device being paired (`new_device`) is left to the kernel's timeout,
  since pairing may wait for the user.
- A link lost before encryption (K42) is reported as such and the
  session closed, instead of starting GATT on a dead socket.
- The command goes on its own `bt_devopen` socket, not `bt_devenum`'s.
- `hcsecd` encrypting links that opened before it started would remove
  the cause; that is separate work.

### K41. `bt_devenum(3)`'s socket cannot send; `hcsecd` died of SIGPIPE (2026-12-19)

- **Seen on the first boot of the fbsd-ble kernel (22:00):** `hcsecd`
  died at start, killed by SIGPIPE, while bringing the Filter Accept
  List up to date (D23). `le_accept.c` sent HCI commands on the socket
  `bt_devenum(3)` passes to its callback.
- **Why:** `bt_devenum` moves one raw HCI socket from node to node with
  `bind(2)` and `connect(2)`. For a connected socket `soconnectat` first
  disconnects it (`uipc_socket.c`), and `ng_btsocket_hci_raw_disconnect`
  calls `soisdisconnected`, which marks it unable to send: a write then
  fails with EPIPE and raises SIGPIPE. The ioctls do not use the send
  path and still work. This is stock FreeBSD behaviour, so every
  `bt_devenum` callback that sends commands needs a socket of its own.
- **Fixed:** `sync_node` and `off_node` run on a socket from
  `bt_devopen(3)` for the node, and `hcsecd` ignores SIGPIPE, so a write
  to a dead socket is logged rather than fatal. `bthidd`'s `cancel_one`
  (D21) and `disconnect_one` (D24) already open their own.
- **On hardware:** installed 22:05; `hcsecd` started, logged "LE
  auto-connect on 'ubt0hci': 1 device(s)", and has run since. The
  mouse reconnected after being switched off and on (22:07), with
  bthidd leaving no connect pending, so by auto-connect (D23).

### D25. `local-install.sh` installs the kernel modules too (2026-12-19)

- `build` also builds `ng_hci`, `ng_l2cap` and `ng_btsocket` from this
  repository's `sys/netgraph/bluetooth`, against the rest of `/usr/src`
  (the running kernel's sources, which carry the local `ng_ubt` patch),
  through a tree of links in `obj/ktree` with only that directory
  swapped. `ng_ubt` and `ng_bluetooth` stay the system's.
- `install` puts them in `/boot/kernel` beside the programs, saving the
  stock files from the kernel package (`FreeBSD-kernel-generic`, or
  `KPKG`) in `/var/db/fbsd-ble/stock` by their package checksums, and
  runs `kldxref`. They take effect at the next boot: `ng_btsocket`
  cannot be unloaded (D23). `uninstall` puts them back the same way.
- Our choice over booting a copy of the kernel directory (`nextboot -k`,
  used for the first test): the modules then follow the system's kernel
  until a kernel package upgrade, which puts the stock ones back, as it
  does `ng_ubt`'s patch.
- The modules built this way were byte-identical to the ones booted for
  the K41 test.

### K43. The kernel never records an LE link's role (2026-12-19)

- `le_connection_complete()` in `ng_hci_evnt.c` copied the handle and
  set the encryption mode, but not `con->role`. A descriptor is
  allocated zeroed (`ng_hci_new_con`, `M_ZERO`), so
  `NGM_HCI_NODE_GET_CON_LIST` reported every LE link as master (Central).
- **Role** in HCI_LE_Connection_Complete (Core v7.0, Vol 4, Part E,
  §7.7.65.1): 1 octet, 0x00 "Connection is Central", 0x01 "Connection is
  Peripheral", after Status and Connection_Handle. These are the values
  of `NG_HCI_ROLE_MASTER` and `NG_HCI_ROLE_SLAVE`. Fixed: the node sets
  `con->role = ep->role`.
- `encryption_mode` is kept up to date for LE links too: set to none on
  Connection Complete and changed by `encryption_change()` (its only
  exclusion is SCO).

### D26. `hcsecd` secures LE links that opened without it (2026-12-19)

- The cause of K42: a link that opened while `hcsecd` was not running
  produced a Connection Complete that it never saw, so nothing encrypted
  it. Now, at start and after SIGHUP, `le_open_links()` reads each
  node's connection list (`SIOC_HCI_RAW_NODE_GET_CON_LIST`, on
  `bt_devenum`'s socket, where ioctls work: K41) and takes every open LE
  link on which we are Central and that it does not track yet. If the
  link is not encrypted and the device has an entry in `hcsecd.conf`, it
  is secured as a new connection is: encrypted with the stored key, or
  paired. After SIGHUP this also covers a link `hcsecd` was tracking but
  left alone because its device had no entry before the reload.
- The peer's address type comes from the link type
  (`NG_HCI_LINK_LE_RANDOM` or `_PUBLIC`), the local address from
  `bt_devenum`'s device info.
- A link found in the list whose Connection Complete event is still
  queued on the raw socket is marked `listed`; when the event arrives
  for the same handle and peer it is taken as the same connection, not
  a new one, so encryption is not started twice.
- On a kernel without K43 the role reads Central for every LE link. For
  a Peripheral link the controller would refuse LE_Enable_Encryption,
  which is only logged; this host does not advertise, so it has none.
- `bthidd`'s 30 s limit (D24) stays, for links `hcsecd` cannot secure.
- **On hardware, 22:39:** with `hcsecd` stopped, the mouse reconnected
  through `bthidd`'s pending connection, unencrypted (`NONE` in the
  connection list). `hcsecd` started 3 s later; within 1 s the link was
  encrypted (`P2P`) and `bthidd` logged "HID over GATT ready". The
  "Securing" line is LOG_INFO, which the default `syslog.conf` does not
  write to `/var/log/messages`.

### K44. Why an LE link closed was not recorded (2026-12-20)

- At 22:45:44 on 2026-12-19 the mouse's link closed about 6 minutes
  after D26's test, and the mouse came back about 30 s later, after
  clicks. The cause cannot be told: `hcsecd` logged the close at
  LOG_DEBUG, without the reason.
- **Disconnection Complete** (Core v7.0, Vol 4, Part E, §7.7.5): Status,
  Connection_Handle, Reason; the Reason is a controller error code
  (Vol 1, Part F, §1.3), e.g. 0x08 Connection Timeout, 0x13 Remote User
  Terminated Connection, 0x16 Connection Terminated by Local Host,
  0x22 LL Response Timeout, 0x3B Unacceptable Connection Parameters,
  0x3D Connection Terminated due to MIC Failure.
- `hcsecd` now logs the close of each LE link it tracks at LOG_NOTICE
  with the reason's name and code.
- Suspects, to be checked against the reasons seen: the kernel's LE
  Create Connection asks for a 32 s supervision timeout (0x0C80, the
  maximum, §7.8.12) and an 18.75 ms interval, outside HOGP v1.2
  Table 7.4; and `ng_l2cap_process_cmd_urq` answers a Connection
  Parameter Update Request with "accepted" without applying it.

### D27. Small fixes: `hccontrol` names LE links; `hcsecd`'s securing line (2026-12-20)

- `hccontrol read_connection_list` printed every link that was not ACL
  as "SCO", LE links included. It now uses `hci_link2str()`, which
  knows the LE link types (`NG_HCI_LINK_LE_PUBLIC`, `_RANDOM`) and
  prints "LE". `local-install.sh` now installs `hccontrol` too.
- `hcsecd`'s "Securing the LE link ... which opened before hcsecd could
  see it" (D26) is logged at LOG_NOTICE, like the close reasons (K44),
  so that the default `syslog.conf` writes it to `/var/log/messages`.
- **First reason seen (2026-12-20 00:29:17):** "Remote User Terminated
  Connection (0x13)", 16 minutes after the link opened at 00:13:14: the
  mouse ended the link itself; the link was not lost.
  The user confirms the mouse was idle: this is the mouse's own idle
  sleep. After a click at about 00:42:08 it was connected at 00:42:09
  and `bthidd` ready at 00:42:10: reconnection after idle sleep takes
  about a second. The 30 s wait at 22:46 on 2026-12-19 was not seen
  again and its reason was not logged.
- **Laptop suspend and resume, 00:49 (on dd2bd54):** the machine went
  into S3 at 00:49:03 with the mouse connected and resumed at 00:49:33.
  On resume the USB bus re-attached `ubt0`, and `bthidd` logged the
  interrupt channel closed (00:49:33); `hcsecd` logged no close reason,
  since the controller was gone, not disconnected. `hcsecd` re-armed
  auto-connect on the new `ubt0hci` at 00:49:42, and the mouse was
  connected and `bthidd` "HID over GATT ready" at 00:49:43, after one
  click. Nothing in the stack needed restarting. (The laptop's Wi-Fi did
  not come back from the same resume; that is `iwlwifi`, not this
  project.)

### K45. A Peripheral's parameter requests were never applied (2026-12-20)

- **L2CAP** (Core v7.0, Vol 3, Part A, §4.20, §4.21): a Peripheral asks
  for connection parameters with L2CAP_CONNECTION_PARAMETER_UPDATE_REQ
  (code 0x12: Interval_Min, Interval_Max, Latency, Timeout) only when
  one side does not support the Link Layer's Connection Parameters
  Request procedure. The Central's Host either accepts, answering
  result 0x0000 and passing the parameters to its controller with
  HCI_LE_Connection_Update, or rejects, result 0x0001. The fields mean
  what they mean in LL_CONNECTION_PARAM_REQ (Vol 6, Part B, §2.4.2.16).
- **Link Layer** (Vol 6, Part B, §5.1.7): a request to be indicated to
  the Host while the HCI_LE_Remote_Connection_Parameter_Request event
  is masked is rejected by the controller with Unsupported Remote
  Feature (0x1A). `hccontrol le_enable` sets the LE event mask to 0x1f
  (`NG_HCI_LE_EVENT_MASK_ALL`): bits 0-4, not bit 5, that event (Vol 4,
  Part E, §7.8.1). So a device that tries the Link Layer procedure is
  refused and falls back to L2CAP (§4.20).
- **Before:** `ng_l2cap_process_cmd_urq` answered every request with
  "accepted" and did nothing else ("We do not implement parameter
  negotiation for now"), so the device believed parameters that were
  never used; and `le_connection_update` ignores LE Connection Update
  Complete.
- **HCI_LE_Connection_Update** (Vol 4, Part E, §7.8.18): OCF 0x0013;
  Connection_Handle, Connection_Interval_Min/Max (0x0006-0x0C80,
  × 1.25 ms), Max_Latency (0x0000-0x01F3), Supervision_Timeout
  (0x000A-0x0C80, × 10 ms), Min/Max_CE_Length. The timeout in ms shall
  be larger than (1 + Max_Latency) × Subrate_Factor ×
  Connection_Interval_Max × 2. Answered by Command Status, which
  `process_le_status` already passes over.

### D28. Apply parameter requests; sensible defaults for new LE links (2026-12-20)

- `ng_l2cap_process_cmd_urq` checks the request against K45's ranges
  (subrate factor 1: we do not use subrating), and the link type. If it
  is valid, it sends the new `NGM_HCI_LP_LE_CON_UPDATE_REQ` to the HCI
  node and answers "accepted"; otherwise "rejected". It logs the request
  at the L2CAP node's INFO debug level.
- The HCI node (`ng_hci_lp_le_con_update_req`, modelled on
  `ng_hci_lp_qos_req`) sends HCI_LE_Connection_Update for an open LE
  link on which it is Central (the role from K43).
- New LE connections (`ng_hci_le_send_create`) ask for a 7.5-15 ms
  interval (0x0006-0x000C), no latency, HOGP v1.2 Table 7.4's Default
  mode, and a 2 s supervision timeout (0x00C8) instead of 18.75 ms
  (0x000F) and 32 s (0x0C80, the maximum). 2 s is our choice: well
  above Table 7.4's floor for Default mode ((1 + 0) × 4 × 15 ms × 2 =
  120 ms), short enough that a lost link frees the device to reconnect
  within seconds. A device wanting latency, to save power, asks for it.
- Not done: answering the Link Layer procedure (unmasking bit 5 and
  replying to the event), and recording LE Connection Update Complete.
- Built 2026-12-20; installed (3f11d9e) and live after a reboot at
  01:19. `hcsecd` re-armed auto-connect at 01:19:43; the mouse
  reconnected and `bthidd` logged "HID over GATT ready" at 01:20:54;
  `hccontrol read_connection_list` showed the LE link open, Central,
  encrypted. The user reports the pointer feels good.
- **The request path, 01:27:** with the L2CAP node at debug level 4
  (`l2control write_debug_level 4`; it also logs every ACL packet, so
  only briefly), the mouse was switched off and on. The link closed by
  supervision timeout at 01:27:42 (2 s, D28's default), the mouse was
  reconnected by auto-connect at 01:27:45 without a click, and at once
  sent L2CAP_CONNECTION_PARAMETER_UPDATE_REQ: interval 7-7 (8.75 ms),
  latency 32, timeout 300 (3 s). `ng_l2cap_process_cmd_urq` logged it
  "accepted"; `bthidd` was ready at 01:27:46. The link stayed open and
  the user reports the pointer feels the same. Whether the controller
  applied the parameters is not seen: LE Connection Update Complete is
  still not recorded.

### K46. The Intel AX201 never attaches as `ubt0` on FreeBSD 15.1 (2026-12-20)

Sources: S2 (`ng_ubt_intel.c`, `iwmbtfw/main.c`, `/etc/devd/iwmbtfw.conf`)
and the test laptop.

- **Symptom:** with the firmware package (`iwmbt-firmware`) installed,
  devd runs `iwmbtfw` for USB `8087:0026` and the firmware loads, but
  `ubt0` never appears: only `ugen0.5` in `dmesg`.
- **Cause:** `ng_ubt_intel.c` lists product 0x0026 under
  `UBT_INTEL_DEVICE_8260`, whose probe accepts the device only if Intel
  Read Version reports `fw_variant` 0x23 (8260/8265 operational
  firmware). The AX201 is a newer, TLV-format part like the 9260
  family: `iwmbtfw` already decides this at run time
  (`iwmbt_identify_device`: TLV `cnvi_bt` hw_variant ≥ 0x17 means the
  9260 path), finds hw_variant ≥ 0x17 and image type 0x03, and loads it
  correctly. The kernel probe has no such check, so it returns ENXIO.
- **Fix (in `freebsd/sys/netgraph/bluetooth/drivers/ubt/ng_ubt_intel.c`,
  8 lines):** in the 8260 case, if `fw_variant` is not 0x23, fall back
  to the 9260 test, `ubt_intel_get_img_type() == 0x03` (operational TLV
  firmware). Real 8260/8265 devices still match first; devices in
  bootloader mode are still refused, so `iwmbtfw` still runs.
- Made on the test laptop on 2026-12-11 and in daily use since;
  `main` at the import (S2) still has the bug. It belongs upstream as
  its own small patch, separate from the LE work.

### D29. `local-install.sh` without pkgbase; it installs `ng_ubt` too (2026-12-20)

- The install no longer asks pkg for the stock files' checksums, so it
  works on systems kept up to date with `freebsd-update` as well as on
  pkgbase. The first install saves whatever files are in place in
  `/var/db/fbsd-ble/stock`; every install records the checksum of each
  file it puts in place in `/var/db/fbsd-ble/installed.sha256`. A later
  install that finds a file differing from that record takes it as a
  system update's new stock file and saves it instead of the old.
- `build` checks that `/usr/src` exists and that its release (from
  `sys/conf/newvers.sh`) is the running kernel's, and refuses anything
  but FreeBSD 15.
- `ng_ubt` is built and installed with the other modules, for K46.
  `kmod.mk` finds `*_if.m` with a `find` that does not follow links, so
  `build` passes the list (`__MPATH`) from `/usr/src/sys` itself.
- Supersedes the pkg-based bookkeeping in D25.

### D30. Three fixes from a code review (2026-12-20)

- **`gatt.c`: Length field read before the PDU length was checked.**
  `got_services()` and `got_characteristics()` read the Read By Group
  Type / Read By Type Response's Length octet (Part F 3.4.4.10, 3.4.4.2)
  before checking that the PDU has one, so a 1-octet response made them
  read past the PDU. `got_descriptors()` already checked. Both now
  return a protocol error for a PDU shorter than 2 octets; the
  `bad_responses` test covers it (`opcode_only`).
- **`bthidd`: the LE connect cancel no longer runs on a kernel that
  cancels by itself.** `le_cancel_connect()` (M4) sends HCI_LE_Create_
  Connection_Cancel to every adapter after a failed LE connect, for
  kernels where a stuck initiation blocks all others (K8). fbsd-ble's
  `ng_hci` cancels it itself and keeps its own background initiation
  (D11), which a cancel from bthidd could end, as it could another
  program's pending connect. `cancel_one()` now skips a node that
  answers `SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT`: that ioctl and the K8
  cancel come with the same `ng_hci`. Stock kernels keep the old
  behaviour.
- **`hcsecd/le.c`: Random_Number copied without `offsetof`.** The field
  is a `u_int64_t` in a packed struct; `memcpy(&cp.random_number, …)` is
  enough, since clang's `-Waddress-of-packed-member` warns only when
  such an address becomes a typed pointer, not a `void *` (checked with
  the base system's clang). `<stddef.h>` is no longer needed.

### K47. A classic device still works with fbsd-ble installed (2026-12-20)

- The user's UE BOOM 2 speaker (classic BR/EDR, A2DP, paired with PIN
  0000 through `hcsecd`'s classic path) reconnected with its stored link
  key and played audio through `virtual_oss`, on the laptop running
  fbsd-ble since the 01:19 boot: `ng_hci`, `ng_l2cap` and `ng_btsocket`
  from 3f11d9e (the kernel code of 7196b9a; the only differences are
  line wrapping) and `hcsecd`/`bthidd` from 3f11d9e. `ng_ubt` was the
  laptop's own AX201 patch, the same change as K46.
- First classic device tried with fbsd-ble installed. Classic HID is
  still untested.

### D31. `local-install.sh status` works as a user again (2026-12-20)

- D29's `installed.sha256` was made by mktemp(1), mode 0600, so `status`
  run as a user could not read it, and awk's error stopped the script
  (`set -e`). The file holds only checksums: `install` now makes it
  mode 0644, and `status` skips it when it is unreadable.

### K48. An LE keyboard works: the Logitech K580 (2026-12-21)

- Installed build: 7196b9a for every daemon and module (`local-install.sh
  status`), unchanged since K47.
- `bthidcontrol scan` showed it with a random address. With an
  `hcsecd.conf` entry and `hcsecd` restarted, `bthidcontrol query` ran
  SMP: `hcsecd` logged a passkey, and typing it on the keyboard paired
  it with "LE legacy pairing, unauthenticated, 16-octet key". The
  keyboard chose legacy pairing. S1, Vol 3, Part H, Table 2.8: Passkey
  Entry in LE legacy pairing gives an Unauthenticated key, so the log is
  right. A first try, with the passkey not typed in time, ended in
  `hcsecd`'s 30 s timeout (§3.4); the second run, with a new passkey,
  paired.
- The Report Map: vendor 0x046d, product 0xb35a; a keyboard (report 1,
  with the five LED outputs), Consumer Control (3), System Control (4)
  and a vendor collection, page 0xff43 (17), which `bthidd` ignores.
  After it was added to `bthidd.conf` and `bthidd` restarted: "HID over
  GATT ready ... 4 input, 2 output reports". Typing and the Mute key
  work. Caps Lock changes the system's state (the laptop's own Caps Lock
  light follows it). The K580 has no Caps Lock light (the user, who
  owns it), so its LED output report could not be checked on it.
- Switched off, the link closed on the supervision timeout ("Connection
  Timeout (0x08)"); switched on again, LE auto-connect brought it back
  and the session was ready again 4 s after the close, without pairing
  again.
- Gap: `query` (`hid_le_query()`) finds a device only by scanning for
  its advertising. A connected device does not advertise, so after
  `hcsecd` has connected it (it adds a paired device to LE auto-connect
  at once), `query` reports it as not found over LE and fails on the
  SDP fallback, "Host is down (64)". Fixed in D32.

### D32. `bthidcontrol query` uses an open LE link (2026-12-21)

- K48's gap. `query` first asks each adapter for its connection list
  (`SIOC_HCI_RAW_NODE_GET_CON_LIST`, as `hccontrol read_connection_list`
  does; no root needed). An open LE link to the address gives the
  address type through its link type, `NG_HCI_LINK_LE_PUBLIC` or
  `NG_HCI_LINK_LE_RANDOM` (S2, `ng_hci_evnt.c` sets it from the
  connection event's Peer_Address_Type), and `query` opens its ATT
  socket on that link, as `bthidd` does for a link `hcsecd` connected.
  Only then does it scan, as before.
- S2, `ng_btsocket_l2cap.c`: data on the ATT channel goes to the first
  socket with that link's connection handle as its channel ID
  (`ng_btsocket_l2cap_pcb_by_cid()`), so a second ATT socket on a link
  would take answers meant for the first. `query` therefore refuses a
  connected device that `bthidd` has in its configuration file while
  `bthidd` runs (its pid file names a live process), and says to stop
  `bthidd` first.
- No advertising means no name: the entry then has the parser's
  "No Name", and `query` says to edit it. Reading the GAP Device Name
  characteristic would fill it in; not done.
- Tested on the K580 (K48): with `bthidd` running, `query` refused with
  the message above. With `bthidd` stopped and the keyboard still
  connected, it printed an entry identical to the one from pairing
  apart from the name.
- Installed on the test laptop on 2026-12-21. `local-install.sh status`
  shows e832fca, because the build ran before D32 was committed; the
  installed code is 300041d's. The installed `query` refuses the K580
  while `bthidd` uses it, as above.

### D33. `bthidd` re-reads its configuration on SIGHUP (2026-12-21)

- Before: `bthidd` stopped on SIGHUP, as on SIGTERM (S2, `bthidd.c`,
  `sighandler()`), so a device added to or removed from `bthidd.conf`
  meant a restart. A restart closes every session, and after it
  `client_rescan()` opens one device per rescan interval (10 s by
  default, `-t`): with two devices, the second one waited about 10 s.
  Seen on the test laptop when the K580 (K48) was paired: the mouse came
  back 10 s after the restart.
- Now SIGHUP sets a flag, and the main loop re-reads `bthidd.conf` and
  the known HIDs file between two `select()` calls, as `hcsecd` re-reads
  its file on SIGHUP (S2, `hcsecd.c`). The entries in use are set aside
  first and come back if the file cannot be opened or has an error.
  Sessions keep only their device's address and look the entry up each
  time (S2, `session.c`, `hid.c`, `kbd.c`, which assert that it is
  there), so a session whose entry was removed or changed (compared as
  `print_hid_device()` writes them) is closed before the old entries are
  freed; the others carry on. `client_rescan()`'s place in the list
  pointed into the old entries: it is reset, and every device is then
  looked at without waiting for the interval, so a new device that is
  already connected (as after pairing) opens at once. A session closed
  while connecting goes through `client_abandon()`, which also clears
  `connect_in_progress`; for an accepted classic session in W4CTRL or
  W4INTR that may let a second outbound connect start early, which the
  connect code already copes with.
- S2, `parser.y`: `read_config_file()` tested `yyparse() < 0`, but
  yyparse(3) reports an error with 1, so a file with an error counted as
  read, with the entries before it. That stays so for `read_config_file()`
  (start-up and `bthidcontrol` behave as before), which now logs the
  error; the re-read needs the whole file. The scanner is restarted
  (`yyrestart()`, `yylineno`) for each read, and an entry cut short by an
  error is freed.
- Unit tests (`tests/config_test.c`): added and removed entries, a
  changed entry, a file with an error (the entries before it are not
  kept), a missing file. All bthidd tests pass (33).
- README: the unit test command took `$PWD` after `cd`, so the tests were
  built with the system's kernel headers instead of `freebsd/sys`.
- On the test laptop (64e21d3 installed, then `bthidd` restarted once):
  a SIGHUP logged "Re-reading /etc/bluetooth/bthidd.conf", closed no
  session, and the mouse and keyboard carried on. Then the K580 was
  removed from `bthidd.conf` and `hcsecd.conf` (its link closed first),
  `bthidd` re-read the file, and the K580 was paired again and its new
  entry added: on that SIGHUP, the keyboard's session opened in the same
  second and was ready one second later, and the mouse's session stayed
  open throughout, all in the one `bthidd` process. The K580 took a new
  random address (e8:9d:2b:27:c5:01) on pairing again.

### D34. `rc.d/bthidd` and `rc.d/hcsecd` imported from S2 (2026-12-21)

- Imported unchanged from S2's commit `0f194ebbc039` (`git show` of
  `libexec/rc/rc.d/bthidd` and `libexec/rc/rc.d/hcsecd`, from a fresh
  shallow, blob-less clone of `https://git.freebsd.org/src.git` at that
  commit), so that D35 can give them a `reload` command. Like the other
  rc scripts in the tree, they carry no licence text of their own; they
  are part of FreeBSD under its BSD licence.
- S2's `rc.d/hcsecd` is the same as `stable/15`'s. S2's `rc.d/bthidd`
  calls `load_kld kbdmux` (and `vkbd`, `ng_btsocket`) without `-m`;
  `stable/15`'s passes `-m`. `load_kld()` in `stable/15`'s `rc.subr`
  uses the file name as the module name when `-m` is missing (S2h), so
  S2's script behaves the same on 15.1.

### D35. Cleanups toward base conventions (2026-12-21)

A review of the added code against FreeBSD base conventions; none of it
changes what the programs do on the wire.

- `reread_config_file()` sets the old entries aside with `LIST_SWAP()`
  from `<sys/queue.h>`, instead of moving them one by one.
- `same_hid_device()` compares the fields. `struct hid_device` keeps the
  descriptor bytes as read (`desc_data`, `desc_size`), so they can be
  compared without printing both entries to memory streams.
- `read_config_file()` fails when `yyparse()` reports an error (it
  returns a positive value; the stock test was `< 0`). Startup and
  reload now treat a broken file the same: bthidd does not start, or
  keeps its old configuration. The separate `parse_config_file()` is
  folded back in. New test `read_error_fails`.
- bthidd uses pidfile(3) (`pidfile_open()`, mode 0644, so that users can
  check it; `pidfile_write()`, `pidfile_remove()`), as current base
  daemons do, and refuses to start twice. bthidcontrol checks for a
  running bthidd with `pidfile_signal(path, 0, NULL)`, which needs the
  lock that only the new bthidd takes: against an older bthidd the
  check finds none. Both link libutil.
- `client_rescan_now()` sets a flag that the end of the device list
  clears, instead of counting the devices.
- `rc.d/bthidd` and `rc.d/hcsecd` (D34) get `extra_commands="reload"`;
  bthidd.8 says `service bthidd reload` instead of `pkill -HUP`, and
  hcsecd.8 documents its (stock) SIGHUP reload. `local-install.sh`
  installs both rc scripts.
- bthidcontrol prints its progress messages only with `-v`, and shorter
  errors in the style of the rest of the program; it times scans with
  `CLOCK_MONOTONIC` (`now()`, as in hcsecd), not `time(NULL)`.
- The man pages use `00:11:22:33:44:55` and "LE Mouse" in examples
  instead of the test mouse's address and name.
- Tests: hcsecd 40/40, bthidd 34/34 pass. The rebuilt bthidcontrol's
  `scan` prints nothing when it finds nothing, and with `-v` prints the
  two progress lines.

### D36. The passkey leaves syslog; tests stay out of syslog; self-contained comments (2026-12-21)

- **Passkey (revises D8's syslog choice, at the owner's request).**
  `hcsecd` no longer logs the passkey. It listens on
  `/var/run/hcsecd.pipe` (`HCSECD_PASSKEY_SOCKET`; a `PF_LOCAL` stream
  socket bound under `umask(077)`, so root only; at most 4 clients) and
  sends each passkey as `passkey <address> <6 digits>\n`, as devd(8)
  sends events on `/var/run/devd.pipe`. A client that connects while a
  pairing waits for its passkey gets it at once, which covers `hcsecd`
  starting a pairing (auto-connect) before `bthidcontrol` connects. The
  log says only that a passkey was sent, or warns that no client
  listens. `bthidcontrol query` polls the socket alongside its
  non-blocking encrypted connect and prints `Type 123456 and Enter on
  <address>` to standard error. hcsecd.8, bthidcontrol.8, bthidd.8,
  README.md and docs/design.md updated.
- **Tests and syslog.** The bthidd tests build `parser.y` with
  `-DBTHIDCONTROL=1`, the stock switch that makes it log to stderr (as
  `bthidcontrol` does). `le_keys_test.c` defines its own `syslog()`,
  writing to stderr, as it already stubs `get_key()`. Running both test
  suites added no line to `/var/log/messages`.
- **Comments.** Comments in the tree no longer cite PROVENANCE.md,
  design or finding numbers, or the test devices: each says what it
  meant, or cites the specification (one new citation, HOGP v1.2
  Section 8.1 for the encrypted link, checked in the PDF). The man
  page sample, `bthidd.conf.sample` and the GATT test fixtures use
  `00:11:22:33:44:55` and "LE Mouse". The copyright lines are unchanged
  (the owner's decision).
- Tests: hcsecd 40/40, bthidd 34/34. Not yet tested on hardware.
- Fix (2026-12-21, found on the test laptop): as a user, not root,
  `pidfile_signal()` returns `EPERM` from `kill()` for a running root
  bthidd, so the "in use by bthidd" check missed it and `query` went
  ahead. `bthidd_has()` now counts `EPERM` as running, as the D32 code
  did. With the new bthidd running, `query` of the K580 then printed
  "e8:9d:2b:27:c5:01 is in use by bthidd (/etc/bluetooth/bthidd.conf)"
  and exited 2. `service bthidd reload` on the laptop logged "Re-reading"
  and kept the mouse working; `/var/run/hcsecd.pipe` is `srwx------
  root wheel`.
- Hardware result (2026-12-21, 0ede20d installed): the K580 was unpaired
  and re-paired through a pairing tool that runs `bthidcontrol query`.
  hcsecd logged "Pairing with 'Logi K580 Keyboard' (e8:9d:2b:27:c5:02):
  passkey sent to 1 client(s)" at 19:00:45 and "Paired ... LE legacy
  pairing" at 19:00:53; the passkey was shown to the user and typed, and
  bthidd reported HID over GATT ready at 19:00:56 after a reload. No
  passkey reached `/var/log/messages` (the last ones there are from the
  earlier builds, before 18:32).

### K49. A second socket on a fixed channel takes the first one's traffic (2026-12-21)

Source: S2 (`ng_l2cap_ulpi.c`, `ng_l2cap_misc.c`,
`ng_btsocket_l2cap.c`), read, not tried on hardware.

- **Connect.** `ng_l2cap_l2ca_con_req` does not look for an existing
  ATT or SMP channel on the link: `ng_l2cap_new_chan` makes another
  channel with the same CID and puts it at the head of the node's
  channel list. Both sockets end up connected.
- **Incoming data.** `ng_l2cap_l2ca_receive` takes the first channel
  with that CID and connection handle (`ng_l2cap_chan_by_conhandle`),
  that is the newest, and passes the packet up with the handle as its
  channel ID. `ng_btsocket_l2cap_pcb_by_cid` then takes the first
  socket with that adapter, handle and type; sockets are also added at
  the head of their list (`ng_btsocket_l2cap_attach`), so the most
  recently created socket gets every packet and the other gets none.
  If that socket is not yet open (for example waiting for encryption),
  the packet is dropped; there is no fallback to the other.
- **Link loss.** Each channel's L2CA_DisconnectInd is matched the same
  way, so both reach the same socket, and the other is never told the
  link has gone.
- **Close.** The ATT and SMP disconnect path frees the first matching
  channel, not necessarily the closing socket's; the two are alike, so
  this does no harm.
- D32's check in `bthidcontrol query` already avoided the case between
  `bthidd` and `bthidcontrol`; nothing kept any other program out.
- ATT allows one outstanding request per bearer (Core v7.0, Vol 3,
  Part F, §3.3.2, as cited in `gatt.h`), so two clients on one bearer
  would collide in the protocol even if the kernel delivered to both:
  one owner per fixed channel is the rule to enforce, not a fan-out.

### D37. One socket per fixed channel and device (2026-12-21)

- `ng_btsocket_l2cap_connect` refuses, with `EADDRINUSE`, a connect to
  the ATT or SMP channel of a device while another socket is connecting
  or connected to the same channel of that device (any state but
  closed or disconnecting). New helper
  `ng_btsocket_l2cap_fixed_in_use`, called with the sockets list locked
  and before the socket's own lock, taking each other socket's lock in
  the receive path's order (sockets list, then socket).
- In the socket layer, not in `ng_l2cap`: `connect` returns its error
  at once, whereas an error from `ng_l2cap_l2ca_con_req` reaches the
  socket only if netgraph delivers the message without queueing it;
  queued, the socket would wait for its timeout. The socket layer is
  the only user of the node's `l2c` hook.
- Matched by device address, not connection handle, so two sockets
  connecting before the link exists are caught too. A socket
  disconnecting or closed does not count; closing a socket takes it off
  the list at once (`ng_btsocket_l2cap_detach`), so a program that
  closes and reconnects, as `bthidd` and `hcsecd` do, is not refused.
- `EADDRINUSE`: connect(2) lists it for an address already in use.
- ng_btsocket.4 documents fixed-channel connects and the rule;
  `bthidcontrol`'s comment on its D32 check updated (the check stays,
  for its clearer message).
- Not yet built or tested. To test: with `bthidd` holding the mouse,
  `tools/attprobe` to the mouse should fail at once with "Address
  already in use" and the pointer keep working; with `bthidd` stopped,
  attprobe should work as before; and the usual mouse and keyboard
  reconnect and suspend checks should show no change.
