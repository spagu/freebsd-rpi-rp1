#!/bin/sh
# Syntax check of the kernel files against FreeBSD 15.1 headers, for a
# machine without FreeBSD: each file is compiled with clang for
# aarch64-unknown-freebsd15.1 with -fsyntax-only and the warning flags of
# sys/conf/kern.mk, as `make` on the board would, but nothing is built.
#
#   tools/buildcheck.sh [file.c ...]
#
#   tools/buildcheck.sh --headers driver/<module>
#
# Without arguments it checks every driver/*/*.c, the *_logic.c files
# included: the host tests build them without _KERNEL, the module with
# it.  INTRNG is defined as in every arm64 kernel (sys/arm64/conf/DEFAULTS)
# and in driver/rp1/Makefile.  The FreeBSD tree comes from
# FBSD_SRC (a checkout holding at least sys/sys, sys/kern, sys/arm64,
# sys/dev, sys/tools, sys/contrib/ck and sys/contrib/dev/acpica).  clang
# runs on the host if it is there, otherwise in a Docker image built on
# first use.  Exit status 1 when a file has an error or a warning.
#
# A module sees only the *_if.h interface headers named in the SRCS of its
# Makefile, as in the real build, where bsd.kmod.mk generates just those:
# a file including an interface header its Makefile does not list fails
# here with "file not found".  --headers prints that list for a module.

set -eu

# Interface headers (*_if.h) named in the SRCS of the Makefile in directory
# $1, one per line; continuation lines and SRCS+= are followed.
srcsHeaders() {
	[ -f "$1/Makefile" ] || return 0
	awk '
	    { line = $0
	      while (line ~ /\\$/) {
	          sub(/\\$/, "", line)
	          if ((getline more) <= 0) break
	          line = line " " more
	      }
	      if (line !~ /^[ \t]*SRCS[ \t]*\+?=/) next
	      sub(/^[^=]*=/, "", line)
	      n = split(line, w, /[ \t]+/)
	      for (i = 1; i <= n; i++)
	          if (w[i] ~ /^[a-z0-9_]+_if\.h$/) print w[i]
	    }' "$1/Makefile" | sort -u
}

if [ "${1:-}" = "--headers" ]; then
	srcsHeaders "${2:?buildcheck: --headers needs a module directory}"
	exit 0
fi

FBSD_SRC=${FBSD_SRC:-/usr/src}
IMAGE=${IMAGE:-rp1-buildcheck}
sys=$FBSD_SRC/sys
repo=$(cd "$(dirname "$0")/.." && pwd)

[ -d "$sys/sys" ] || { echo "buildcheck: no FreeBSD tree at $sys" >&2; exit 2; }

cd "$repo"
if [ $# -eq 0 ]; then
	set -- driver/*/*.c
fi

# Generated headers: an empty option header for every opt_*.h named
# (opt_platform.h defines FDT) and
# machine/ for arm64 (common to all modules), and per module (gen/<module>)
# only the kobj interfaces its SRCS lists.
gen=$(mktemp -d "${TMPDIR:-/tmp}/buildcheck.XXXXXX")
trap 'rm -rf "$gen"' EXIT
for d in $(for f; do dirname "$f"; done | sort -u); do
	mkdir -p "$gen/$d"
	for h in $(srcsHeaders "$d"); do
		m=$(find "$sys/kern" "$sys/dev" -name "${h%.h}.m" | head -n 1)
		[ -n "$m" ] || { echo "buildcheck: no ${h%.h}.m for $d" >&2; exit 2; }
		(cd "$gen/$d" && awk -f "$sys/tools/makeobjops.awk" "$m" -h)
	done
done
grep -rhoE 'opt_[a-z0-9_]+\.h' "$@" driver/include "$sys/sys" \
    "$sys/dev/acpica" "$sys/dev/gpio" "$sys/arm64/include" | sort -u |
    while read -r opt; do : > "$gen/$opt"; done
: > "$gen/opt_global.h"
# GENERIC arm64 has FDT: opt_platform.h defines it, as the kernel's does.
echo '#define FDT 1' > "$gen/opt_platform.h"
ln -s "$sys/arm64/include" "$gen/machine"
ln -s "$sys/arm/include" "$gen/arm"

flags="-target aarch64-unknown-freebsd15.1 -fsyntax-only -std=gnu17
    -nostdinc -ffreestanding -fno-common -mgeneral-regs-only -ffixed-x18
    -D_KERNEL -DKLD_MODULE -DHAVE_KERNEL_OPTION_HEADERS -DINTRNG 
    -include $gen/opt_global.h -I$gen -I$sys -I$sys/contrib/ck/include
    -Idriver/include -Idriver/rp1
    -Wall -Wstrict-prototypes -Wmissing-prototypes -Wpointer-arith
    -Wcast-qual -Wundef -Wno-pointer-sign -D__printf__=__freebsd_kprintf__
    -Wmissing-include-dirs -Wno-unknown-pragmas -Wswitch -Werror"

# One clang run per file; -I of the file's own directory as kmod.mk does.
script='rc=0; for f; do echo "check $f";
    clang $FLAGS -I$GEN/$(dirname "$f") -I$(dirname "$f") "$f" || rc=1;
    done; exit $rc'

if command -v clang >/dev/null 2>&1; then
	GEN=$gen FLAGS=$flags sh -c "$script" sh "$@"
else
	docker image inspect "$IMAGE" >/dev/null 2>&1 ||
	    docker build -q -t "$IMAGE" - >/dev/null <<-EOF
		FROM debian:trixie-slim
		RUN apt-get update && \\
		    apt-get install -y --no-install-recommends clang && \\
		    rm -rf /var/lib/apt/lists/*
		EOF
	docker run --rm -u "$(id -u):$(id -g)" -e GEN="$gen" -e FLAGS="$flags" \
	    -v "$sys:$sys:ro" -v "$repo:$repo:ro" -v "$gen:$gen:ro" \
	    -w "$repo" "$IMAGE" sh -c "$script" sh "$@"
fi
echo "buildcheck: $# file(s) clean"
