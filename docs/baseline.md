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

- **ATT over LE, from user space.** `tools/attprobe ADDRESS` opens an L2CAP
  socket on the ATT fixed channel; the kernel makes the LE connection. MTU
  exchange and GATT discovery work without pairing. The mouse's database:

      0x0001-0x0007  0x1800 GAP
          0x0003  0x2a00 Device Name                  read write
          0x0005  0x2a01 Appearance                   read
          0x0007  0x2a04 Peripheral Preferred Conn.   read
      0x0008-0x000b  0x1801 GATT
          0x000a  0x2a05 Service Changed              indicate
      0x000c-0x0010  0x180a Device Information
          0x000e  0x2a29 Manufacturer Name String     read
          0x0010  0x2a50 PnP ID                       read
      0x0011-0x002d  0x1812 Human Interface Device
          0x0013  0x2a4e Protocol Mode                read write-no-rsp
          0x0015  0x2a4d Report                       read notify
          0x0019  0x2a4d Report                       read write notify
          0x001d  0x2a4d Report                       read notify
          0x0021  0x2a4d Report                       read notify
          0x0025  0x2a4d Report                       read write-no-rsp write
          0x0028  0x2a4b Report Map                   read
          0x002a  0x2a33 Boot Mouse Input Report      read write notify
          0x002d  0x2a4a HID Information              read
      0x002e-0x0033  0x180f Battery
          0x0030  0x2a19 Battery Level                read notify
          0x0033  0x2a4c HID Control Point            write-no-rsp

  (Value handles shown. The HID Control Point sits in the Battery
  service's handle range as the mouse reports it, not in the HID service.)

- **Reading values without pairing** (`attprobe -v`). Read: Device Name
  "KM BT5.0", Appearance 0x03C2, Peripheral Preferred Connection
  Parameters, Manufacturer Name "YiChip", PnP ID, Protocol Mode (1), the
  five Reports (all zero while idle), the Boot Mouse Input Report, and the
  whole **Report Map, 189 octets** (in `docs/mouse-report-map.txt`).
  Refused: **HID Information, with Insufficient Authentication (0x05)**;
  Battery Level was not read either (the tool does not yet show that
  error code). So the mouse enforces security on some HID values only,
  although HOGP requires it on all of them (K12).

## Bugs found

1. **`ng_hci_le_connection_complete_ep` has the wrong layout** (PROVENANCE.md,
   K5). `hccontrol le_connect -v` printed "Supervision timeout: 327680ms"
   and "Master clock accuracy: Unknown accuracy" for a connection asked
   for with a 32 s timeout.
2. **`hccontrol read_connection_list` calls an LE link "SCO"** (K6).
3. **A timed-out LE connection is never cancelled in the controller** (K8),
   and **a refused LE connection is not reported** (K9). Together: one
   attempt to an address the device has stopped using leaves the adapter
   refusing every later LE connection, each failing only after 60 s.
   `tools/lecancel ubt0hci` (sends HCI_LE_Create_Connection_Cancel)
   clears it.

## The test mouse changes address

`13:08:ac:00:00:8a`, then `…:8f`, `…:3b`, `…:02:02`, all "public", as it
slept and woke (K10). Look it up by name ("KM BT5.0") before each test.

## Not yet tested

- Notifications (moving the mouse with input reports subscribed): HOGP
  requires an encrypted link for them (K12), so this waits for pairing.
- Anything needing security: the mouse's HID reports are expected to need
  an encrypted link, so pairing (SMP) is the next blocker (ROADMAP.md, M2).

## Another advertising mode

Once, between pairing-mode sessions, the mouse advertised from
`0f:0f:0f:0f:0f:0f` ("public") with Flags 0x04, no service UUIDs, the
same name and appearance, and did not accept a connection. Its purpose
is not known; tests look for the name together with the HID service
UUID.

## Conclusion of M0

LE scanning, LE connections and ATT/GATT from user space work with the
stock kernel, apart from the connection bugs K8 and K9 (worked around
with `tools/lecancel`). The blocker for a working mouse is security:
HOGP requires bonding and an encrypted link (K12), and FreeBSD has no
SMP implementation. Next: M1 design, then M2 (SMP).
