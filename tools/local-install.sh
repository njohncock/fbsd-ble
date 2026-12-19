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
# Install this repository's Bluetooth programs over the base system's
# (pkgbase package FreeBSD-bluetooth) on a test machine, keeping the stock
# files so they can be put back.  A pkg upgrade of FreeBSD-bluetooth puts
# the stock files back too: run "build" and "install" again after one.
#
# usage: local-install.sh build       compile into obj/ (as a user)
#        local-install.sh install     install obj/ (as root)
#        local-install.sh uninstall   put the stock files back (as root)
#        local-install.sh status      say whose each file is
#
# Configuration (/etc/bluetooth, rc.conf) is not touched.

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=$REPO/freebsd
OBJ=$REPO/obj
STOCK=/var/db/fbsd-ble/stock
PKG=FreeBSD-bluetooth

# path in the system, mode, path in obj/
FILES="
usr/sbin/hcsecd 555 hcsecd
usr/sbin/bthidd 555 bthidd
usr/sbin/bthidcontrol 555 bthidcontrol
etc/rc.d/bluetooth 555 bluetooth
etc/defaults/bluetooth.device.conf 444 bluetooth.device.conf
usr/share/man/man8/hcsecd.8.gz 444 hcsecd.8.gz
usr/share/man/man8/bthidd.8.gz 444 bthidd.8.gz
usr/share/man/man8/bthidcontrol.8.gz 444 bthidcontrol.8.gz
usr/share/man/man5/hcsecd.conf.5.gz 444 hcsecd.conf.5.gz
usr/share/man/man5/bluetooth.device.conf.5.gz 444 bluetooth.device.conf.5.gz
"

die() { echo "local-install: $*" >&2; exit 1; }

# The SHA-256 pkg recorded for /$1
pkg_sum() {
	pkg query '%Fp %Fs' "$PKG" 2>/dev/null |
	    awk -v p="/$1" '$1 == p { sub(/^1\$/, "", $2); print $2 }'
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

do_build() {
	[ -f /usr/src/usr.sbin/Makefile.inc ] ||
	    die "needs the system sources in /usr/src"
	rm -rf "$OBJ"
	mkdir -p "$OBJ/tree/usr.sbin/bluetooth"
	cp /usr/src/usr.sbin/Makefile.inc "$OBJ/tree/usr.sbin/"
	cp /usr/src/usr.sbin/bluetooth/Makefile.inc \
	    "$OBJ/tree/usr.sbin/bluetooth/"
	build_prog hcsecd
	build_prog bthidd
	build_prog bthidcontrol
	# Without OpenSSL hcsecd builds without LE: make sure it did not
	nm "$OBJ/tree/usr.sbin/bluetooth/hcsecd/hcsecd.full" |
	    grep -q ' T le_hci_event$' || die "hcsecd was built without LE"
	cp "$SRC/libexec/rc/rc.d/bluetooth" "$OBJ/bluetooth"
	cp "$SRC/usr.sbin/bluetooth/hccontrol/bluetooth.device.conf" "$OBJ/"
	for m in usr.sbin/bluetooth/hcsecd/hcsecd.8 \
	    usr.sbin/bluetooth/bthidd/bthidd.8 \
	    usr.sbin/bluetooth/bthidcontrol/bthidcontrol.8 \
	    usr.sbin/bluetooth/hcsecd/hcsecd.conf.5 \
	    share/man/man5/bluetooth.device.conf.5; do
		gzip -cn "$SRC/$m" > "$OBJ/$(basename "$m").gz"
	done
	(cd "$REPO" && git rev-parse --short HEAD) > "$OBJ/VERSION"
	echo "built $(cat "$OBJ/VERSION") in $OBJ"
}

do_install() {
	[ "$(id -u)" = 0 ] || die "install needs root"
	[ -f "$OBJ/VERSION" ] || die "run build first"
	mkdir -p "$STOCK"
	chmod 700 "$STOCK"
	echo "$FILES" | while read -r path mode obj; do
		[ -n "$path" ] || continue
		cur=$(sha256 -q "/$path" 2>/dev/null || echo none)
		# Keep the file while it is still the package's
		if [ "$cur" = "$(pkg_sum "$path")" ]; then
			mkdir -p "$STOCK/$(dirname "$path")"
			cp -p "/$path" "$STOCK/$path"
		elif [ ! -f "$STOCK/$path" ]; then
			die "/$path is neither the package's nor saved; stopping"
		fi
		install -o root -g wheel -m "$mode" "$OBJ/$obj" "/$path"
		echo "installed /$path"
	done
	cp "$OBJ/VERSION" "$STOCK/../installed"
	echo "fbsd-ble $(cat "$OBJ/VERSION") installed; stock files in $STOCK"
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
	rm -f "$STOCK/../installed"
}

do_status() {
	echo "$FILES" | while read -r path mode obj; do
		[ -n "$path" ] || continue
		cur=$(sha256 -q "/$path" 2>/dev/null || echo none)
		if [ "$cur" = "$(pkg_sum "$path")" ]; then
			who=stock
		elif [ -f "$OBJ/$obj" ] &&
		    [ "$cur" = "$(sha256 -q "$OBJ/$obj")" ]; then
			who="fbsd-ble $(cat "$OBJ/VERSION")"
		else
			who="other (an older fbsd-ble build?)"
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
