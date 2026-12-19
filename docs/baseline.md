# M0 baseline: what works today

Tested 2026-12-19 on the development laptop: FreeBSD 15.1-RELEASE-p8,
Intel AX201 Bluetooth (`ubt0`, with the local `ng_ubt` patch), the stock
`hccontrol`. Facts about the protocol are cited from S1/S5b (PROVENANCE.md).

## Test device

A BLE mouse, advertising as **"KM BT5.0"**, address `13:08:ac:00:00:8a`
(public). Its advertising data, from `hccontrol le_scan -a -v`:

    02 01 05 | 03 03 12 18 | 03 19 c2 03 | 06 ff 06 00 03 00 80 | 09 09 "KM BT5.0"

| AD structure | Meaning (S5b, Assigned Numbers §2.3 and §2.6; §3.4 for 0x1812) |
|---|---|
| type 0x01, `05` | Flags (bit meanings are in the Core Specification Supplement, not yet downloaded) |
| type 0x03, `12 18` | Complete list of 16-bit service UUIDs: 0x1812, Human Interface Device Service |
| type 0x19, `c2 03` | Appearance 0x03C2: category 0x00F Human Interface Device, subcategory 0x02 **Mouse** |
| type 0xff | Manufacturer specific data (company 0x0006) |
| type 0x09 | Complete Local Name "KM BT5.0" |

So it is an LE-only HOGP mouse: the right first target.

## What works

- **LE events and scanning.** `hccontrol le_enable enable`, then
  `hccontrol le_scan -a -v` lists advertising devices with their data
  (27 reports from 14 devices in 10 s here). `le_scan` can stop by its
  command timeout with scanning still on; `hccontrol le_set_scan_enable
  disable` switches it off.
- **LE connection.** `hccontrol le_connect -a 13:08:ac:00:00:8a -t public -v`
  connects (Handle 2048, Role Master, interval 93.75 ms), and
  `hccontrol disconnect 2048` ends it (reason 0x16, terminated by local host).

## Bugs found

1. **`ng_hci_le_connection_complete_ep` has the wrong layout** (PROVENANCE.md,
   K5). `hccontrol le_connect -v` printed "Supervision timeout: 327680ms"
   and "Master clock accuracy: Unknown accuracy" for a connection asked
   for with a 32 s timeout.
2. **`hccontrol read_connection_list` calls an LE link "SCO"** (K6).

## Not yet tested

- Opening an L2CAP socket on the ATT fixed channel (CID 0x0004) to the
  mouse and running GATT discovery: needs a small test program.
- Anything needing security: the mouse's HID reports are expected to need
  an encrypted link, so pairing (SMP) is the next blocker (ROADMAP.md, M2).
