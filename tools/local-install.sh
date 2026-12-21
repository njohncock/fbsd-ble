#!/bin/sh
#-
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 The fbsd-ble authors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.

#
# Install this repository's Bluetooth programs and kernel modules over the
# system's own on a test machine, keeping the files they replace so they
# can be put back.  Works on any FreeBSD 15 install, pkgbase or
# freebsd-update: the first install saves whatever files are in place.
# A system update (pkg upgrade, freebsd-update) that replaces one of these
# files puts the stock file back: run "build" and "install" again after
# one, and the new stock file is saved in place of the old.  The modules
# take effect at the next boot (ng_btsocket cannot be unloaded).
#
# usage: local-install.sh build       compile into obj/ (as a user)
#        local-install.sh install     install obj/ (as root)
#        local-install.sh uninstall   put the saved files back (as root)
#        local-install.sh status      say whose each file is
#
# Needs the system sources, matching the running system, in /usr/src.
# Configuration (/etc/bluetooth, rc.conf) is not touched.

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=$REPO/freebsd
OBJ=$REPO/obj
DB=/var/db/fbsd-ble
STOCK=$DB/stock
SUMS=$DB/installed.sha256

# path in the system, mode, path in obj/
FILES="
usr/sbin/hcsecd 555 hcsecd
usr/sbin/bthidd 555 bthidd
usr/sbin/bthidcontrol 555 bthidcontrol
usr/sbin/hccontrol 555 hccontrol
etc/rc.d/bluetooth 555 bluetooth
etc/rc.d/bthidd 555 rc.bthidd
etc/rc.d/hcsecd 555 rc.hcsecd
etc/defaults/bluetooth.device.conf 444 bluetooth.device.conf
usr/share/man/man8/hcsecd.8.gz 444 hcsecd.8.gz
usr/share/man/man8/bthidd.8.gz 444 bthidd.8.gz
usr/share/man/man8/bthidcontrol.8.gz 444 bthidcontrol.8.gz
usr/share/man/man5/hcsecd.conf.5.gz 444 hcsecd.conf.5.gz
usr/share/man/man5/bluetooth.device.conf.5.gz 444 bluetooth.device.conf.5.gz
boot/kernel/ng_hci.ko 555 ng_hci.ko
boot/kernel/ng_l2cap.ko 555 ng_l2cap.ko
boot/kernel/ng_btsocket.ko 555 ng_btsocket.ko
boot/kernel/ng_ubt.ko 555 ng_ubt.ko
"

die() { echo "local-install: $*" >&2; exit 1; }

sum() { sha256 -q "$1" 2>/dev/null || echo none; }

# The SHA-256 the last install recorded for /$1, if any
installed_sum() {
	[ -r "$SUMS" ] || return 0
	awk -v p="/$1" '$2 == p { print $1 }' "$SUMS"
}

# The sources in /usr/src must be the running system's release
check_src() {
	[ -f /usr/src/usr.sbin/Makefile.inc ] &&
	    [ -f /usr/src/sys/conf/newvers.sh ] ||
	    die "needs the system sources in /usr/src (see README.md)"
	rev=$(sed -n 's/^REVISION="\(.*\)"/\1/p' /usr/src/sys/conf/newvers.sh)
	run=$(uname -r | sed 's/-.*//')
	case "$run" in
	15.*)	;;
	*)	die "FreeBSD $run: only FreeBSD 15 is supported" ;;
	esac
	[ "$rev" = "$run" ] ||
	    die "/usr/src is FreeBSD $rev but the kernel is $run"
}

build_prog() {	# directory under usr.sbin/bluetooth
	mkdir -p "$OBJ/tree/usr.sbin/bluetooth/$1"
	cp -p "$SRC/usr.sbin/bluetooth/$1"/* "$OBJ/tree/usr.sbin/bluetooth/$1/" \
	    2>/dev/null || true
	(cd "$OBJ/tree/usr.sbin/bluetooth/$1" &&
	    env CFLAGS="-O2 -pipe -I$SRC/sys" make -m /usr/src/share/mk \
	    SRCTOP=/usr/src MK_TESTS=no > "$OBJ/$1.log" 2>&1) ||
	    die "building $1 failed: see $OBJ/$1.log"
	cp "$OBJ/tree/usr.sbin/bluetooth/$1/$1" "$OBJ/$1"
}

# ng_hci, ng_l2cap, ng_btsocket and ng_ubt from this repository's
# sys/netgraph/bluetooth, against the rest of /usr/src (the running
# kernel's sources): a tree of links with only that directory swapped.
build_kmods() {
	k=$OBJ/ktree
	mkdir -p "$k/sys/netgraph/bluetooth" "$k/obj"
	for e in /usr/src/*; do
		[ "${e##*/}" = sys ] || ln -s "$e" "$k/"
	done
	for e in /usr/src/sys/*; do
		[ "${e##*/}" = netgraph ] || ln -s "$e" "$k/sys/"
	done
	for e in /usr/src/sys/netgraph/*; do
		[ "${e##*/}" = bluetooth ] || ln -s "$e" "$k/sys/netgraph/"
	done
	for e in /usr/src/sys/netgraph/bluetooth/*; do
		n=${e##*/}
		if [ -d "$SRC/sys/netgraph/bluetooth/$n" ]; then
			ln -s "$SRC/sys/netgraph/bluetooth/$n" \
			    "$k/sys/netgraph/bluetooth/"
		else
			ln -s "$e" "$k/sys/netgraph/bluetooth/"
		fi
	done
	# kmod.mk's own search for *_if.m does not follow the links
	mpath=$(find /usr/src/sys/ -name '*_if.m' | tr '\n' ' ')
	for m in hci l2cap socket ubt; do
		make -C "$k/sys/modules/netgraph/bluetooth/$m" \
		    -m /usr/src/share/mk SRCTOP="$k" SYSDIR="$k/sys" \
		    MAKEOBJDIRPREFIX="$k/obj" __MPATH="$mpath" all > "$OBJ/kmod-$m.log" 2>&1 ||
		    die "building ng_$m failed: see $OBJ/kmod-$m.log"
	done
	for ko in ng_hci ng_l2cap ng_btsocket ng_ubt; do
		find "$k/obj" -name "$ko.ko" -exec cp {} "$OBJ/" \;
		[ -f "$OBJ/$ko.ko" ] || die "$ko.ko was not built"
	done
}

do_build() {
	check_src
	rm -rf "$OBJ"
	mkdir -p "$OBJ/tree/usr.sbin/bluetooth"
	cp /usr/src/usr.sbin/Makefile.inc "$OBJ/tree/usr.sbin/"
	cp /usr/src/usr.sbin/bluetooth/Makefile.inc \
	    "$OBJ/tree/usr.sbin/bluetooth/"
	build_prog hcsecd
	build_prog bthidd
	build_prog bthidcontrol
	build_prog hccontrol
	build_kmods
	# Without OpenSSL hcsecd builds without LE: make sure it did not
	nm "$OBJ/tree/usr.sbin/bluetooth/hcsecd/hcsecd.full" |
	    grep -q ' T le_hci_event$' || die "hcsecd was built without LE"
	cp "$SRC/libexec/rc/rc.d/bluetooth" "$OBJ/bluetooth"
	cp "$SRC/libexec/rc/rc.d/bthidd" "$OBJ/rc.bthidd"
	cp "$SRC/libexec/rc/rc.d/hcsecd" "$OBJ/rc.hcsecd"
	cp "$SRC/usr.sbin/bluetooth/hccontrol/bluetooth.device.conf" "$OBJ/"
	for m in usr.sbin/bluetooth/hcsecd/hcsecd.8 \
	    usr.sbin/bluetooth/bthidd/bthidd.8 \
	    usr.sbin/bluetooth/bthidcontrol/bthidcontrol.8 \
	    usr.sbin/bluetooth/hcsecd/hcsecd.conf.5 \
	    share/man/man5/bluetooth.device.conf.5; do
		gzip -cn "$SRC/$m" > "$OBJ/$(basename "$m").gz"
	done
	(cd "$REPO" && git rev-parse --short HEAD 2>/dev/null ||
	    echo unknown) > "$OBJ/VERSION"
	echo "built $(cat "$OBJ/VERSION") in $OBJ"
}

do_install() {
	[ "$(id -u)" = 0 ] || die "install needs root"
	[ -f "$OBJ/VERSION" ] || die "run build first"
	mkdir -p "$STOCK"
	chmod 755 "$DB"; chmod 700 "$STOCK"
	new=$(mktemp "$DB/sums.XXXXXX")
	echo "$FILES" | while read -r path mode obj; do
		[ -n "$path" ] || continue
		cur=$(sum "/$path")
		ours=$(installed_sum "$path")
		if [ ! -f "$STOCK/$path" ] && [ -z "$ours" ] &&
		    [ "$cur" != none ]; then
			# First install: what is there is the system's
			save=yes
		elif [ -n "$ours" ] && [ "$cur" != "$ours" ] &&
		    [ "$cur" != none ]; then
			# Replaced since our install: a system update
			save=yes
		else
			save=no
		fi
		if [ $save = yes ]; then
			mkdir -p "$STOCK/$(dirname "$path")"
			cp -p "/$path" "$STOCK/$path"
			echo "saved /$path"
		fi
		install -o root -g wheel -m "$mode" "$OBJ/$obj" "/$path"
		echo "$(sum "/$path") /$path" >> "$new"
		echo "installed /$path"
	done
	chmod 644 "$new"	# checksums only: status works as a user
	mv "$new" "$SUMS"
	kldxref /boot/kernel
	cp "$OBJ/VERSION" "$DB/installed"
	echo "fbsd-ble $(cat "$OBJ/VERSION") installed; saved files in $STOCK"
	echo "reboot to load the new kernel modules"
}

do_uninstall() {
	[ "$(id -u)" = 0 ] || die "uninstall needs root"
	echo "$FILES" | while read -r path mode obj; do
		[ -n "$path" ] || continue
		if [ -f "$STOCK/$path" ]; then
			install -o root -g wheel -m "$mode" "$STOCK/$path" "/$path"
			echo "restored /$path"
		fi
	done
	kldxref /boot/kernel
	rm -f "$DB/installed" "$SUMS"
	echo "reboot to load the restored kernel modules"
}

do_status() {
	v=$(cat "$DB/installed" 2>/dev/null || echo "?")
	echo "$FILES" | while read -r path mode obj; do
		[ -n "$path" ] || continue
		cur=$(sum "/$path")
		ours=$(installed_sum "$path")
		if [ -n "$ours" ] && [ "$cur" = "$ours" ]; then
			who="fbsd-ble $v"
		elif [ -n "$ours" ]; then
			who="replaced since install (system update?)"
		elif [ -f "$OBJ/$obj" ] && [ "$cur" = "$(sum "$OBJ/$obj")" ]; then
			who="fbsd-ble $(cat "$OBJ/VERSION" 2>/dev/null || :)"
		elif [ -f "$STOCK/$path" ] &&
		    [ "$cur" != "$(sum "$STOCK/$path")" ]; then
			who="fbsd-ble (an older build)"
		else
			who="system"
		fi
		printf '%-48s %s\n' "/$path" "$who"
	done
}

case "${1:-}" in
build)		do_build ;;
install)	do_install ;;
uninstall)	do_uninstall ;;
status)		do_status ;;
*)		sed -n '/^# usage/,/^# *local-install.sh status/p' "$0" >&2
		exit 1 ;;
esac
