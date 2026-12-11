#!/bin/sh
# Host test of tools/ethcheck.sh: the real script runs against fake
# kldload, kldunload, kldstat, kenv, ifconfig, dmesg, route, sysrc,
# sysctl and sleep commands placed first in PATH.  State lives in
# $EC_STATE and is steered by environment variables:
#
#   EC_PRELOAD="rp1 rp1gpio"  modules already loaded (kldstat -n)
#   EC_FAILLOAD=<mod>, EC_FAILUNLOAD=<mod>   kldload / kldunload fails
#   EC_MAC=<mac>, EC_MACCASE=upper   the ether address cgem0 reports
#   EC_NOCGEM=1, EC_NOPHY=1   dmesg lacks the cgem0 / the PHY line
#   EC_UPFAIL=1               ifconfig cgem0 up fails
#   EC_LINKAFTER=<n>          link appears n sleeps after "up" (default 0)
#   EC_NOCARRIER_FROM=<n>     no link from the n-th load of rp1eth on
#   EC_NOINTR=1               the Ethernet vector's counter stays put
#   EC_STUCK=1                cgem0 still exists after the unload
#   EC_PANIC=1                the second load adds a "panic" line
#   EC_ROUTECHANGE=1          the default route moves to cgem0 on "up"
#   EC_ROUTEIF=cgem0, EC_PREEXIST=1 (cgem0 holds EC_PREINET), EC_DHCP=1
#   EC_TERM=1                 the first sleep sends SIGTERM to the script
#
#   sh tests/test_ethcheck.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
tool=$here/../tools/ethcheck.sh
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tec.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0

bin=$tmp/bin drv=$tmp/driver
mkdir "$bin" "$drv"
for m in rp1 rp1gpio rp1eth; do
	mkdir "$drv/$m"
	: > "$drv/$m/$m.ko"
done

cat > "$bin/kldload" <<'STUB'
#!/bin/sh
m=$(basename "$1" .ko)
echo "kldload $m" >> "$EC_STATE/calls"
[ "${EC_FAILLOAD:-}" = "$m" ] && { echo "kldload: can't load $m" >&2; exit 1; }
echo "$m" >> "$EC_STATE/loaded"
if [ "$m" = rp1eth ]; then
	n=$(($(cat "$EC_STATE/nload") + 1)); echo "$n" > "$EC_STATE/nload"
	[ "${EC_NOCGEM:-0}" = 1 ] || echo "cgem0: <Cadence CGEM> on rp1" >> "$EC_STATE/log"
	[ "${EC_NOPHY:-0}" = 1 ] || echo "brgphy0: <BCM54213PE> PHY 1 on miibus0" >> "$EC_STATE/log"
	[ "${EC_PANIC:-0}" = 1 ] && [ "$n" = 2 ] && echo "panic: cgem" >> "$EC_STATE/log"
fi
exit 0
STUB
cat > "$bin/kldunload" <<'STUB'
#!/bin/sh
echo "kldunload $1" >> "$EC_STATE/calls"
[ "${EC_FAILUNLOAD:-}" = "$1" ] && { echo "kldunload: can't unload $1" >&2; exit 1; }
grep -v "^$1\$" "$EC_STATE/loaded" > "$EC_STATE/loaded.new" || true
mv "$EC_STATE/loaded.new" "$EC_STATE/loaded"
rm -f "$EC_STATE/up"
STUB
cat > "$bin/kldstat" <<'STUB'
#!/bin/sh
m=${3%.ko}
grep -qx "$m" "$EC_STATE/loaded" && exit 0
for p in ${EC_PRELOAD:-}; do [ "$p" = "$m" ] && exit 0; done
exit 1
STUB
cat > "$bin/kenv" <<'STUB'
#!/bin/sh
if [ "$1" = -u ]; then
	grep -v "^$2=" "$EC_STATE/kenv" > "$EC_STATE/kenv.new" || true
	mv "$EC_STATE/kenv.new" "$EC_STATE/kenv"
else
	echo "$1" >> "$EC_STATE/kenv"; echo "kenv $1" >> "$EC_STATE/calls"
fi
STUB
cat > "$bin/ifconfig" <<'STUB'
#!/bin/sh
if [ "$1" != cgem0 ]; then echo "$*" >> "$EC_STATE/other"; exit 1; fi
shift
here=0
grep -qx rp1eth "$EC_STATE/loaded" && here=1
[ "${EC_STUCK:-0}" = 1 ] && [ "$(cat "$EC_STATE/nload")" -gt 0 ] && here=1
case "${1:-}" in
inet6)	echo "ifconfig cgem0 $*" >> "$EC_STATE/calls"; exit 0 ;;
up)	[ "${EC_UPFAIL:-0}" = 1 ] && exit 1
	echo "$(cat "$EC_STATE/slept")" > "$EC_STATE/up"; exit 0 ;;
esac
if [ $here = 0 ]; then
	[ "${EC_PREEXIST:-0}" = 1 ] || exit 1
	echo "cgem0: flags=8802<BROADCAST>"; echo "	inet ${EC_PREINET:-192.168.1.50} netmask 0xffffff00"; exit 0
fi
mac=${EC_MAC:-2c:cf:67:11:22:33}
[ "${EC_MACCASE:-}" = upper ] && mac=$(echo "$mac" | tr 'a-f' 'A-F')
echo "cgem0: flags=8843<UP,BROADCAST>"
echo "	ether $mac"
echo "	media: Ethernet autoselect (1000baseT <full-duplex>)"
st="no carrier"
if [ -f "$EC_STATE/up" ]; then
	waited=$(($(cat "$EC_STATE/slept") - $(cat "$EC_STATE/up")))
	[ "$waited" -ge "${EC_LINKAFTER:-0}" ] && [ "$(cat "$EC_STATE/nload")" -lt "${EC_NOCARRIER_FROM:-999}" ] &&
	    st=active
fi
echo "	status: $st"
STUB
cat > "$bin/dmesg" <<'STUB'
#!/bin/sh
echo "boot line one"; echo "usb0: attached"
cat "$EC_STATE/log"
STUB
cat > "$bin/route" <<'STUB'
#!/bin/sh
if=${EC_ROUTEIF:-wlan0}
[ "${EC_ROUTECHANGE:-0}" = 1 ] && [ -f "$EC_STATE/up" ] && if=cgem0
echo "   route to: default"; echo "gateway: 192.168.1.1"; echo "interface: $if"
STUB
cat > "$bin/sysrc" <<'STUB'
#!/bin/sh
[ "${EC_DHCP:-0}" = 1 ] && echo DHCP || echo NO
STUB
cat > "$bin/sysctl" <<'STUB'
#!/bin/sh
[ "$2" = dev.rp1.0.intr.6.count ] && cat "$EC_STATE/irq"
STUB
cat > "$bin/sleep" <<'STUB'
#!/bin/sh
echo $(($(cat "$EC_STATE/slept") + 1)) > "$EC_STATE/slept"
[ "${EC_NOINTR:-0}" = 1 ] || echo $(($(cat "$EC_STATE/irq") + 5)) > "$EC_STATE/irq"
[ "${EC_TERM:-0}" = 1 ] && pkill -TERM -f "sh $EC_TOOL"
exit 0
STUB
chmod +x "$bin"/*

# run <args...>: fresh state.  SSH_CONNECTION is the caller's.
run() {
	EC_STATE=$tmp/state EC_TOOL=$tool
	export EC_STATE EC_TOOL
	rm -rf "$EC_STATE"
	mkdir "$EC_STATE"
	for f in calls loaded kenv log other; do : > "$EC_STATE/$f"; done
	echo 0 > "$EC_STATE/nload"; echo 0 > "$EC_STATE/slept"; echo 100 > "$EC_STATE/irq"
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

# clean <name>: nothing of ours loaded, kenv empty, only cgem0 touched.
clean() {
	if [ ! -s "$tmp/state/loaded" ] && [ ! -s "$tmp/state/kenv" ] &&
	    [ ! -s "$tmp/state/other" ]; then
		echo "ok   $1: cleaned up"
	else
		echo "FAIL $1: loaded '$(cat "$tmp/state/loaded")' kenv '$(cat "$tmp/state/kenv")'"
		fail=1
	fi
}

unset EC_PRELOAD EC_FAILLOAD EC_FAILUNLOAD EC_MAC EC_MACCASE EC_NOCGEM EC_NOPHY \
    EC_UPFAIL EC_LINKAFTER EC_NOCARRIER_FROM EC_NOINTR EC_STUCK EC_PANIC \
    EC_ROUTECHANGE EC_ROUTEIF EC_PREEXIST EC_PREINET EC_DHCP EC_TERM
SSH_CONNECTION="10.0.0.5 5555 192.168.1.50 22"
export SSH_CONNECTION

EC_MACCASE=upper run -e 2C:CF:67:11:22:33 -m -c 2 -t 5 "$drv"
check "pass with -e and -m" 0 "cgem0 and a PHY on miibus0 found, link active" \
    "media: Ethernet autoselect (1000baseT <full-duplex>)" \
    "ether: 2c:cf:67:11:22:33" "interrupts on vector 6 in 3 s of link: +5" \
    "cycles with cgem0 and link: 2 of 2" \
    "new kernel lines with panic or fault: 0" "ethcheck: PASS"
clean "pass"
want="kenv hw.rp1eth.ether=2c:cf:67:11:22:33 kenv hw.rp1eth.mailbox=1 kldload rp1 kldload rp1gpio kldload rp1eth"
got=$(grep -v '^ifconfig' "$tmp/state/calls" | head -5 | tr '\n' ' ')
[ "$got" = "$want " ] && echo "ok   tunables set, then load order" ||
    { echo "FAIL order: '$got'"; fail=1; }
got=$(grep -c '^kldunload rp1eth$' "$tmp/state/calls")
[ "$got" -eq 3 ] && echo "ok   rp1eth unloaded per cycle and at the end" ||
    { echo "FAIL rp1eth unloads: $got"; fail=1; }

(unset SSH_CONNECTION; run "$drv"; check "pass, defaults, no ssh session" 0 \
    "cycles with cgem0 and link: 5 of 5" "ethcheck: PASS")
EC_PRELOAD="rp1 rp1gpio" run -c 1 "$drv"
check "modules already there are not touched" 0 "ethcheck: PASS"
grep -qE 'kldunload rp1(gpio)?$' "$tmp/state/calls" &&
    { echo "FAIL unloaded a module it did not load"; fail=1; } ||
    echo "ok   only own modules unloaded"
unset EC_PRELOAD

EC_LINKAFTER=3 run -c 1 -t 5 "$drv"
check "link comes after a wait" 0 "ethcheck: PASS"
EC_LINKAFTER=99 run -t 3 "$drv"
check "no carrier on the first load" 1 "no carrier on cgem0: cable?"
clean "no carrier"
EC_NOCARRIER_FROM=3 run -c 3 -t 2 "$drv"
check "link lost from the third load" 1 "cycles with cgem0 and link: 1 of 3" "ethcheck: FAIL"
unset EC_LINKAFTER EC_NOCARRIER_FROM

EC_MAC=aa:bb:cc:00:00:01 run -e 2c:cf:67:11:22:33 -c 1 "$drv"
check "ether differs from -e" 1 "FAIL: ether address aa:bb:cc:00:00:01"
EC_NOINTR=1 run -c 1 "$drv"
check "counter does not rise" 1 "in 3 s of link: +0" "FAIL: the Ethernet vector"
EC_NOCGEM=1 run "$drv";		check "no cgem0 line" 1 "first load: no cgem0 after the load"
clean "no cgem0"
EC_NOPHY=1 run "$drv";		check "no PHY line" 1 "first load: no PHY on miibus0"
EC_UPFAIL=1 run "$drv";		check "ifconfig up fails" 1 "ifconfig cgem0 up failed"
EC_FAILLOAD=rp1eth run "$drv";	check "kldload failure" 1 "first load: kldload rp1eth failed"
clean "kldload failure"
EC_FAILUNLOAD=rp1eth run -c 1 "$drv"
check "kldunload failure" 1 "kldunload rp1eth failed" "ethcheck: FAIL"
EC_STUCK=1 run -c 1 "$drv";	check "cgem0 outlives the unload" 1 "cgem0 still exists"
EC_PANIC=1 run -c 2 "$drv"
check "panic line during the cycles" 1 "new kernel lines with panic or fault: 1" \
    "FAIL: kernel lines"
EC_ROUTECHANGE=1 run -c 1 "$drv"
check "default route moved" 1 "FAIL: first load: the default route changed"
unset EC_NOINTR EC_NOCGEM EC_NOPHY EC_UPFAIL EC_FAILLOAD EC_FAILUNLOAD EC_STUCK \
    EC_PANIC EC_ROUTECHANGE

EC_TERM=1 run -e 2c:cf:67:11:22:33 "$drv"
check "SIGTERM mid-run" 1
clean "SIGTERM"
unset EC_TERM

EC_PRELOAD=rp1eth run "$drv";	check "rp1eth already loaded" 2 "rp1eth is already loaded"
EC_PREEXIST=1 run "$drv";	check "own address on cgem0" 2 "address 192.168.1.50 is on cgem0"
EC_ROUTEIF=cgem0 run "$drv";	check "default route on cgem0" 2 "default route is on cgem0"
EC_DHCP=1 run "$drv";		check "rc.conf starts dhclient" 2 "would start dhclient"
unset EC_PRELOAD EC_PREEXIST EC_ROUTEIF EC_DHCP
[ ! -s "$tmp/state/calls" ] && echo "ok   a refusal loads nothing" ||
    { echo "FAIL refusal loaded"; fail=1; }
run -e 2c:cf:67:11:22 "$drv";	check "usage: short -e" 2 "usage:"
run -e 2c-cf-67-11-22-33 "$drv"; check "usage: dashes in -e" 2 "usage:"
run -c 0 "$drv";		check "usage: -c 0" 2 "usage:"
run -c x "$drv";		check "usage: -c x" 2 "usage:"
run -t 0 "$drv";		check "usage: -t 0" 2 "usage:"
run -z "$drv";			check "usage: unknown flag" 2 "usage:"
run "$drv" "$drv";		check "usage: two directories" 2 "usage:"
rm "$drv/rp1eth/rp1eth.ko"
run "$drv";			check "usage: missing .ko" 2 "no $drv/rp1eth/rp1eth.ko"

[ $fail -eq 0 ] && echo "test_ethcheck: all passed"
exit $fail
