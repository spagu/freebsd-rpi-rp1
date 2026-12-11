#!/bin/sh
#
# Board test of rp1iic with one known I2C device (docs/i2c.md, "Board
# test: bus scan with a known device", steps 1 to 4, 5 and 7).
#
# usage: iiccheck.sh -a addr [-o reg -v value] [-n reads] [driver-dir]
#
#   -a addr      7-bit address of the device on header pins 3, 5, 1, 6
#                (written as i2c(8) reads it: 0x27, or decimal 39)
#   -o reg       register to read; -v gives the value it must return
#   -v value     (both or neither)
#   -n reads     register reads per speed (default 1000)
#   driver-dir   directory with the built modules (default: ../driver
#                next to this script)
#
# For hw.rp1iic.speed 100000 and then 400000: sets the tunable with
# kenv(1), loads rp1, rp1gpio, rp1iic and iic (only what is not loaded),
# puts GPIO2 and GPIO3 on function 3 (I2C1_SDA, I2C1_SCL; the pad pulls
# stay as found), then checks
#   - 100 scans (`i2c -s` on I2C1's /dev/iicN) list exactly the address;
#   - with -o: `reads` reads of the register all equal -v;
#   - a timed read of 256 bytes, 100 times (skipped when the device
#     refuses it).  The time and the step-4 bound 100*256*9/speed are
#     printed; FAIL only when the time is below the bound;
#   - the counter dev.rp1.0.intr.8.count rose (zero while reads work
#     means the core waits in 10 ms slices);
# and unloads rp1iic.  Exit 0 pass, 1 fail, 2 usage or rp1iic already
# loaded.  When the first scan finds nothing: "no device at <addr>:
# wiring?", exit 1.
#
# On exit, also after an error or a signal, it unloads the modules it
# loaded itself, removes hw.rp1iic.speed from the kernel environment and
# writes the pins' functions back as found.  It never touches the fan's
# pin, clock or module.  Run as root on the Pi 5 after `make modules`.

loadOrder="rp1 rp1gpio rp1iic iic"
pins="2 3"
vector=8

usage()
{
	echo "usage: iiccheck.sh -a addr [-o reg -v value] [-n reads] [driver-dir]" >&2
	exit 2
}

# normHex word: lower case, no 0x prefix, no blanks.
normHex()
{
	echo "$1" | tr '[:upper:]' '[:lower:]' | sed 's/0x//g' | tr -d ' \t'
}

addr='' reg='' val='' reads=1000
while getopts a:o:v:n: opt; do
	case "$opt" in
	a)	addr=$OPTARG ;;
	o)	reg=$OPTARG ;;
	v)	val=$OPTARG ;;
	n)	reads=$OPTARG ;;
	*)	usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -le 1 ] && [ -n "$addr" ] || usage
[ -z "$reg" ] && [ -z "$val" ] || { [ -n "$reg" ] && [ -n "$val" ]; } || usage
case "$reads" in
''|*[!0-9]*|0)	usage ;;
esac
addrHex=$(printf '%02x' "$addr" 2>/dev/null) || usage
valHex=$(normHex "$val")

dir=${1:-$(dirname "$0")/../driver}
for m in rp1 rp1gpio rp1iic; do
	[ -f "$dir/$m/$m.ko" ] || { echo "iiccheck: no $dir/$m/$m.ko" >&2; exit 2; }
done
if kldstat -q -n rp1iic.ko 2>/dev/null; then
	echo "iiccheck: rp1iic is already loaded; unload it first" >&2
	exit 2
fi

status=0 ours='' pinSaved='' gpioUnit='' kenvSet=0 cleanFail=0 iicDev=''
bad() { echo "FAIL: $*"; status=1; }

# loadMod name: loads a module that is not there; remembers it as ours.
loadMod()
{
	if kldstat -q -n "$1.ko" 2>/dev/null || kldstat -q -m "$1" 2>/dev/null; then
		return 0
	fi
	if [ "$1" = iic ]; then kldload iic; else kldload "$dir/$1/$1.ko"; fi || return 1
	ours="$1 $ours"
}

# unloadMod name: unloads it when we loaded it.
unloadMod()
{
	case " $ours " in
	*" $1 "*)	;;
	*)	return 0 ;;
	esac
	if kldunload "$1"; then
		ours=$(echo " $ours " | sed "s/ $1 / /")
	else
		echo "iiccheck: kldunload $1 failed"
		cleanFail=1
	fi
}

restorePins()
{
	for p in $pinSaved; do
		sysctl "dev.gpio.$gpioUnit.pin.${p%%:*}.func=${p##*:}" > /dev/null
	done
	pinSaved=
}

# cleanup: everything this script changed, in reverse.  Safe to repeat.
cleanup()
{
	restorePins
	for m in $ours; do
		unloadMod "$m"
	done
	[ "$kenvSet" -eq 0 ] || kenv -u hw.rp1iic.speed > /dev/null 2>&1
	kenvSet=0
}
trap 'cleanup; [ "$cleanFail" -eq 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# setPins: remember and set the I2C1 pins; checks the function names.
setPins()
{
	for u in 0 1 2 3; do
		if sysctl -n "dev.gpio.$u.pin.2.func" > /dev/null 2>&1; then
			gpioUnit=$u
			break
		fi
	done
	[ -n "$gpioUnit" ] || { echo "iiccheck: no gpio unit with pin functions"; exit 1; }
	for p in $pins; do
		pinSaved="$pinSaved $p:$(sysctl -n "dev.gpio.$gpioUnit.pin.$p.func")"
		sysctl "dev.gpio.$gpioUnit.pin.$p.func=3" > /dev/null ||
		    { echo "iiccheck: cannot set GPIO$p to function 3"; exit 1; }
	done
	[ "$(sysctl -n "dev.gpio.$gpioUnit.pin.2.funcname")" = I2C1_SDA ] &&
	    [ "$(sysctl -n "dev.gpio.$gpioUnit.pin.3.funcname")" = I2C1_SCL ] ||
	    { echo "iiccheck: GPIO2 and 3 are not I2C1_SDA and I2C1_SCL"; exit 1; }
}

# findIic: sets iicDev to the /dev/iicN of the controller described as I2C1.
findIic()
{
	iicDev='' unit=''
	for u in 0 1 2 3 4 5 6; do
		case "$(sysctl -n "dev.ig4iic.$u.%desc" 2>/dev/null)" in
		"RP1 I2C1 "*)	unit=$u; break ;;
		esac
	done
	[ -n "$unit" ] || return 1
	for k in 0 1 2 3 4 5 6; do
		[ "$(sysctl -n "dev.iicbus.$k.%parent" 2>/dev/null)" = "ig4iic$unit" ] &&
		    { iicDev=/dev/iic$k; return 0; }
	done
	return 1
}

# scanOnce: the addresses `i2c -s` found, as one line of lower-case hex.
scanOnce()
{
	i2c -f "$iicDev" -s 2>/dev/null | sed -n 's/^Scanning I2C devices on [^:]*: *//p' |
	    tr '[:upper:]' '[:lower:]' | tr -s ' \t' ' ' | sed 's/^ //;s/ $//'
}

# nowMs: milliseconds; whole seconds on a date(1) without %N (slack 1000).
slack=0
case "$(date +%s%N)" in *[!0-9]*) slack=1000 ;; esac
nowMs()
{
	if [ "$slack" -eq 0 ]; then
		echo $(($(date +%s%N) / 1000000))
	else
		echo $(($(date +%s) * 1000))
	fi
}

# runSpeed hz: the checks at one bus speed.
runSpeed()
{
	hz=$1
	echo "== hw.rp1iic.speed=$hz"
	kenv "hw.rp1iic.speed=$hz" > /dev/null && kenvSet=1
	for m in $loadOrder; do
		loadMod "$m" || { echo "iiccheck: kldload $m failed"; exit 1; }
	done
	[ -n "$pinSaved" ] || setPins
	findIic || { echo "iiccheck: no iicbus of I2C1 found"; exit 1; }
	irqBefore=$(sysctl -n "dev.rp1.0.intr.$vector.count")
	i=0 good=0
	while [ "$i" -lt 100 ]; do
		found=$(scanOnce)
		if [ "$found" = "$addrHex" ]; then
			good=$((good + 1))
		elif [ "$i" -eq 0 ] && [ -z "$found" ]; then
			echo "no device at $addr: wiring?"
			exit 1
		fi
		i=$((i + 1))
	done
	echo "scans listing only $addr: $good of 100"
	[ "$good" -eq 100 ] || bad "scan at $hz Hz"
	off=''
	# shellcheck disable=SC2086  # $off is "-o reg" or nothing
	if [ -n "$reg" ]; then
		off="-o $reg"
		i=0 good=0
		while [ "$i" -lt "$reads" ]; do
			[ "$(normHex "$(i2c -f "$iicDev" -a "$addr" -d r $off -c 1 2>/dev/null)")" = "$valHex" ] &&
			    good=$((good + 1))
			i=$((i + 1))
		done
		echo "reads of $reg equal to $val: $good of $reads"
		[ "$good" -eq "$reads" ] || bad "register reads at $hz Hz"
	fi
	# shellcheck disable=SC2086
	if i2c -f "$iicDev" -a "$addr" -d r $off -c 256 > /dev/null 2>&1; then
		t0=$(nowMs)
		i=0
		while [ "$i" -lt 100 ]; do
			i2c -f "$iicDev" -a "$addr" -d r $off -c 256 > /dev/null 2>&1
			i=$((i + 1))
		done
		ms=$(($(nowMs) - t0))
		bound=$((100 * 256 * 9 * 1000 / hz))
		echo "100 reads of 256 bytes: $ms ms, bound $bound ms"
		[ $((ms + slack)) -ge "$bound" ] || bad "long reads faster than $hz Hz allows: clk_sys slower than assumed"
	else
		echo "256-byte read: the device refuses it, skipped"
	fi
	delta=$(($(sysctl -n "dev.rp1.0.intr.$vector.count") - irqBefore))
	echo "interrupts on vector $vector: +$delta"
	[ "$delta" -gt 0 ] || bad "no interrupts while the bus works at $hz Hz"
	unloadMod rp1iic
	kenv -u hw.rp1iic.speed > /dev/null 2>&1
	kenvSet=0
}

runSpeed 100000
runSpeed 400000
cleanup
[ "$cleanFail" -eq 0 ] || status=1
[ "$status" -eq 0 ] && echo "iiccheck: PASS" || echo "iiccheck: FAIL"
exit "$status"
