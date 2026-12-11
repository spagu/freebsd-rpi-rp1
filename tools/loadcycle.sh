#!/bin/sh
#
# Load and unload every module of this repository a number of times on
# the machine it runs on, and check that the machine is left as found.
#
# usage: loadcycle.sh [-n cycles] [-x] [driver-dir]
#
#   -n cycles    number of load/unload cycles (default 20)
#   -x           expect no RP1: fail when rp1 attaches.  For boards
#                without the chip (anything but a Raspberry Pi 5), where
#                the modules must load, attach nothing and unload.
#   driver-dir   directory with the built modules (default: ../driver
#                next to this script)
#
# Checks, each cycle: every kldload and kldunload succeeds.  At the end:
# no rp1 module is left loaded, devinfo(8) is the same as before the
# first load, and the kernel printed no line containing "panic",
# "fault" or "error" meanwhile.  Exit status 0 when all of them hold,
# 1 when not, 2 on bad usage.
#
# Run as root on FreeBSD after `make modules`.  It does not touch the
# fan: rp1 never stops clk_pwm1, and rp1pwm leaves PWM1 alone unless
# hw.rp1.pwm1 is set.

loadOrder="rp1 rp1gpio rp1uart rp1spi rp1iic rp1pwm rp1eth"
unloadOrder="rp1eth rp1pwm rp1iic rp1spi rp1uart rp1gpio rp1"

usage()
{
	echo "usage: loadcycle.sh [-n cycles] [-x] [driver-dir]" >&2
	exit 2
}

cycles=20
expectAbsent=0
while getopts n:x opt; do
	case "$opt" in
	n)	cycles=$OPTARG ;;
	x)	expectAbsent=1 ;;
	*)	usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -le 1 ] || usage
case "$cycles" in
''|*[!0-9]*|0)	usage ;;
esac

dir=${1:-$(dirname "$0")/../driver}
for m in $loadOrder; do
	[ -f "$dir/$m/$m.ko" ] || { echo "loadcycle: no $dir/$m/$m.ko" >&2; exit 2; }
done
# Whole-name count of this repository's modules in kldstat(8) output on
# stdin.  The names are matched exactly: rp1.ko is not rp1fan.ko (the
# resident fan module of another project) and not rp1gpio.ko.
countOurModules()
{
	awk -v mods="$loadOrder" '
	BEGIN { n = split(mods, a, " "); for (k = 1; k <= n; k++) ours[a[k] ".ko"] = 1 }
	$NF in ours { c++ }
	END { print c + 0 }'
}

# newLines old new: prints the lines of file new that were not in file old.
# The message buffer is a ring: it either grew (old is a prefix of new) or
# wrapped (the top of old fell off, so a tail of old is a prefix of new).
# Find the longest tail of old that opens new; what follows it is new.  No
# such tail (everything old was pushed out): all of new is new.
newLines()
{
	awk '
	FNR == NR { o[++no] = $0; next }
	{ w[++nw] = $0 }
	END {
		for (d = 0; d < no; d++) {
			m = no - d
			if (m > nw)
				continue
			for (k = 1; k <= m && o[d + k] == w[k]; k++)
				;
			if (k > m)
				break
		}
		start = (d < no) ? no - d + 1 : 1
		for (k = start; k <= nw; k++)
			print w[k]
	}' "$1" "$2"
}

if kldstat -q -n rp1.ko 2>/dev/null; then
	echo "loadcycle: rp1 is already loaded; unload it first" >&2
	exit 2
fi

before=$(mktemp) after=$(mktemp) msgBefore=$(mktemp) msgAfter=$(mktemp)
trap 'rm -f "$before" "$after" "$msgBefore" "$msgAfter"' EXIT
devinfo > "$before"
dmesg > "$msgBefore"

good=0
attached=0
i=1
while [ "$i" -le "$cycles" ]; do
	bad=0
	for m in $loadOrder; do
		kldload "$dir/$m/$m.ko" || { echo "cycle $i: kldload $m failed"; bad=1; }
	done
	if sysctl -n dev.rp1.0.%desc > /dev/null 2>&1; then
		attached=$((attached + 1))
	fi
	for m in $unloadOrder; do
		kldunload "$m" || { echo "cycle $i: kldunload $m failed"; bad=1; }
	done
	[ "$bad" -eq 0 ] && good=$((good + 1))
	i=$((i + 1))
done

status=0
echo "cycles: $good of $cycles"
[ "$good" -eq "$cycles" ] || status=1

echo "rp1 attached: $attached of $cycles"
if [ "$expectAbsent" -eq 1 ] && [ "$attached" -ne 0 ]; then
	echo "FAIL: rp1 attached on a board expected to have no RP1"
	status=1
fi

left=$(kldstat | countOurModules)
echo "modules left loaded: $left"
[ "$left" -eq 0 ] || status=1

devinfo > "$after"
if cmp -s "$before" "$after"; then
	echo "devinfo: same as before"
else
	echo "devinfo: differs"
	diff "$before" "$after"
	status=1
fi

dmesg > "$msgAfter"
noise=$(newLines "$msgBefore" "$msgAfter" | grep -c -i -E 'panic|fault|error')
echo "kernel lines with panic, fault or error: $noise"
[ "$noise" -eq 0 ] || status=1

[ "$status" -eq 0 ] && echo "loadcycle: PASS" || echo "loadcycle: FAIL"
exit "$status"
