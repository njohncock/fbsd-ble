#!/bin/sh
#
# Build and run the unit tests of hcsecd and bthidd (ATF, run with kyua).
# They test the LE Security Manager, its cryptography, the LE key file,
# the GATT client, HOGP and bthidd's configuration parser, offline: no
# Bluetooth adapter is needed.
#
# usage: run-tests.sh        (as a user, from anywhere)
#
# Needs FreeBSD, the system sources in /usr/src (for share/mk and the
# headers), and kyua.  Exits non-zero if any test fails.

set -eu

die() { echo "run-tests: $*" >&2; exit 1; }

REPO=$(cd "$(dirname "$0")/.." && pwd)

[ "$(uname -s)" = FreeBSD ] || die "needs FreeBSD"
[ -d /usr/src/share/mk ] ||
    die "needs the system sources in /usr/src (see README.md)"
command -v kyua > /dev/null 2>&1 ||
    die "needs kyua (pkg install kyua)"

failed=""
for p in hcsecd bthidd; do
	dir=$REPO/freebsd/usr.sbin/bluetooth/$p/tests
	echo "=== $p"
	(cd "$dir" &&
	    env CFLAGS="-O2 -pipe -I$REPO/freebsd/sys" \
	    make -m /usr/src/share/mk SRCTOP=/usr/src > /dev/null) ||
	    die "could not build the $p tests"
	(cd "$dir" && kyua test) || failed="$failed $p"
done

[ -z "$failed" ] || die "tests failed in:$failed"
echo "all tests passed"
