#!/bin/sh
#
# Find the dev.spi.0.rxSampleDelay at which rp1spi receives correctly at
# 100 MHz with MOSI jumpered to MISO (header pins 19 and 21), then check
# the lower rates with it.  At the default delay 0 every byte arrives one
# bit late at 100 MHz (docs/spi.md, "Board results").
#
# usage: spisweep.sh [-S] [-d spigen-device] [-s spilb-path] [-n rounds]
#                    [-b bytes] [-D "delays"] [-r "rates"]
#
#   -d dev      spigen device (default /dev/spigen0.0)
#   -s path     tools/spilb/spilb binary (default: spilb/spilb next to
#               this script)
#   -n rounds   transfers per run (default 16)
#   -b bytes    bytes per transfer (default 4096)
#   -D delays   delays to sweep at 100 MHz (default "0 1 2 3 4 5 6")
#   -r rates    rates of the regression, Hz (default "1000000 10000000
#               25000000 50000000")
#   -S          a SLOW run counts as a failure (default: reported only)
#
# Needs rp1, rp1gpio, rp1spi and spigen loaded, the spigen hint for SPI0,
# and GPIO7 to 11 on function 0 (dev.gpio.0.pin.N.func).  It checks, loads
# nothing and changes no pin; a missing precondition exits 1 and names it.
#
# Steps: 1) 1 MHz, mode 0, delay 0 must pass, else no jumper.  2) for each
# delay, modes 0 and 3 at 100 MHz, one table line per run.  3) the lowest
# delay at which both modes pass every round is chosen.  4) with it, every
# rate, modes 0 and 3; a run that took more than 4 times the lower median
# of the runs at its rate is marked SLOW.  5) rxSampleDelay is restored to
# its original value at exit, also after a failure or an interrupt.
#
# Table line: delay, mode, hz, rounds equal of rounds, seconds (the usec=
# total spilb reports: time in the transfers), and the increase over the
# run of dev.spi.0.transfers, failures, timeouts and of the interrupt
# count dev.rp1.0.intr.19.count (SPI0 is RP1 vector 19, docs/interrupts.md).
#
# Exit status 0 when the sweep found a delay and the regression passed, 1
# when not or a precondition is missing, 2 on bad usage.  Run as root.

sweepHz=100000000
delayOid=dev.spi.0.rxSampleDelay
intrOid=dev.rp1.0.intr.19.count

usage()
{
	echo "usage: spisweep.sh [-S] [-d spigen-device] [-s spilb-path] [-n rounds] [-b bytes] [-D \"delays\"] [-r \"rates\"]" >&2
	exit 2
}

dev=/dev/spigen0.0
spilb=$(dirname "$0")/spilb/spilb
rounds=16
bytes=4096
delays="0 1 2 3 4 5 6"
rates="1000000 10000000 25000000 50000000"
slowFails=0
while getopts Sd:s:n:b:D:r: opt; do
	case "$opt" in
	S)	slowFails=1 ;;
	d)	dev=$OPTARG ;;
	s)	spilb=$OPTARG ;;
	n)	rounds=$OPTARG ;;
	b)	bytes=$OPTARG ;;
	D)	delays=$OPTARG ;;
	r)	rates=$OPTARG ;;
	*)	usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || usage

# isNumber value...: every argument is a non-empty string of digits.
isNumber()
{
	for v; do
		case "$v" in
		''|*[!0-9]*)	return 1 ;;
		esac
	done
	return 0
}
isNumber "$rounds" "$bytes" || usage
[ "$rounds" -gt 0 ] && [ "$bytes" -gt 0 ] || usage
[ -n "$delays" ] && [ -n "$rates" ] || usage
for v in $delays; do isNumber "$v" && [ "$v" -le 255 ] || usage; done
for v in $rates; do isNumber "$v" && [ "$v" -gt 0 ] || usage; done

die()
{
	echo "spisweep: $*" >&2
	exit 1
}

for m in rp1 rp1gpio rp1spi spigen; do
	kldstat -q -n "$m.ko" 2>/dev/null || die "$m is not loaded"
done
origDelay=$(sysctl -n "$delayOid" 2>/dev/null) || die "$delayOid missing: rp1spi has no SPI0"
[ -x "$spilb" ] || die "no spilb at $spilb (make -C tools/spilb)"
[ -e "$dev" ] || die "no $dev: spigen has no device on SPI0 (hint.spigen.0.at)"
for pin in 7 8 9 10 11; do
	func=$(sysctl -n "dev.gpio.0.pin.$pin.func" 2>/dev/null)
	[ "$func" = 0 ] || die "GPIO$pin is not on the SPI function (dev.gpio.0.pin.$pin.func=0)"
done

# Whatever happens next, leave the delay as found.
# shellcheck disable=SC2329  # called from the EXIT trap
restore()
{
	sysctl -q "$delayOid=$origDelay" > /dev/null 2>&1
}
trap restore EXIT
trap 'echo "spisweep: interrupted" >&2; exit 1' INT TERM HUP

setDelay()
{
	sysctl -q "$delayOid=$1" > /dev/null 2>&1 || die "cannot set $delayOid=$1"
}

# counters: the four counters of a run on one line.
counters()
{
	for oid in dev.spi.0.transfers dev.spi.0.failures dev.spi.0.timeouts "$intrOid"; do
		sysctl -n "$oid" 2>/dev/null || echo 0
	done | tr '\n' ' '
}

# runOne delay mode hz: one spilb run and its table line.  Sets runOk (1
# when every round was equal and spilb exited 0) and runUsec.
runOne()
{
	before=$(counters)
	rc=0
	out=$("$spilb" "$dev" "$2" "$3" "$bytes" "$rounds") || rc=$?
	after=$(counters)
	equal=$(printf '%s\n' "$out" | sed -n 's/.* equal=\([0-9]*\) of .*/\1/p' | tail -n 1)
	runUsec=$(printf '%s\n' "$out" | sed -n 's/.* usec=\([0-9]*\).*/\1/p' | tail -n 1)
	: "${equal:=0}" "${runUsec:=0}"
	runOk=0
	[ "$rc" -eq 0 ] && [ "$equal" -eq "$rounds" ] && runOk=1
	echo "$before $after" | awk -v d="$1" -v m="$2" -v hz="$3" -v e="$equal" \
	    -v n="$rounds" -v u="$runUsec" -v rc="$rc" '{
		printf "delay=%s mode=%s hz=%s ok=%d/%d sec=%.2f transfers=+%d failures=+%d timeouts=+%d intr=+%d%s\n",
		    d, m, hz, e, n, u / 1000000, $5 - $1, $6 - $2, $7 - $3, $8 - $4,
		    (rc != 0 && rc != 3) ? " spilb-status=" rc : ""
	}'
}

echo "spisweep: $dev, $rounds rounds of $bytes bytes, original rxSampleDelay $origDelay"

# 1. Is there a wire?
setDelay 0
runOne 0 0 1000000
[ "$runOk" -eq 1 ] || die "no loop-back at 1 MHz: jumper missing?"

# 2. and 3. The sweep.
chosen=
for d in $delays; do
	setDelay "$d"
	bad=0
	for mode in 0 3; do
		runOne "$d" "$mode" "$sweepHz"
		[ "$runOk" -eq 1 ] || bad=1
	done
	[ "$bad" -eq 0 ] && [ -z "$chosen" ] && chosen=$d
done
if [ -z "$chosen" ]; then
	echo "spisweep: no delay passes at 100 MHz"
	exit 1
fi
echo "spisweep: rxSampleDelay=$chosen passes at 100 MHz"

# 4. The lower rates with it.  The table of this step goes to a file as
# well, for the median per rate.
setDelay "$chosen"
runs=$(mktemp)
trap 'rm -f "$runs"; restore' EXIT
status=0
for hz in $rates; do
	for mode in 0 3; do
		runOne "$chosen" "$mode" "$hz"
		[ "$runOk" -eq 1 ] || status=1
		echo "$hz $mode $runUsec" >> "$runs"
	done
done
slow=0
for hz in $rates; do
	n=$(awk -v h="$hz" '$1 == h' "$runs" | wc -l)
	median=$(awk -v h="$hz" '$1 == h { print $3 }' "$runs" | sort -n |
	    sed -n "$(((n + 1) / 2))p")
	awk -v h="$hz" -v med="$median" '$1 == h && med > 0 && $3 > 4 * med {
		printf "SLOW: hz=%s mode=%s %.2f s, more than 4 times the median %.2f s\n",
		    h, $2, $3 / 1000000, med / 1000000
	}' "$runs" > "$runs.slow"
	cat "$runs.slow"
	slow=$((slow + $(wc -l < "$runs.slow")))
	rm -f "$runs.slow"
done
echo "spisweep: SLOW runs: $slow"
[ "$slow" -eq 0 ] || [ "$slowFails" -eq 0 ] || status=1

[ "$status" -eq 0 ] && echo "spisweep: PASS" || echo "spisweep: FAIL"
exit "$status"
