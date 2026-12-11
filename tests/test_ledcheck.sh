#!/bin/sh
# Host test of tools/ledcheck.sh: the real script runs against fake kenv,
# kldload, kldunload, kldstat, gpioctl, dmesg, sysctl and sleep commands
# placed first in PATH, with LEDDIR and GPIOCDIR pointing at temp
# directories.  The stubs simulate the driver: kldload of rp1gpio reads
# the kenv file and creates the led devices (or a "refused" dmesg line),
# gpioctl derives the pin level from what was written to the device.
# State lives in $LK_STATE; environment variables steer the faults:
#
#   LK_PRE=<mod>          module already loaded at the start
#   LK_KENVPRE=1          an hw.rp1gpio.led.* kenv exists at the start
#   LK_FAILLOAD=<mod>[:<n>]  kldload of <mod> fails (only its n-th call)
#   LK_FAILUNLOAD=<mod>   kldunload of <mod> fails
#   LK_NOGPIOC=1          rp1gpio creates no /dev/gpioc0
#   LK_NOLED=1            no led device is created
#   LK_MKEXTRA=<name>     one more device appears next to the wanted one
#   LK_KEEPDEV=1          devices stay after the unload
#   LK_NOREFUSE=1         refusals are silent in dmesg
#   LK_STUCK=<0|1>        the pin reads that level always
#   LK_INITLOW=1          the pin reads 0 before the first write
#   LK_NOFLASH=1          f2 keeps the pin at one level
#   LK_LEVELDIFF=1        the bare pin reads differently once an LED ran
#   LK_LINEDIFF=1         the gpioctl -lv line differs once an LED ran
#   LK_NOPIN=1            gpioctl prints no level
#   LK_RPM=1              hw.rp1fan.rpm exists
#   LK_PANIC=1            a panic line appears when rp1gpio loads
#   LK_WRAP=1|2|3         dmesg ring: first line dropped, replaced (with a
#                         fault line), shrunk
#   LK_KILL=1             sleep sends SIGTERM to the script
#
#   sh tests/test_ledcheck.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/ledcheck.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tlk.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT
fail=0

bin=$tmp/bin drv=$tmp/driver
mkdir "$bin" "$drv"
for m in rp1 rp1gpio; do
	mkdir "$drv/$m"
	: > "$drv/$m/$m.ko"
done

cat > "$bin/kenv" <<'STUB'
#!/bin/sh
f=$LK_STATE/kenv
case "${1:-}" in
"")	cat "$f" ;;
-u)	grep -v "^$2=" "$f" > "$f.new" || true; mv "$f.new" "$f" ;;
*)	n=${1%%=*}
	grep -v "^$n=" "$f" > "$f.new" || true; mv "$f.new" "$f"
	echo "$n=\"${1#*=}\"" >> "$f" ;;
esac
STUB
cat > "$bin/kldload" <<'STUB'
#!/bin/sh
m=$(basename "$1" .ko)
echo "kldload $m" >> "$LK_STATE/calls"
n=$(grep -c "^kldload $m\$" "$LK_STATE/calls")
case "${LK_FAILLOAD:-}" in
"$m"|"$m:$n") echo "kldload: can't load $m" >&2; exit 1 ;;
esac
echo "$m" >> "$LK_STATE/loaded"
[ "$m" = rp1gpio ] || exit 0
[ "${LK_NOGPIOC:-0}" = 1 ] || : > "$GPIOCDIR/gpioc0"
[ "${LK_PANIC:-0}" = 1 ] && echo "panic: test" >> "$LK_STATE/dmesgNew"
kv() { sed -n "s/^$1=\"\(.*\)\"\$/\1/p" "$LK_STATE/kenv"; }
refuse() { [ "${LK_NOREFUSE:-0}" = 1 ] || echo "rp1gpio0: LED $1 refused" >> "$LK_STATE/dmesgNew"; }
valid() { case "$1" in *[!0-9]*) return 1 ;; esac; [ "$1" -le 53 ] && [ "$1" -ne 45 ]; }
mk()
{
	: > "$LK_STATE/everLed"
	[ "${LK_NOLED:-0}" = 1 ] && return 0
	echo "$1 $2 $3" >> "$LK_STATE/ledinfo"
	: > "$LEDDIR/$1"
}
[ -n "${LK_MKEXTRA:-}" ] && : > "$LEDDIR/$LK_MKEXTRA"
taken=" "
p=$(kv hw.rp1gpio.led.pin)
if [ -n "$p" ]; then
	if valid "$p"; then taken="$taken$p "; mk "gpio$p" "$p" 0; else refuse gpio; fi
fi
for s in pwr act; do
	p=$(kv "hw.rp1gpio.led.$s.pin")
	i=$(kv "hw.rp1gpio.led.$s.invert")
	i=${i:-0}
	[ -n "$p" ] || continue
	if ! valid "$p" || { [ "$i" != 0 ] && [ "$i" != 1 ]; }; then
		refuse "$s"
	else
		case "$taken" in
		*" $p "*)	refuse "$s" ;;
		*)	taken="$taken$p "; mk "$s" "$p" "$i" ;;
		esac
	fi
done
exit 0
STUB
cat > "$bin/kldunload" <<'STUB'
#!/bin/sh
echo "kldunload $1" >> "$LK_STATE/calls"
[ "${LK_FAILUNLOAD:-}" = "$1" ] && { echo "kldunload: can't unload $1" >&2; exit 1; }
grep -v "^$1\$" "$LK_STATE/loaded" > "$LK_STATE/loaded.new" || true
mv "$LK_STATE/loaded.new" "$LK_STATE/loaded"
if [ "$1" = rp1gpio ]; then
	rm -f "${GPIOCDIR:?}/gpioc0"
	: > "$LK_STATE/ledinfo"
	[ "${LK_KEEPDEV:-0}" = 1 ] || rm -f "${LEDDIR:?}"/*
fi
exit 0
STUB
cat > "$bin/kldstat" <<'STUB'
#!/bin/sh
# only: kldstat -q -n <name>.ko
grep -qx "$(basename "$3" .ko)" "$LK_STATE/loaded"
STUB
cat > "$bin/gpioctl" <<'STUB'
#!/bin/sh
# gpioctl -f <dev> -lv   or   gpioctl -f <dev> <pin>
if [ "$3" = -lv ]; then
	echo "pin 29:	1	GPIO29<IN>"
	t=IN
	[ "${LK_LINEDIFF:-0}" = 1 ] && [ -e "$LK_STATE/everLed" ] && t=OUT
	echo "pin 30:	0	GPIO30<$t>"
	echo "pin 31:	0	GPIO31<IN>"
	exit 0
fi
[ "${LK_NOPIN:-0}" = 1 ] && exit 0
[ -n "${LK_STUCK:-}" ] && { echo "$LK_STUCK"; exit 0; }
info=$(grep " $3 " "$LK_STATE/ledinfo" | head -n 1) || info=""
if [ -z "$info" ]; then
	l=0
	[ "${LK_LEVELDIFF:-0}" = 1 ] && [ -e "$LK_STATE/everLed" ] && l=1
	echo "$l"
	exit 0
fi
set -- $info
inv=$3
case "$(cat "$LEDDIR/$1")" in
1)	echo $((1 - inv)) ;;
0)	echo "$inv" ;;
f2)	t=$(cat "$LK_STATE/toggle" 2>/dev/null || echo 0)
	[ "${LK_NOFLASH:-0}" = 1 ] || t=$((1 - t))
	echo "$t" > "$LK_STATE/toggle"
	echo "$t" ;;
*)	[ "${LK_INITLOW:-0}" = 1 ] && echo 0 || echo "$inv" ;;
esac
STUB
cat > "$bin/dmesg" <<'STUB'
#!/bin/sh
echo x >> "$LK_STATE/dmesgCalls"
later=0
[ "$(wc -l < "$LK_STATE/dmesgCalls")" -gt 1 ] && later=1
case "${LK_WRAP:-}$later" in
11)	echo B; echo C ;;
21)	echo X; echo "Y fault"; echo Z ;;
31)	echo C ;;
*)	echo A; echo B; echo C ;;
esac
cat "$LK_STATE/dmesgNew"
exit 0
STUB
cat > "$bin/sysctl" <<'STUB'
#!/bin/sh
[ "${LK_RPM:-0}" = 1 ] && { echo 2400; exit 0; }
exit 1
STUB
cat > "$bin/sleep" <<'STUB'
#!/bin/sh
[ "${LK_KILL:-0}" = 1 ] && kill -TERM "$PPID"
exit 0
STUB
chmod +x "$bin"/*

# run <args...>: fresh state, runs the tool; sets out and rc.  The LK_*
# variables are taken from the caller's environment.
run() {
	LK_STATE=$tmp/state LEDDIR=$tmp/led GPIOCDIR=$tmp/dev
	export LK_STATE LEDDIR GPIOCDIR
	rm -rf "${LK_STATE:?}" "${LEDDIR:?}" "${GPIOCDIR:?}"
	mkdir "$LK_STATE" "$LEDDIR" "$GPIOCDIR"
	: > "$LK_STATE/calls"; : > "$LK_STATE/loaded"; : > "$LK_STATE/kenv"
	: > "$LK_STATE/ledinfo"; : > "$LK_STATE/dmesgNew"
	[ -z "${LK_PRE:-}" ] || echo "$LK_PRE" > "$LK_STATE/loaded"
	[ "${LK_KENVPRE:-0}" = 1 ] && echo 'hw.rp1gpio.led.pwr.pin="30"' > "$LK_STATE/kenv"
	rc=0
	out=$(PATH="$bin:$PATH" sh "$tool" "$@" 2>&1) || rc=$?
}

# check <name> <want rc> [<line that must be in the output>...]
check() {
	name=$1 want=$2
	shift 2
	ok=1
	[ "$rc" -eq "$want" ] || { ok=0; echo "     rc $rc, want $want"; }
	for line in "$@"; do
		printf '%s\n' "$out" | grep -qF -- "$line" ||
		    { ok=0; echo "     missing: $line"; }
	done
	if [ $ok -eq 1 ]; then
		echo "ok   $name"
	else
		echo "FAIL $name"
		printf '%s\n' "$out" | sed 's/^/     | /'
		fail=1
	fi
}

# clean <name>: nothing left behind (kenv, modules, devices).
clean() {
	if [ ! -s "$LK_STATE/kenv" ] && [ ! -s "$LK_STATE/loaded" ] &&
	    [ -z "$(ls "$LEDDIR")" ]; then
		echo "ok   $1: kenv removed, modules unloaded"
	else
		echo "FAIL $1: left behind"; cat "$LK_STATE/kenv" "$LK_STATE/loaded"
		fail=1
	fi
}

unset LK_PRE LK_KENVPRE LK_FAILLOAD LK_FAILUNLOAD LK_NOGPIOC LK_NOLED LK_MKEXTRA \
    LK_KEEPDEV LK_NOREFUSE LK_STUCK LK_INITLOW LK_NOFLASH LK_LEVELDIFF LK_LINEDIFF \
    LK_NOPIN LK_RPM LK_PANIC LK_WRAP LK_KILL

run "$drv"
check "full pass, default pin 30" 0 "ledcheck: 47 passed, 0 failed" \
    "PASS: pwr: f2 changes the level" "PASS: pwr inverted: level 1 (off) before any write" \
    "PASS: pwr and act on one pin: act is absent" \
    "PASS: led.pin and pwr on one pin: pwr is absent" \
    "PASS: end state: level is the baseline's (0)"
clean "pass"
case "$out" in
*"fan rpm"*)	echo "FAIL rpm printed without the sysctl"; fail=1 ;;
*)	echo "ok   no rpm line without the sysctl" ;;
esac

# Order: rp1 first in, rp1gpio first out.
got=$(tr ' ' ':' < "$tmp/state/calls" | tr '\n' ' ' | cut -d' ' -f1-4)
[ "$got" = "kldload:rp1 kldload:rp1gpio kldunload:rp1gpio kldunload:rp1" ] &&
    echo "ok   load order and reverse unload order" ||
    { echo "FAIL order: $got"; fail=1; }

LK_RPM=1 run -p 31 "$drv"
check "pin 31, fan rpm printed before and after" 0 "fan rpm before: 2400" \
    "fan rpm after: 2400" "0 failed"
LK_RPM=1 run -f -p 34 "$drv"
check "-f lets pin 34 through" 0 "0 failed"

# Failing branches.
LK_STUCK=0 run "$drv";		check "level stuck at 0" 1 "FAIL: pwr: echo 1 gives level 1" "FAIL: pwr: f2 changes the level"
LK_STUCK=1 run "$drv";		check "level stuck at 1" 1 "FAIL: pwr: echo 0 gives level 0"
LK_INITLOW=1 run "$drv";	check "inverted LED not off after load" 1 "FAIL: pwr inverted: level 1 (off) before any write"
LK_NOFLASH=1 run "$drv";	check "f2 shows one level only" 1 "FAIL: pwr: f2 changes the level"
LK_NOLED=1 run "$drv";		check "no device created" 1 "FAIL: pwr: /dev/led/pwr exists" "FAIL: act: /dev/led/act exists"
LK_MKEXTRA=act run "$drv";	check "act device next to pwr" 1 "FAIL: pwr: act is absent"
LK_MKEXTRA=gpio30 run "$drv";	check "gpio30 device next to pwr" 1 "FAIL: pwr: gpio30 is absent"
LK_KEEPDEV=1 run "$drv";	check "device stays after unload" 1 "FAIL: pwr: device is gone after unload"
LK_NOREFUSE=1 run "$drv";	check "refusal without dmesg line" 1 "FAIL: pwr on pin 45: dmesg says refused"
LK_NOPIN=1 run "$drv";		check "gpioctl prints no level" 1 "FAIL: baseline level is readable"
LK_LEVELDIFF=1 run "$drv";	check "end level differs from baseline" 1 "FAIL: end state: level is the baseline's (0)"
LK_LINEDIFF=1 run "$drv";	check "gpioctl line differs from baseline" 1 "FAIL: end state: gpioctl line is the baseline's"
LK_PANIC=1 run "$drv";		check "panic line in dmesg" 1 "FAIL: no panic or fault in the kernel messages ("
LK_FAILUNLOAD=rp1gpio run "$drv"
check "kldunload fails" 1 "FAIL: baseline: unload"

# Trap: a fatal failure still removes the kenv and unloads the modules.
LK_FAILLOAD=rp1gpio:2 run "$drv"
check "step 2 load fails, run stops" 1 "FAIL: pwr: load"
clean "load failure"
LK_FAILLOAD=rp1gpio:1 run "$drv"
check "baseline load fails" 1 "FAIL: baseline: load" "ledcheck: 0 passed, 1 failed"
clean "baseline load failure"
LK_FAILLOAD=rp1gpio:10 run "$drv"
check "end state load fails" 1 "FAIL: end state: load"
clean "end state load failure"
LK_NOGPIOC=1 run "$drv"
check "no gpioc device" 1 "FAIL: baseline: load"
clean "no gpioc"
LK_KILL=1 run "$drv"
check "SIGTERM mid-run" 1
clean "SIGTERM"

# The message buffer is a ring.
LK_WRAP=1 run "$drv";	check "dmesg first line dropped" 0 "0 failed"
LK_WRAP=3 run "$drv";	check "dmesg shrunk" 0 "0 failed"
LK_WRAP=2 run "$drv";	check "dmesg replaced, fault in it" 1 "FAIL: no panic or fault in the kernel messages ("
LK_WRAP=1 LK_PANIC=1 run "$drv"
check "dmesg wrapped, panic in the new lines" 1 "FAIL: no panic or fault"

# Refusals to start.
LK_PRE=rp1 run "$drv";		check "rp1 already loaded" 1 "rp1 is already loaded"
LK_PRE=rp1gpio run "$drv";	check "rp1gpio already loaded" 1 "rp1gpio is already loaded"
LK_KENVPRE=1 run "$drv";	check "led kenv already set" 1 "kenv is set"
[ ! -s "$tmp/state/calls" ] && echo "ok   refusal to start loads nothing" ||
    { echo "FAIL a refused start loaded modules"; fail=1; }

# Bad usage: exit 2 before anything is loaded.
run -p 45 "$drv";	check "usage: fan pin" 2 "pin 45 is the fan"
run -f -p 45 "$drv";	check "usage: fan pin even with -f" 2 "pin 45 is the fan"
run -p 28 "$drv";	check "usage: firmware pin without -f" 2 "-f to use it"
run -p 54 "$drv";	check "usage: pin 54" 2 "usage:"
run -p abc "$drv";	check "usage: pin abc" 2 "usage:"
run -p 030 "$drv";	check "usage: leading zero" 2 "usage:"
run -p "" "$drv";	check "usage: empty pin" 2 "usage:"
run -z "$drv";		check "usage: unknown flag" 2 "usage:"
run "$drv" "$drv";	check "usage: two directories" 2 "usage:"
[ ! -s "$tmp/state/calls" ] && echo "ok   bad usage loads nothing" ||
    { echo "FAIL bad usage loaded modules"; fail=1; }
rm "$drv/rp1gpio/rp1gpio.ko"
run "$drv";		check "usage: missing .ko" 2 "no $drv/rp1gpio/rp1gpio.ko"

[ $fail -eq 0 ] && echo "test_ledcheck: all passed"
exit $fail
