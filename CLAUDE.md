# fbsd-ble: working rules

Bluetooth LE and modern pairing for FreeBSD's existing Bluetooth stack,
meant to be mergeable into the FreeBSD base system. README.md explains the
project, ROADMAP.md the plan.

## Sources (strict)

- Read and reference only the sources PROVENANCE.md allows: the Bluetooth
  specifications, the FreeBSD tree, public-domain material, and
  permissively licensed code (BSD, MIT, ISC, Apache 2.0) whose licence
  has been checked file by file.
- Never open, search for, or quote GPL-family code or pages about it: not
  BlueZ, not the Linux kernel's Bluetooth code, not tutorials or answers
  that reproduce them. Block those domains in web searches.
- Never use code without a licence (PROVENANCE.md, X2: Takanori Watanabe's
  FreeBSD-BLE is excluded until its author licenses it).
- Protocol facts come from the specification, cited by volume, part and
  section. Do not rely on memory for packet formats, opcodes, constants or
  cryptographic steps: look them up in `refs/` and cite them. If a spec
  document is missing from `refs/`, say so and ask for it.
- Every new fact, source or decision goes into PROVENANCE.md in the same
  commit as the work it supports (sources table, exclusions, log entry).

## Code

- C, in FreeBSD `style(9)`; read the surrounding file and follow it.
- New files: `SPDX-License-Identifier: BSD-2-Clause` and a copyright line
  like the existing FreeBSD files.
- Base-system libraries only; no ports, no new dependencies.
- An upgrade, not a replacement: keep existing configuration files,
  socket interfaces, commands and behaviour working. Prefer extending
  `hcsecd`, `bthidd`, `hccontrol` and the netgraph nodes over new
  programs; justify any new program in the design.
- Work in `freebsd/`, whose first commit is FreeBSD `main` unchanged
  (PROVENANCE.md, S2). Do not change the import commit. Refresh it from
  `main` in its own commit when needed.

## Testing on this machine

- FreeBSD 15.1 on an Intel AX201; its `ng_ubt` fix (K46) is now in
  this repository too (`/usr/src` also carries it, so it is not a
  clean base).
- Changes that touch the running system (loading modules, editing
  `/etc/bluetooth`, restarting `hcsecd`, resetting the controller) need
  the user's go-ahead first. Never run `hccontrol reset` without asking:
  it clears page scan and the adapter name.
