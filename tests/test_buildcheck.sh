#!/bin/sh
# Host test of tools/buildcheck.sh --headers: the *_if.h list taken from the
# SRCS of a module Makefile (continuations, SRCS+=, non-interface files,
# a module without Makefile) and the check of the real driver/ Makefiles.
#
#   sh tests/test_buildcheck.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/buildcheck.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tbc.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0

# expect <name> <dir> <expected output, newline separated>
expect() {
	got=$(sh "$tool" --headers "$2")
	if [ "$got" = "$3" ]; then
		echo "ok   $1"
	else
		echo "FAIL $1: got '$got', want '$3'"
		fail=1
	fi
}

mkdir "$tmp/a" "$tmp/b" "$tmp/c"
cat > "$tmp/a/Makefile" <<'MK'
KMOD=	a
SRCS=	a.c a_if.h \
	b_if.h x.c
SRCS+=	device_if.h opt_platform.h
SRCS+=	device_if.h
CFLAGS+= -Ifoo_if.h
MK
expect "continuation, SRCS+=, dedup, only SRCS" "$tmp/a" \
"a_if.h
b_if.h
device_if.h"

printf 'KMOD=	b\nSRCS=	b.c opt_acpi.h\n' > "$tmp/b/Makefile"
expect "no interface header" "$tmp/b" ""
expect "no Makefile" "$tmp/c" ""

# The shipped Makefiles: rp1gpio needs ofw_bus_if.h (gpiobusvar.h pulls
# ofw_bus_subr.h under FDT), which is what the per-module check enforces.
sh "$tool" --headers "$here/../driver/rp1gpio" | grep -qx ofw_bus_if.h &&
    echo "ok   rp1gpio SRCS has ofw_bus_if.h" ||
    { echo "FAIL rp1gpio SRCS lacks ofw_bus_if.h"; fail=1; }

[ $fail -eq 0 ] && echo "test_buildcheck: all passed"
exit $fail
