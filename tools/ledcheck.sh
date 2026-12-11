#!/bin/sh
#
# Check the named led(4) devices of rp1gpio on the machine it runs on:
# /dev/led/gpio<N> (hw.rp1gpio.led.pin), /dev/led/pwr and /dev/led/act
# (hw.rp1gpio.led.<name>.pin, hw.rp1gpio.led.<name>.invert).  The procedure
# is step 8 of "Board check, banks 1 and 2" and the "LED device" section
# of docs/gpio.md.
#
# usage: ledcheck.sh [-p pin] [-f] [driver-dir]
#
#   -p pin       the GPIO the LEDs are put on (default 30).  Only 30 and
#                31 are accepted: the other pins of banks 1 and 2 are
#                driven by the firmware.  45 (the fan) is never accepted.
#   -f           accept any other pin from 0 to 53 (not 45); the owner
#                decides, a changed level may switch something off
#   driver-dir   directory with the built modules (default: ../driver
#                next to this script)
#
# Steps (docs/gpio.md, step 8): 1 baseline without tunables; 2 pwr, invert
# 0: devices, `1`, `0`, `f2`, unload while flashing; 3 pwr, invert 1, level
# 1 (off) right after load; 4 act; 5 refusals (pin 45, pin 54, invert 2, one
# pin in two slots): module loads, device absent, "refused" in dmesg; 6 end
# state as the baseline, no panic or fault meanwhile, hw.rp1fan.rpm printed
# before and after when it exists.  Every kenv set is removed and both
# modules are unloaded at the end, also after a failure.  Exit status 0 when
# all passed, 1 when not (or rp1, rp1gpio or an hw.rp1gpio.led.* kenv is
# there at the start), 2 on bad usage.
#
# Run as root on the Raspberry Pi 5 after `make modules`, with neither
# module loaded.  The pin's level is read with gpioctl(8) from the first
# /dev/gpioc* (LEDDIR and GPIOCDIR override /dev/led and /dev, for tests).

ledDir=${LEDDIR:-/dev/led}
gpiocDir=${GPIOCDIR:-/dev}
loadOrder="rp1 rp1gpio"

usage()
{
	echo "usage: ledcheck.sh [-p pin] [-f] [driver-dir]" >&2
	exit 2
}

pin=30
force=0
while getopts p:f opt; do
	case "$opt" in
	p)	pin=$OPTARG ;;
	f)	force=1 ;;
	*)	usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -le 1 ] || usage
case "$pin" in
''|*[!0-9]*|0?*)	usage ;;
esac
[ "$pin" -le 53 ] || usage
[ "$pin" -ne 45 ] || { echo "ledcheck: pin 45 is the fan, never" >&2; exit 2; }
if [ "$force" -eq 0 ] && [ "$pin" -ne 30 ] && [ "$pin" -ne 31 ]; then
	echo "ledcheck: pin $pin is driven by the firmware; -f to use it" >&2
	exit 2
fi

dir=${1:-$(dirname "$0")/../driver}
for m in $loadOrder; do
	[ -f "$dir/$m/$m.ko" ] || { echo "ledcheck: no $dir/$m/$m.ko" >&2; exit 2; }
done
for m in $loadOrder; do
	if kldstat -q -n "$m.ko" 2>/dev/null; then
		echo "ledcheck: $m is already loaded; unload it first" >&2
		exit 1
	fi
done
if kenv | grep -q '^hw\.rp1gpio\.led\.'; then
	echo "ledcheck: an hw.rp1gpio.led.* kenv is set; remove it first" >&2
	exit 1
fi

passed=0
failed=0
setVars=""
gpiocDev=""
msgStart=$(mktemp) msgBefore=$(mktemp) msgAfter=$(mktemp)

# Reverse of the setup, runs also after a failure or a signal.
cleanup()
{
	clearEnv > /dev/null 2>&1
	unloadMods > /dev/null 2>&1
	rm -f "$msgStart" "$msgBefore" "$msgAfter"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

# check <what> <command...>: PASS when the command succeeds.
check()
{
	label=$1
	shift
	if "$@"; then
		echo "PASS: $label"
		passed=$((passed + 1))
	else
		echo "FAIL: $label"
		failed=$((failed + 1))
	fi
}

# die <what>: a failure after which nothing can go on.
die()
{
	echo "FAIL: $1"
	failed=$((failed + 1))
	echo "ledcheck: $passed passed, $failed failed"
	exit 1
}

setEnv()
{
	kenv "$1=$2" > /dev/null && setVars="$setVars $1"
}

clearEnv()
{
	for v in $setVars; do
		kenv -u "$v" > /dev/null
	done
	setVars=""
}

loadMods()
{
	for m in $loadOrder; do
		kldload "$dir/$m/$m.ko" || return 1
	done
	set -- "$gpiocDir"/gpioc*
	gpiocDev=$1
	[ -e "$gpiocDev" ]
}

# Unloads what is loaded, rp1gpio first; fails when a kldunload fails.
unloadMods()
{
	rc=0
	for m in rp1gpio rp1; do
		if kldstat -q -n "$m.ko"; then
			kldunload "$m" || rc=1
		fi
	done
	return $rc
}

readLevel()
{
	gpioctl -f "$gpiocDev" "$pin"
}

# The `gpioctl -lv` line of the pin ("pin 30:" or "pin 030:" alike).
pinLine()
{
	gpioctl -f "$gpiocDev" -lv | awk -v n="$pin" \
	    '$1 == "pin" { p = $2; sub(":", "", p); if (p + 0 == n) print }'
}

levelIs()
{
	[ "$(readLevel)" = "$1" ]
}

# write <led> <text>: only to a device that exists.
write()
{
	[ -e "$ledDir/$1" ] && echo "$2" > "$ledDir/$1"
}

# switches <led> <level for 1> <level for 0>
switches()
{
	write "$1" 1; check "$1: echo 1 gives level $2" levelIs "$2"
	write "$1" 0; check "$1: echo 0 gives level $3" levelIs "$3"
}

# changes <led>: f2 flashes; 20 samples 50 ms apart show both levels.
changes()
{
	write "$1" f2
	seen=""
	n=0
	while [ "$n" -lt 20 ]; do
		seen="$seen$(readLevel)"
		sleep 0.05
		n=$((n + 1))
	done
	case "$seen" in
	*0*1*|*1*0*)	return 0 ;;
	esac
	return 1
}

# newLines old new: the lines of file new that were not in file old; the
# message buffer is a ring, so a tail of old may open new (see loadcycle.sh).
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

refusedInDmesg()
{
	dmesg > "$msgAfter"
	newLines "$msgBefore" "$msgAfter" | grep -q refused
}

# refusal <what> <led that exists or -> <led that is absent> <name=value>...
refusal()
{
	what=$1 want=$2 absent=$3
	shift 3
	dmesg > "$msgBefore"
	for kv in "$@"; do
		setEnv "hw.rp1gpio.led.${kv%%=*}" "${kv#*=}"
	done
	check "$what: module loads" loadMods
	[ "$want" = - ] || check "$what: $want exists" [ -e "$ledDir/$want" ]
	check "$what: $absent is absent" [ ! -e "$ledDir/$absent" ]
	check "$what: dmesg says refused" refusedInDmesg
	check "$what: unload" unloadMods
	clearEnv
}

# ledRun <what> <led> <name=value>...: the load, writes and unload of one LED.
ledRun()
{
	what=$1 led=$2
	shift 2
	for kv in "$@"; do
		setEnv "hw.rp1gpio.led.${kv%%=*}" "${kv#*=}"
	done
	loadMods || die "$what: load"
	check "$what: /dev/led/$led exists" [ -e "$ledDir/$led" ]
}

rpm()
{
	value=$(sysctl -n hw.rp1fan.rpm 2>/dev/null) && echo "fan rpm $1: $value"
}

dmesg > "$msgStart"
rpm before
echo "== 1 baseline, pin $pin"
loadMods || die "baseline: load"
baseLevel=$(readLevel)
baseLine=$(pinLine)
echo "level $baseLevel, line: $baseLine"
check "baseline level is readable" [ -n "$baseLevel" ]
check "baseline: no LED device" [ ! -e "$ledDir/pwr" ]
check "baseline: unload" unloadMods

echo "== 2 pwr on pin $pin, invert 0"
ledRun "pwr" pwr "pwr.pin=$pin"
check "pwr: act is absent" [ ! -e "$ledDir/act" ]
check "pwr: gpio$pin is absent" [ ! -e "$ledDir/gpio$pin" ]
switches pwr 1 0
check "pwr: f2 changes the level" changes pwr
check "pwr: unload while flashing" unloadMods
check "pwr: device is gone after unload" [ ! -e "$ledDir/pwr" ]
clearEnv

echo "== 3 pwr on pin $pin, invert 1"
ledRun "pwr inverted" pwr "pwr.pin=$pin" pwr.invert=1
check "pwr inverted: level 1 (off) before any write" levelIs 1
switches pwr 0 1
check "pwr inverted: unload" unloadMods
clearEnv

echo "== 4 act on pin $pin"
ledRun "act" act "act.pin=$pin"
check "act: pwr is absent" [ ! -e "$ledDir/pwr" ]
switches act 1 0
check "act: unload" unloadMods
clearEnv

echo "== 5 refusals"
refusal "pwr on pin 45" - pwr pwr.pin=45
refusal "pwr on pin 54" - pwr pwr.pin=54
refusal "pwr invert 2" - pwr "pwr.pin=$pin" pwr.invert=2
refusal "pwr and act on one pin" pwr act "pwr.pin=$pin" "act.pin=$pin"
refusal "led.pin and pwr on one pin" "gpio$pin" pwr "pin=$pin" "pwr.pin=$pin"

echo "== 6 end state"
loadMods || die "end state: load"
check "end state: level is the baseline's ($baseLevel)" levelIs "$baseLevel"
check "end state: gpioctl line is the baseline's" [ "$(pinLine)" = "$baseLine" ]
check "end state: unload" unloadMods
dmesg > "$msgAfter"
noise=$(newLines "$msgStart" "$msgAfter" | grep -c -i -E 'panic|fault')
check "no panic or fault in the kernel messages ($noise lines)" [ "$noise" -eq 0 ]
rpm after

echo "ledcheck: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
