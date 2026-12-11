#!/bin/sh
# Host test of tools/iiccheck.sh: the real script runs against fake
# kldload, kldunload, kldstat, kenv, sysctl, i2c and date commands placed
# first in PATH.  State lives in $II_STATE (loaded modules, kenv, pin
# functions, interrupt counter, a virtual clock in ms) and is steered by
# environment variables:
#
#   II_PRELOAD="rp1 iic"   modules already loaded (kldstat -n) before the run
#   II_FAILLOAD=<mod>      kldload of <mod> fails
#   II_FAILUNLOAD=<mod>    kldunload of <mod> fails
#   II_NODEV=1             scans find nothing;  II_EXTRA=1 a second device
#   II_FLAKY=<n>           the n-th scan finds nothing
#   II_VALUE=<text>        what a register read prints (default f0)
#   II_BADREAD=<n>         the n-th register read prints 00
#   II_NOINTR=1            the interrupt counter stays put
#   II_READMS=<ms>         virtual time of one 256-byte read (default 40)
#   II_NOLONG=1            the 256-byte read fails
#   II_NOFRAC=1            date(1) has no %N
#   II_NOGPIO, II_FAILSET, II_BADFUNC, II_NODESC, II_NOBUS   sysctl faults
#   II_TERM=1              the third scan sends SIGTERM to the script
#
#   sh tests/test_iiccheck.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/iiccheck.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tic.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0

bin=$tmp/bin drv=$tmp/driver
mkdir "$bin" "$drv"
for m in rp1 rp1gpio rp1iic; do
	mkdir "$drv/$m"
	: > "$drv/$m/$m.ko"
done

cat > "$bin/kldload" <<'STUB'
#!/bin/sh
m=$(basename "$1" .ko)
echo "kldload $m" >> "$II_STATE/calls"
[ "${II_FAILLOAD:-}" = "$m" ] && { echo "kldload: can't load $m" >&2; exit 1; }
echo "$m" >> "$II_STATE/loaded"
STUB
cat > "$bin/kldunload" <<'STUB'
#!/bin/sh
echo "kldunload $1" >> "$II_STATE/calls"
[ "${II_FAILUNLOAD:-}" = "$1" ] && { echo "kldunload: can't unload $1" >&2; exit 1; }
grep -v "^$1\$" "$II_STATE/loaded" > "$II_STATE/loaded.new" || true
mv "$II_STATE/loaded.new" "$II_STATE/loaded"
STUB
cat > "$bin/kldstat" <<'STUB'
#!/bin/sh
m=${3%.ko}
grep -qx "$m" "$II_STATE/loaded" && exit 0
for p in ${II_PRELOAD:-}; do [ "$p" = "$m" ] && exit 0; done
exit 1
STUB
cat > "$bin/kenv" <<'STUB'
#!/bin/sh
if [ "$1" = -u ]; then : > "$II_STATE/kenv"; else echo "$1" > "$II_STATE/kenv"; fi
STUB
cat > "$bin/sysctl" <<'STUB'
#!/bin/sh
loaded() { grep -qx "$1" "$II_STATE/loaded"; }
case "$1" in
-n)	name=$2 ;;
*=*)	n=${1%%=*} v=${1#*=}
	[ "${II_FAILSET:-0}" = 1 ] && exit 1
	p=${n#dev.gpio.0.pin.}; echo "$v" > "$II_STATE/pin${p%%.*}"; exit 0 ;;
esac
case "$name" in
dev.gpio.*)
	[ "${II_NOGPIO:-0}" = 1 ] && exit 1
	u=${name#dev.gpio.}; u=${u%%.*}; [ "$u" = 0 ] || exit 1
	p=${name#dev.gpio.0.pin.}; p=${p%%.*}; v=$(cat "$II_STATE/pin$p")
	case "$name" in
	*.func)	echo "$v" ;;
	*.funcname)	if [ "$v" = 3 ] && [ "${II_BADFUNC:-0}" != 1 ]; then
			[ "$p" = 2 ] && echo I2C1_SDA || echo I2C1_SCL
		else echo SPI0_SCLK; fi ;;
	esac ;;
dev.ig4iic.*.%desc)
	loaded rp1iic && [ "${II_NODESC:-0}" != 1 ] || exit 1
	u=${name#dev.ig4iic.}; echo "RP1 I2C${u%%.*} (DesignWare)" ;;
dev.iicbus.*.%parent)
	loaded rp1iic && [ "${II_NOBUS:-0}" != 1 ] || exit 1
	u=${name#dev.iicbus.}; echo "ig4iic${u%%.*}" ;;
dev.rp1.0.intr.8.count)	cat "$II_STATE/irq" ;;
*)	exit 1 ;;
esac
STUB
cat > "$bin/i2c" <<'STUB'
#!/bin/sh
dev= mode=
while [ $# -gt 0 ]; do
	case "$1" in
	-f)	dev=$2; shift ;;
	-s)	mode=scan ;;
	-c)	[ "$2" = 256 ] && mode=long || mode=read; shift ;;
	esac
	shift
done
[ "${II_NOINTR:-0}" = 1 ] || echo $(($(cat "$II_STATE/irq") + 1)) > "$II_STATE/irq"
n=$(($(cat "$II_STATE/n$mode") + 1)); echo "$n" > "$II_STATE/n$mode"
case "$mode" in
scan)	echo "Hardware may not support START/STOP scanning" >&2
	[ "${II_TERM:-0}" = 1 ] && [ "$n" = 3 ] && pkill -TERM -f "sh $II_TOOL"
	found="27"
	[ "${II_EXTRA:-0}" = 1 ] && found="27 50"
	{ [ "${II_NODEV:-0}" = 1 ] || [ "${II_FLAKY:-0}" = "$n" ]; } && found=
	echo "Scanning I2C devices on $dev: $found" ;;
read)	[ "${II_BADREAD:-0}" = "$n" ] && echo 00 || echo "${II_VALUE:-f0}" ;;
long)	[ "${II_NOLONG:-0}" = 1 ] && exit 1
	echo $(($(cat "$II_STATE/clock") + ${II_READMS:-40})) > "$II_STATE/clock" ;;
esac
STUB
cat > "$bin/date" <<'STUB'
#!/bin/sh
ms=$(cat "$II_STATE/clock")
case "$1" in
+%s%N)	[ "${II_NOFRAC:-0}" = 1 ] && echo "$((ms / 1000))N" || echo "${ms}000000" ;;
+%s)	echo $((ms / 1000)) ;;
esac
STUB
chmod +x "$bin"/*

# run <args...>: fresh state (pins 4 and 5 as found), runs the tool.
run() {
	II_STATE=$tmp/state II_TOOL=$tool
	export II_STATE II_TOOL
	rm -rf "$II_STATE"
	mkdir "$II_STATE"
	: > "$II_STATE/calls"; : > "$II_STATE/loaded"; : > "$II_STATE/kenv"
	echo 4 > "$II_STATE/pin2"; echo 5 > "$II_STATE/pin3"
	echo 100 > "$II_STATE/irq"; echo 1700000000000 > "$II_STATE/clock"
	echo 0 > "$II_STATE/nscan"; echo 0 > "$II_STATE/nread"; echo 0 > "$II_STATE/nlong"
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

# clean <name> [loaded...]: nothing of ours left; pins and kenv as found.
clean() {
	name=$1
	shift
	left=$(tr '\n' ' ' < "$tmp/state/loaded")
	if [ "$left" = "$* " ] || { [ $# -eq 0 ] && [ -z "$left" ]; }; then
		if [ "$(cat "$tmp/state/pin2")$(cat "$tmp/state/pin3")" = 45 ] &&
		    [ ! -s "$tmp/state/kenv" ]; then
			echo "ok   $name: cleaned up"
			return
		fi
		echo "FAIL $name: pins or kenv not restored"
	else
		echo "FAIL $name: left loaded '$left'"
	fi
	fail=1
}

unset II_PRELOAD II_FAILLOAD II_FAILUNLOAD II_NODEV II_EXTRA II_FLAKY II_VALUE \
    II_BADREAD II_NOINTR II_READMS II_NOLONG II_NOFRAC II_NOGPIO II_FAILSET \
    II_BADFUNC II_NODESC II_NOBUS II_TERM

II_VALUE=0xF0 run -a 0x27 -o 0x00 -v f0 -n 20 "$drv"
check "pass with register reads" 0 "== hw.rp1iic.speed=100000" \
    "== hw.rp1iic.speed=400000" "scans listing only 0x27: 100 of 100" \
    "reads of 0x00 equal to f0: 20 of 20" \
    "100 reads of 256 bytes: 4000 ms, bound 2304 ms" "bound 576 ms" \
    "interrupts on vector 8: +" "iiccheck: PASS"
clean "pass"
got=$(grep -c '^kldload rp1iic$' "$tmp/state/calls")
[ "$got" -eq 2 ] && echo "ok   rp1iic loaded once per speed" ||
    { echo "FAIL rp1iic loaded $got times"; fail=1; }
[ "$(head -4 "$tmp/state/calls" | tr '\n' ' ')" = \
    "kldload rp1 kldload rp1gpio kldload rp1iic kldload iic " ] &&
    echo "ok   load order" || { echo "FAIL load order"; fail=1; }
unset II_VALUE

run -a 39 "$drv"
check "pass without -o, decimal address" 0 "scans listing only 39: 100 of 100" \
    "iiccheck: PASS"
II_NOFRAC=1 II_READMS=25 run -a 0x27 "$drv"
check "pass with a clock in whole seconds" 0 "iiccheck: PASS"
unset II_NOFRAC II_READMS
II_NOLONG=1 run -a 0x27 "$drv"
check "256-byte read refused: skipped" 0 "the device refuses it, skipped" \
    "iiccheck: PASS"
unset II_NOLONG

II_PRELOAD="rp1 rp1gpio iic" run -a 0x27 "$drv"
check "modules already there are not touched" 0 "iiccheck: PASS"
grep -q 'kldunload rp1$' "$tmp/state/calls" &&
    { echo "FAIL unloaded a module it did not load"; fail=1; } ||
    echo "ok   only own modules unloaded"
unset II_PRELOAD

II_NODEV=1 run -a 0x27 "$drv"
check "no device: wiring" 1 "no device at 0x27: wiring?"
clean "no device"
II_FLAKY=5 run -a 0x27 "$drv"
check "one scan empty" 1 "scans listing only 0x27: 99 of 100" "iiccheck: FAIL"
II_EXTRA=1 run -a 0x27 "$drv"
check "a second device on the bus" 1 "scans listing only 0x27: 0 of 100"
unset II_EXTRA II_FLAKY

II_BADREAD=3 run -a 0x27 -o 0 -v f0 -n 20 "$drv"
check "one wrong register value" 1 "reads of 0 equal to f0: 19 of 20" \
    "FAIL: register reads"
II_NOINTR=1 run -a 0x27 "$drv"
check "interrupt counter does not rise" 1 "interrupts on vector 8: +0" \
    "FAIL: no interrupts"
II_READMS=3 run -a 0x27 "$drv"
check "256-byte reads below the bound" 1 "bound 2304 ms" "FAIL: long reads faster"
unset II_NOINTR II_READMS

II_NOGPIO=1 run -a 0x27 "$drv";	check "no gpio unit" 1 "no gpio unit"
clean "no gpio"
II_FAILSET=1 run -a 0x27 "$drv";	check "pin function refused" 1 "cannot set GPIO2"
II_BADFUNC=1 run -a 0x27 "$drv";	check "pins not I2C1" 1 "are not I2C1_SDA"
clean "bad function name" 
II_NODESC=1 run -a 0x27 "$drv";	check "I2C1 not found" 1 "no iicbus of I2C1"
II_NOBUS=1 run -a 0x27 "$drv";	check "no iicbus" 1 "no iicbus of I2C1"
II_FAILLOAD=rp1gpio run -a 0x27 "$drv"
check "kldload failure" 1 "kldload rp1gpio failed"
clean "kldload failure"
II_FAILUNLOAD=rp1iic run -a 0x27 "$drv"
check "kldunload failure" 1 "kldunload rp1iic failed" "iiccheck: FAIL"
unset II_NOGPIO II_FAILSET II_BADFUNC II_NODESC II_NOBUS II_FAILLOAD II_FAILUNLOAD

II_TERM=1 run -a 0x27 -o 0 -v f0 "$drv"
check "SIGTERM mid-run" 1
clean "SIGTERM"
unset II_TERM

II_PRELOAD=rp1iic run -a 0x27 "$drv"
check "rp1iic already loaded" 2 "rp1iic is already loaded"
unset II_PRELOAD
run "$drv";				check "usage: no -a" 2 "usage:"
run -a zz "$drv";			check "usage: bad address" 2 "usage:"
run -a 27 -o 0 "$drv";			check "usage: -o without -v" 2 "usage:"
run -a 27 -v f0 "$drv";			check "usage: -v without -o" 2 "usage:"
run -a 27 -n 0 "$drv";			check "usage: -n 0" 2 "usage:"
run -a 27 -n abc "$drv";		check "usage: -n abc" 2 "usage:"
run -z -a 27 "$drv";			check "usage: unknown flag" 2 "usage:"
run -a 27 "$drv" "$drv";		check "usage: two directories" 2 "usage:"
rm "$drv/rp1iic/rp1iic.ko"
run -a 27 "$drv";			check "usage: missing .ko" 2 "no $drv/rp1iic/rp1iic.ko"
: > "$drv/rp1iic/rp1iic.ko"
[ ! -s "$tmp/state/calls" ] && echo "ok   bad usage loads nothing" ||
    { echo "FAIL bad usage loaded modules"; fail=1; }

[ $fail -eq 0 ] && echo "test_iiccheck: all passed"
exit $fail
