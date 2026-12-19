# fbsd-ble

Work towards Bluetooth Low Energy and modern pairing in FreeBSD's own
Bluetooth stack, written so it could be merged into the FreeBSD base system.

The first goal: Bluetooth LE mice and keyboards working on FreeBSD, through
the HID over GATT Profile (HOGP). Then the newer pairing method for classic
devices (Secure Simple Pairing).

## Ground rules

- **An upgrade, not a replacement.** The work extends FreeBSD's netgraph
  Bluetooth stack (`ng_hci`, `ng_l2cap`, `ng_btsocket`) and its programs
  (`hcsecd`, `bthidd`, `hccontrol`, …), and keeps what works today working:
  existing configuration files, sockets and commands stay compatible.
- **Mergeable into FreeBSD.** C, in FreeBSD's `style(9)`; BSD-2-Clause;
  only libraries already in the base system.
- **Clean provenance.** Only the Bluetooth specifications, the FreeBSD source,
  public-domain material and permissively licensed code (BSD, MIT, ISC,
  Apache 2.0) are used. No GPL code is read or referenced: not BlueZ, not
  Linux. Code without a licence is not used either. [PROVENANCE.md](PROVENANCE.md)
  records the source of every piece of knowledge and every decision, and
  what was excluded and why.

## Layout

| Path | What |
|---|---|
| `freebsd/` | FreeBSD's Bluetooth sources, laid out as in the FreeBSD tree, imported unchanged from `main` (PROVENANCE.md, S2) in the first commit. Changes are made here, so `git diff <import commit>` is the patch set for FreeBSD. |
| `PROVENANCE.md` | Sources, exclusions, and the log of what was learned and decided from which source. |
| `ROADMAP.md` | The plan, in milestones. |
| `docs/` | Notes and designs. |
| `refs/` | The specifications, downloaded by hand. Not committed: they are © Bluetooth SIG and may not be redistributed. |

## The specifications

bluetooth.com refuses automated downloads, so fetch these in a browser from
<https://www.bluetooth.com/specifications/specs/> and save them in `refs/`:

- **Core Specification 7.0** (the newest adopted version). The parts needed first: Vol 3
  Part A (L2CAP), Part C (GAP), Part F (ATT), Part G (GATT), Part H
  (Security Manager); Vol 4 Part E (HCI); Vol 6 (the LE controller).
- **HID over GATT Profile** (HOGP), **HID Service** (HIDS), **Battery
  Service** (BAS), **Device Information Service** (DIS), and the **Scan
  Parameters Profile** and **Service** (ScPP, ScPS).
- **Assigned Numbers** (UUIDs, appearance values, advertising data types).

The HID reports themselves are in the USB HID format, which FreeBSD's
`libusbhid` and `bthidd` already handle.

Record each document's version and date in PROVENANCE.md (S1, S5–S5c) when it
arrives.

## Building and testing

Nothing to build yet: the first milestones are reading and design. Changes
will be tested by copying the changed files over a FreeBSD source tree and
building the affected kernel modules and programs there (each Bluetooth
layer is its own module under `sys/modules/netgraph/bluetooth`).
