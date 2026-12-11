#!/bin/sh
# Host test of tools/spisweep.sh: the real script runs against fake
# kldstat, sysctl and spilb commands (spilb through -s).  The model: the
# jumper is there, and at 100 MHz a run passes when the current
# rxSampleDelay is at least $SS_MINDELAY (default 2); every other rate
# passes.  The stubs keep their state in $SS_STATE and are steered by:
#
#   SS_MINDELAY=<n>     lowest delay that passes at 100 MHz (999: none)
#   SS_NOJUMPER=1       the 1 MHz run fails
#   SS_ORIG=<n>         rxSampleDelay before the run (default 3)
#   SS_MISSING=<mod>    kldstat does not list <mod>.ko
#   SS_NODELAY=1        dev.spi.0.rxSampleDelay cannot be read
#   SS_PINBAD=<n>       GPIO<n> reads function 4
#   SS_SETFAIL=1        writing the delay fails
#   SS_SLOW=<hz>:<mode> that run takes 9.37 s, all others 0.52 s
#   SS_SPILBRC=<n>      spilb exits <n> with no output line
#   SS_INTR=1           the 3rd spilb run signals the tool with TERM
#
#   sh tests/test_spisweep.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/spisweep.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tss.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0

bin=$tmp/bin
mkdir "$bin"
: > "$tmp/dev"

cat > "$bin/kldstat" <<'STUB'
#!/bin/sh
[ "$3" = "${SS_MISSING:-}.ko" ] && exit 1
exit 0
STUB
cat > "$bin/sysctl" <<'STUB'
#!/bin/sh
# sysctl -n oid | sysctl -q oid=value
case "$1" in
-n)
	case "$2" in
	dev.spi.0.rxSampleDelay)
		[ "${SS_NODELAY:-0}" = 1 ] && exit 1
		cat "$SS_STATE/delay" ;;
	dev.gpio.0.pin.*.func)
		p=${2#dev.gpio.0.pin.}; p=${p%.func}
		[ "$p" = "${SS_PINBAD:-}" ] && echo 4 || echo 0 ;;
	*)
		cat "$SS_STATE/c.$2" 2>/dev/null || exit 1 ;;
	esac ;;
-q)
	[ "${SS_SETFAIL:-0}" = 1 ] && exit 1
	echo "${2#*=}" > "$SS_STATE/delay"
	echo "${2#*=}" >> "$SS_STATE/sets" ;;
esac
exit 0
STUB
cat > "$bin/spilb" <<'STUB'
#!/bin/sh
# spilb dev mode hz size rounds
mode=$2 hz=$3 rounds=$5
echo x >> "$SS_STATE/runs"
n=$(wc -l < "$SS_STATE/runs")
echo "$mode $hz" >> "$SS_STATE/args"
if [ "${SS_INTR:-0}" = 1 ] && [ "$n" -eq 3 ]; then
	kill -TERM "$(cat "$SS_STATE/pid")"
	sleep 1
fi
[ -n "${SS_SPILBRC:-}" ] && exit "$SS_SPILBRC"
for c in transfers failures timeouts; do
	[ -f "$SS_STATE/c.dev.spi.0.$c" ] || echo 0 > "$SS_STATE/c.dev.spi.0.$c"
done
t=$(cat "$SS_STATE/c.dev.spi.0.transfers")
echo $((t + rounds)) > "$SS_STATE/c.dev.spi.0.transfers"
t=$(cat "$SS_STATE/c.dev.rp1.0.intr.19.count")
echo $((t + rounds)) > "$SS_STATE/c.dev.rp1.0.intr.19.count"
delay=$(cat "$SS_STATE/delay")
equal=$rounds
if [ "$hz" = 1000000 ] && [ "${SS_NOJUMPER:-0}" = 1 ]; then
	equal=0
elif [ "$hz" = 100000000 ] && [ "$delay" -lt "${SS_MINDELAY:-2}" ]; then
	equal=0
fi
usec=520000
[ "${SS_SLOW:-}" = "$hz:$mode" ] && usec=9370000
echo "mode=$mode hz=$hz size=$4 equal=$equal of $rounds usec=$usec"
[ "$equal" -eq "$rounds" ] || exit 3
exit 0
STUB
chmod +x "$bin"/* 
cp "$bin/spilb" "$tmp/spilb"

# run <args...>: fresh state, runs the tool; sets out and rc.
run() {
	SS_STATE=$tmp/state
	export SS_STATE
	rm -rf "$SS_STATE"
	mkdir "$SS_STATE"
	echo "${SS_ORIG:-3}" > "$SS_STATE/delay"
	echo 0 > "$SS_STATE/c.dev.rp1.0.intr.19.count"
	: > "$SS_STATE/runs"
	: > "$SS_STATE/sets"
	: > "$SS_STATE/args"
	rc=0
	out=$(PATH="$bin:$PATH" sh -c 'echo $$ > "$SS_STATE/pid"; exec sh "$@"' x \
	    "$tool" -d "$tmp/dev" -s "$tmp/spilb" "$@" 2>&1) || rc=$?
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

# notIn <name> <text>: the output must not contain the text.
notIn() {
	if printf '%s\n' "$out" | grep -qF -- "$2"; then
		echo "FAIL $1 (found: $2)"
		fail=1
	else
		echo "ok   $1"
	fi
}

# restored <name>: the delay is back at its original value.
restored() {
	got=$(cat "$tmp/state/delay")
	if [ "$got" = "${SS_ORIG:-3}" ]; then
		echo "ok   $1"
	else
		echo "FAIL $1: delay is $got, want ${SS_ORIG:-3}"
		fail=1
	fi
}

unset SS_MINDELAY SS_NOJUMPER SS_ORIG SS_MISSING SS_NODELAY SS_PINBAD \
    SS_SETFAIL SS_SLOW SS_SPILBRC SS_INTR

# Full pass: passes from delay 2, so 0 and 1 fail, 2 is chosen.
run
check "pass: delay 2 is the lowest that passes" 0 \
    "original rxSampleDelay 3" \
    "delay=0 mode=0 hz=1000000 ok=16/16 sec=0.52 transfers=+16 failures=+0 timeouts=+0 intr=+16" \
    "delay=0 mode=0 hz=100000000 ok=0/16" "delay=1 mode=3 hz=100000000 ok=0/16" \
    "delay=2 mode=0 hz=100000000 ok=16/16" "delay=2 mode=3 hz=100000000 ok=16/16" \
    "delay=6 mode=3 hz=100000000 ok=16/16" \
    "spisweep: rxSampleDelay=2 passes at 100 MHz" \
    "delay=2 mode=3 hz=50000000 ok=16/16" "delay=2 mode=0 hz=1000000 ok=16/16" \
    "spisweep: SLOW runs: 0" "spisweep: PASS"
restored "pass: original delay restored"
# 1 jumper run + 7 delays x 2 + 4 rates x 2
if [ "$(wc -l < "$tmp/state/runs")" -eq 23 ]; then
	echo "ok   pass: 23 spilb runs"
else
	echo "FAIL pass: run count $(wc -l < "$tmp/state/runs")"; fail=1
fi
if grep -qx "0 100000000" "$tmp/state/args" && grep -qx "3 25000000" "$tmp/state/args"; then
	echo "ok   spilb gets mode and hz"
else
	echo "FAIL spilb arguments"; fail=1
fi

SS_MINDELAY=0 run -D "0 4" -r 1000000 -n 2 -b 64
check "pass: delay 0 chosen, own lists, rounds and bytes" 0 \
    "2 rounds of 64 bytes" "rxSampleDelay=0 passes at 100 MHz" "ok=2/2" "spisweep: PASS"

SS_MINDELAY=999 run
check "no delay passes" 1 "spisweep: no delay passes at 100 MHz"
notIn "no delay passes: no regression" "hz=25000000"
restored "no delay passes: original delay restored"

SS_MINDELAY=4 run -D "3 4"
check "pass: sweep list narrowed" 0 "rxSampleDelay=4 passes"

SS_NOJUMPER=1 run
check "no jumper" 1 "no loop-back at 1 MHz: jumper missing?"
notIn "no jumper: no sweep" "hz=100000000"
restored "no jumper: original delay restored"

SS_SPILBRC=1 run
check "jumper check: spilb system error" 1 "no loop-back at 1 MHz"

SS_MINDELAY=1 run -r "50000000" -n 1
check "pass: delay 1" 0 "rxSampleDelay=1 passes"

SS_SLOW=1000000:3 run
check "SLOW run is reported, not a failure" 0 \
    "SLOW: hz=1000000 mode=3 9.37 s, more than 4 times the median 0.52 s" \
    "spisweep: SLOW runs: 1" "spisweep: PASS"
SS_SLOW=1000000:3 run -S
check "SLOW run fails with -S" 1 "SLOW: hz=1000000 mode=3" \
    "spisweep: SLOW runs: 1" "spisweep: FAIL"
SS_SLOW=1000000:0 run -S -r 1000000
check "SLOW in mode 0 only" 1 "SLOW: hz=1000000 mode=0"
run -S
check "-S without a SLOW run passes" 0 "spisweep: PASS"

SS_MINDELAY=2 run -D "2" -r "100000000"
check "regression passes at the sweep rate" 0 "spisweep: PASS"
SS_MINDELAY=2 run -D "2 3" -r "50000000 1000000"
check "two rates" 0 "delay=2 mode=0 hz=50000000" "spisweep: PASS"

# A regression run that fails: spilb exits 1 from its 20th run on.
cat > "$tmp/spilbLate" <<'STUB'
#!/bin/sh
n=$(wc -l < "$SS_STATE/runs")
if [ "$n" -ge 20 ]; then
	echo x >> "$SS_STATE/runs"
	exit 1
fi
exec "$(dirname "$0")/spilb" "$@"
STUB
chmod +x "$tmp/spilbLate"
run -s "$tmp/spilbLate"
check "regression run fails" 1 "spilb-status=1" "ok=0/16" "spisweep: FAIL"
restored "regression failure: original delay restored"

# Interrupt: restore through the trap.
SS_INTR=1 run
check "TERM during the sweep" 1 "spisweep: interrupted"
restored "TERM: original delay restored"
notIn "TERM: stops at once" "spisweep: PASS"

SS_SETFAIL=1 run
check "cannot set the delay" 1 "cannot set dev.spi.0.rxSampleDelay=0"

# Preconditions, each named.
for m in rp1 rp1gpio rp1spi spigen; do
	SS_MISSING=$m run
	check "precondition: $m not loaded" 1 "spisweep: $m is not loaded"
done
SS_NODELAY=1 run
check "precondition: no SPI0" 1 "dev.spi.0.rxSampleDelay missing"
SS_PINBAD=10 run
check "precondition: pin not on SPI function" 1 "GPIO10 is not on the SPI function"
SS_PINBAD=7 run
check "precondition: GPIO7" 1 "GPIO7 is not on the SPI function"
run -s "$tmp/none"
check "precondition: no spilb" 1 "no spilb at $tmp/none"
run -d "$tmp/nodev"
check "precondition: no device" 1 "no $tmp/nodev"
if [ ! -s "$tmp/state/runs" ] && [ ! -s "$tmp/state/sets" ]; then
	echo "ok   precondition failure runs and sets nothing"
else
	echo "FAIL precondition failure acted"; fail=1
fi

# Usage: exit 2 before anything is checked.
run -n 0;		check "usage: -n 0" 2 "usage:"
run -n abc;		check "usage: -n abc" 2 "usage:"
run -b 0;		check "usage: -b 0" 2 "usage:"
run -b x;		check "usage: -b x" 2 "usage:"
run -D "";		check "usage: empty delays" 2 "usage:"
run -D "1 x";		check "usage: delay not a number" 2 "usage:"
run -D "256";		check "usage: delay above 255" 2 "usage:"
run -r "";		check "usage: empty rates" 2 "usage:"
run -r "0";		check "usage: rate 0" 2 "usage:"
run -r "1M";		check "usage: rate not a number" 2 "usage:"
run -z;			check "usage: unknown flag" 2 "usage:"
run extra;		check "usage: extra argument" 2 "usage:"
SS_MISSING=rp1 run -n 0
check "usage comes before the preconditions" 2 "usage:"
notIn "usage: no precondition message" "is not loaded"

[ $fail -eq 0 ] && echo "test_spisweep: all passed"
exit $fail
