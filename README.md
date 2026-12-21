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

## Status

Experimental. Tested on one machine: FreeBSD 15.1 (amd64) on a laptop
with an Intel AX201 adapter, with one Bluetooth LE mouse, in daily use
since December 2026, including suspend and resume, and one LE keyboard
(passkey entry), working since 21 December 2026. See
[ROADMAP.md](ROADMAP.md) for what is done and what is next.

Installing replaces four Bluetooth programs and four kernel modules of
your system. Everything replaced is saved and can be put back, but try
it on a machine you can recover.

## What you need

- **FreeBSD 15.1 on amd64**, installed either way: the classic
  distribution sets (updated with `freebsd-update`) or packages
  (pkgbase, updated with `pkg upgrade`). Other 15.x releases may work;
  14.x and earlier will not.
- **A Bluetooth 4.0 or newer USB adapter** (Bluetooth LE support), and
  its firmware if it needs any (below).
- **The system sources in `/usr/src`, for the release you are running**
  (for example 15.1 sources on a 15.1 system): the kernel modules are
  built against them.
- **The compiler and headers.** The classic install has them;
  a pkgbase install may not (below).
- **git**, to fetch this repository, and **root** to install.

## Install, starting from a fresh FreeBSD 15.1

Commands marked `#` run as root (`su -`, or `doas`/`sudo` if set up).

1. **Bring the system up to date and reboot**, so the running kernel and
   the sources you fetch next are the same release:

   ```
   # freebsd-update fetch install     # classic install
   # pkg upgrade                      # pkgbase install
   # shutdown -r now
   ```

2. **Get the sources, compiler and git:**

   - *pkgbase install:*

     ```
     # pkg install FreeBSD-set-src FreeBSD-set-devel git
     ```

   - *classic install:* if "src" was ticked in the installer,
     `/usr/src` is there already and `freebsd-update` keeps it up to
     date. If not:

     ```
     # pkg install git
     # git clone --depth 1 -b releng/15.1 https://git.FreeBSD.org/src.git /usr/src
     ```

3. **Firmware for the adapter**, if it needs one. Intel adapters:
   `# pkg install iwmbt-firmware`. Realtek adapters:
   `# pkg install rtlbt-firmware`. devd loads it when the adapter
   appears.

4. **Build** (as a normal user is fine):

   ```
   $ git clone https://github.com/njohncock/fbsd-ble.git
   $ cd fbsd-ble
   $ sh tools/local-install.sh build
   ```

   This checks that `/usr/src` matches the running kernel, then builds
   `hcsecd`, `bthidd`, `bthidcontrol`, `hccontrol` and the kernel
   modules `ng_hci`, `ng_l2cap`, `ng_btsocket` and `ng_ubt` into
   `obj/`. Build logs are in `obj/*.log`.

5. **Install and reboot:**

   ```
   # sh tools/local-install.sh install
   # shutdown -r now
   ```

   The first install saves the files it replaces in
   `/var/db/fbsd-ble/stock`. The kernel modules take effect at the
   reboot.

6. **Check:** `sh tools/local-install.sh status` lists each file as
   fbsd-ble's or the system's, and `dmesg | grep ubt` should show the
   adapter as `ubt0`. The Bluetooth stack starts on its own when the
   adapter appears (`/etc/rc.d/bluetooth`, run by devd).

### After a system update

`freebsd-update` or `pkg upgrade` puts the stock Bluetooth files back
when it updates them, and LE devices stop working. Update `/usr/src` to
match (step 2), then run `build` and `install` again and reboot. The
install notices the files the update replaced and saves those as the
new stock copies.

### Uninstall

```
# sh tools/local-install.sh uninstall
# shutdown -r now
```

This puts back every saved file. Configuration is not touched: undo the
entries you added below by hand.

## Pairing an LE mouse or keyboard

As root, with the device in pairing mode:

1. Find its address: `bthidcontrol scan`.
2. Let `hcsecd` pair with it: add an entry to
   `/etc/bluetooth/hcsecd.conf`, using the address and name from the
   scan,

   ```
   device {
   	bdaddr	13:08:ac:00:02:4c;
   	name	"KM BT5.0";
   	key	nokey;
   	pin	nopin;
   }
   ```

   then `sysrc hcsecd_enable=YES` and `service hcsecd restart`.
3. Still in pairing mode, pair it and record it:
   `bthidcontrol -a 13:08:ac:00:02:4c query >> /etc/bluetooth/bthidd.conf`.
   A keyboard may ask for a passkey: `hcsecd` logs it to
   `/var/log/messages`; type it on the keyboard, then Enter.
4. `sysrc bthidd_enable=YES` and `service bthidd start`.

From then on the device connects whenever it wakes up: press a button.
The details are in the EXAMPLES section of `bthidd(8)`.

## Tested hardware and known problems

| Hardware | Result |
|---|---|
| Intel AX201 (USB `8087:0026`) | Works, with the `ng_ubt` fix included here. |
| "KM BT5.0" LE mouse | Works: pairing, encryption, reconnect on click, suspend and resume. |
| Logitech K580 LE keyboard | Works: passkey pairing (LE legacy), typing, media keys, reconnect after switching it off and on. Caps Lock reaches the system; the keyboard shows no Caps Lock light, and whether it has one is not confirmed. Suspend and resume not yet tried. |
| UE BOOM 2 speaker (classic, A2DP) | Works as before: reconnects with its stored link key and plays audio through `virtual_oss`. The first classic device tried with fbsd-ble installed. |

**Intel AX201 on stock FreeBSD 15.1:** the firmware loads but the
adapter never appears as `ubt0`; `dmesg` shows only a `ugen` device.
The kernel driver files this chip with the older 8260 family and
rejects it, although `iwmbtfw` treats it correctly. This repository's
`ng_ubt` includes an 8-line fix (PROVENANCE.md, K46), installed with
the other modules, so this works after step 5. The bug is in FreeBSD
itself and is not specific to LE.

**Pairing a keyboard:** type the passkey within 30 seconds, or the
pairing times out and `query` fails; run it again for a new passkey.
`bthidcontrol query` finds an LE device only while it advertises. Once
the device is connected, for example by `hcsecd` right after pairing,
`query` reports it as not found over LE, then fails on its classic
fallback ("Host is down"). So keep the output of the `query` run that
paired the device; a fix is planned (PROVENANCE.md, K48).

Classic HID devices (keyboards and mice that are not LE) have not been
tried yet; their code paths are unchanged in the kernel but share some
of `bthidd`'s session code with LE devices.

Reports from other adapters and devices are welcome: open an issue with
the output of `dmesg | grep -i ubt`, `bthidcontrol scan` and the
relevant lines of `/var/log/messages`.

## Layout

| Path | What |
|---|---|
| `freebsd/` | FreeBSD's Bluetooth sources, laid out as in the FreeBSD tree, imported unchanged from `main` (PROVENANCE.md, S2) in the first commit. Changes are made here, so `git diff <import commit>` is the patch set for FreeBSD. |
| `tools/local-install.sh` | Builds the changed programs and modules and installs them over the system's (above). |
| `tools/attprobe`, `gattprobe`, `lecancel` | Small developer probes, not installed. |
| `PROVENANCE.md` | Sources, exclusions, and the log of what was learned and decided from which source. |
| `ROADMAP.md` | The plan, in milestones. |
| `fbsd-ble-stack-changes.html` | A diagram of the FreeBSD Bluetooth stack showing what fbsd-ble changes, adds and plans. One self-contained page. |
| `fbsd-ble-stack-changes.pdf` | The same page as a 3-page A4 PDF, which GitHub can display. |
| `docs/` | Notes and designs. |
| `refs/` | The specifications, downloaded by hand. Not committed: they are © Bluetooth SIG and may not be redistributed. |

## For developers

### Tests

`hcsecd` and `bthidd` have unit tests (ATF, run with `kyua`) in their
`tests/` directories. They need `/usr/src` as above. From the top of
the repository:

```
$ for p in hcsecd bthidd; do
    (cd freebsd/usr.sbin/bluetooth/$p/tests &&
     env CFLAGS="-O2 -pipe -I$PWD/freebsd/sys" \
         make -m /usr/src/share/mk SRCTOP=/usr/src &&
     kyua test)
  done
```

### The specifications

Only needed to work on the code. bluetooth.com refuses automated
downloads, so fetch these in a browser from
<https://www.bluetooth.com/specifications/specs/> and save them in
`refs/`:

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
