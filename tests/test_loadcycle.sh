#!/bin/sh
# Host test of tools/loadcycle.sh: the real script runs against fake
# kldload, kldunload, kldstat, devinfo, dmesg and sysctl commands placed
# first in PATH.  The stubs keep their state in $LC_STATE and are steered
# by environment variables:
#
#   LC_FAILLOAD=<mod>[:<n>]   kldload of <mod> fails (only its n-th call)
#   LC_FAILUNLOAD=<mod>       kldunload of <mod> fails, module stays loaded
#   LC_ATTACH=1               sysctl dev.rp1.0.%desc works while rp1 is loaded
#   LC_PRELOADED=1            kldstat -n rp1.ko says rp1 is loaded
#   LC_DEVINFO_DIFF=1         devinfo differs after the first call
#   LC_PANIC=1                dmesg gains a "panic" line after the first call
#   LC_EXTRA=1                kldstat always lists resident rp1fan.ko and cywfm.ko
#   LC_DMESG=<mode>           dmesg text before/after the run (see the stub):
#                             wrappanic, wrapclean, oldError, wrapall
#
#   sh tests/test_loadcycle.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/loadcycle.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tlc.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
loadOrder="rp1 rp1gpio rp1uart rp1spi rp1iic rp1pwm rp1eth"

bin=$tmp/bin drv=$tmp/driver
mkdir "$bin" "$drv"
for m in $loadOrder; do
	mkdir "$drv/$m"
	: > "$drv/$m/$m.ko"
done

cat > "$bin/kldload" <<'STUB'
#!/bin/sh
m=$(basename "$1" .ko)
echo "kldload $m" >> "$LC_STATE/calls"
n=$(grep -c "^kldload $m\$" "$LC_STATE/calls")
case "${LC_FAILLOAD:-}" in
"$m"|"$m:$n") echo "kldload: can't load $m" >&2; exit 1 ;;
esac
echo "$m" >> "$LC_STATE/loaded"
STUB
cat > "$bin/kldunload" <<'STUB'
#!/bin/sh
echo "kldunload $1" >> "$LC_STATE/calls"
[ "${LC_FAILUNLOAD:-}" = "$1" ] && { echo "kldunload: can't unload $1" >&2; exit 1; }
grep -v "^$1\$" "$LC_STATE/loaded" > "$LC_STATE/loaded.new" || true
mv "$LC_STATE/loaded.new" "$LC_STATE/loaded"
STUB
cat > "$bin/kldstat" <<'STUB'
#!/bin/sh
if [ "${1:-}" = "-q" ]; then
	[ "${LC_PRELOADED:-0}" = 1 ] && [ "$3" = rp1.ko ] && exit 0
	[ "${LC_EXTRA:-0}" = 1 ] && { [ "$3" = rp1fan.ko ] || [ "$3" = cywfm.ko ]; } && exit 0
	exit 1
fi
echo "Id Refs Address                Size Name"
echo " 1   12 0xffff000000000000  1c00000 kernel"
i=2
while read -r m; do
	echo " $i    1 0xffff000001000000     1000 $m.ko"
	i=$((i + 1))
done < "$LC_STATE/loaded"
if [ "${LC_EXTRA:-0}" = 1 ]; then
	echo " $i    1 0xffff000002000000     1000 rp1fan.ko"
	echo " $((i + 1))    1 0xffff000003000000     1000 cywfm.ko"
fi
exit 0
STUB
cat > "$bin/devinfo" <<'STUB'
#!/bin/sh
echo x >> "$LC_STATE/devinfoCalls"
echo "nexus0"
echo "  acpi0"
[ "${LC_DEVINFO_DIFF:-0}" = 1 ] && [ "$(wc -l < "$LC_STATE/devinfoCalls")" -gt 1 ] &&
    echo "    rp1gpio0"
exit 0
STUB
cat > "$bin/dmesg" <<'STUB'
#!/bin/sh
echo x >> "$LC_STATE/dmesgCalls"
later=0
[ "$(wc -l < "$LC_STATE/dmesgCalls")" -gt 1 ] && later=1
case "${LC_DMESG:-}" in
wrappanic)	# ring full: first line dropped, one new line, same count
	if [ $later = 1 ]; then
		echo "boot line two"; echo "boot line three"
		echo "panic: wrapped"
	else
		echo "boot line one"; echo "boot line two"; echo "boot line three"
	fi
	exit 0 ;;
wrapclean)
	if [ $later = 1 ]; then
		echo "boot line two"; echo "boot line three"
		echo "usb0: attached"
	else
		echo "boot line one"; echo "boot line two"; echo "boot line three"
	fi
	exit 0 ;;
oldError)	# an error line that was there before the run, buffer grows
	echo "boot line one"; echo "usb0: error 5 (old)"; echo "boot line three"
	[ $later = 1 ] && echo "usb0: attached"
	exit 0 ;;
wrapall)	# everything old pushed out, new text has a fault
	if [ $later = 1 ]; then
		echo "new a"; echo "page fault: new"; echo "new c"
	else
		echo "boot line one"; echo "boot line two"; echo "boot line three"
	fi
	exit 0 ;;
esac
echo "boot line one"
echo "boot line two"
echo "boot line three"
[ "${LC_PANIC:-0}" = 1 ] && [ "$(wc -l < "$LC_STATE/dmesgCalls")" -gt 1 ] &&
    echo "panic: something broke"
exit 0
STUB
cat > "$bin/sysctl" <<'STUB'
#!/bin/sh
[ "${LC_ATTACH:-0}" = 1 ] && grep -qx rp1 "$LC_STATE/loaded"
STUB
chmod +x "$bin"/*

# run <args...>: fresh state, runs the tool; sets out and rc.  The
# LC_* variables are taken from the caller's environment.
run() {
	LC_STATE=$tmp/state
	export LC_STATE
	rm -rf "$LC_STATE"
	mkdir "$LC_STATE"
	: > "$LC_STATE/calls"
	: > "$LC_STATE/loaded"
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

unset LC_FAILLOAD LC_FAILUNLOAD LC_ATTACH LC_PRELOADED LC_DEVINFO_DIFF LC_PANIC \
    LC_EXTRA LC_DMESG

LC_ATTACH=1 run -n 3 "$drv"
check "pass, rp1 attaches every cycle" 0 "cycles: 3 of 3" \
    "rp1 attached: 3 of 3" "modules left loaded: 0" \
    "devinfo: same as before" \
    "kernel lines with panic, fault or error: 0" "loadcycle: PASS"
unset LC_ATTACH

run -n 2 -x "$drv"
check "-x passes when rp1 never attaches" 0 "rp1 attached: 0 of 2" \
    "loadcycle: PASS"

LC_ATTACH=1 run -n 2 -x "$drv"
check "-x fails when rp1 attaches" 1 "rp1 attached: 2 of 2" \
    "FAIL: rp1 attached on a board expected to have no RP1" "loadcycle: FAIL"
unset LC_ATTACH

# Order: load as listed, unload reversed, every cycle.
run -n 2 "$drv"
want=""
for c in 1 2; do
	for m in $loadOrder; do want="$want kldload:$m"; done
	for m in rp1eth rp1pwm rp1iic rp1spi rp1uart rp1gpio rp1; do
		want="$want kldunload:$m"
	done
done
got=$(tr ' ' ':' < "$tmp/state/calls" | tr '\n' ' ')
got=" ${got% }"
if [ "$got" = "$want" ]; then
	echo "ok   load order and reverse unload order, per cycle"
else
	echo "FAIL order: got '$got'"
	echo "          want '$want'"
	fail=1
fi

run "$drv"
nl=$(grep -c '^kldload ' "$tmp/state/calls")
nu=$(grep -c '^kldunload ' "$tmp/state/calls")
[ "$nl" -eq 140 ] && [ "$nu" -eq 140 ] && echo "ok   default is 20 cycles" ||
    { echo "FAIL default cycles: $nl loads, $nu unloads, want 140 each"; fail=1; }
check "default run output" 0 "cycles: 20 of 20"

LC_FAILLOAD=rp1uart:2 run -n 3 "$drv"
check "kldload failure in one cycle" 1 "cycle 2: kldload rp1uart failed" \
    "cycles: 2 of 3" "loadcycle: FAIL"

LC_FAILUNLOAD=rp1spi run -n 2 "$drv"
check "kldunload failure" 1 "cycle 1: kldunload rp1spi failed" \
    "cycles: 0 of 2" "loadcycle: FAIL"

# The failed unload leaves rp1spi loaded: counted as left behind.
LC_FAILUNLOAD=rp1spi run -n 1 "$drv"
check "module left loaded at the end" 1 "modules left loaded: 1"

LC_DEVINFO_DIFF=1 run -n 1 "$drv"
check "devinfo differs after the run" 1 "devinfo: differs" \
    "rp1gpio0" "loadcycle: FAIL"

LC_PANIC=1 run -n 1 "$drv"
check "panic line during the run" 1 \
    "kernel lines with panic, fault or error: 1" "loadcycle: FAIL"

# Resident modules of other projects must not count as ours.
LC_EXTRA=1 run -n 2 "$drv"
check "resident rp1fan.ko and cywfm.ko are not left-over modules" 0 \
    "modules left loaded: 0" "loadcycle: PASS"
LC_EXTRA=1 LC_FAILUNLOAD=rp1gpio run -n 1 "$drv"
check "left-over own module still counted next to rp1fan.ko" 1 \
    "modules left loaded: 1"
unset LC_EXTRA

# The message buffer is a ring: grown, wrapped, or replaced.
LC_PANIC=1 run -n 1 "$drv"
check "dmesg grew and gained a panic line" 1 \
    "kernel lines with panic, fault or error: 1"
LC_DMESG=wrappanic run -n 1 "$drv"
check "dmesg wrapped (same line count) and gained a panic line" 1 \
    "kernel lines with panic, fault or error: 1" "loadcycle: FAIL"
LC_DMESG=wrapclean run -n 1 "$drv"
check "dmesg wrapped without a bad line" 0 \
    "kernel lines with panic, fault or error: 0" "loadcycle: PASS"
LC_DMESG=oldError run -n 1 "$drv"
check "an error line from before the run is ignored" 0 \
    "kernel lines with panic, fault or error: 0" "loadcycle: PASS"
LC_DMESG=wrapall run -n 1 "$drv"
check "dmesg fully replaced: all of it is new" 1 \
    "kernel lines with panic, fault or error: 1"
unset LC_DMESG

# Bad usage: exit 2 before anything is loaded.
run -n 0 "$drv";	check "usage: -n 0" 2 "usage:"
run -n abc "$drv";	check "usage: -n abc" 2 "usage:"
run -z "$drv";		check "usage: unknown flag" 2 "usage:"
run "$drv" "$drv";	check "usage: two directories" 2 "usage:"
rm "$drv/rp1pwm/rp1pwm.ko"
run -n 1 "$drv";	check "usage: missing .ko" 2 "no $drv/rp1pwm/rp1pwm.ko"
: > "$drv/rp1pwm/rp1pwm.ko"
LC_PRELOADED=1 run -n 1 "$drv"
check "usage: rp1 already loaded" 2 "rp1 is already loaded"
unset LC_PRELOADED
[ ! -s "$tmp/state/calls" ] && echo "ok   bad usage loads nothing" ||
    { echo "FAIL bad usage loaded modules"; fail=1; }

[ $fail -eq 0 ] && echo "test_loadcycle: all passed"
exit $fail
