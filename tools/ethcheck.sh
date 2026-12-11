#!/bin/sh
#
# Board test of rp1eth (docs/ethernet.md, "Board test": steps 1 and 2,
# a reduced 3 and 5).
#
# usage: ethcheck.sh [-e mac] [-m] [-c cycles] [-t seconds] [driver-dir]
#
#   -e mac       sets hw.rp1eth.ether; the ether address of cgem0 must
#                equal it
#   -m           sets hw.rp1eth.mailbox=1 (the firmware mailbox's address)
#   -c cycles    unload/load cycles after the first load (default 5)
#   -t seconds   wait for the link, per load (default 15)
#   driver-dir   directory with the built modules (default: ../driver
#                next to this script)
#
# Loads rp1, rp1gpio and rp1eth (only what is not loaded), then checks
# dmesg shows cgem0 and a PHY on miibus0, `ifconfig cgem0 up` gives
# "status: active" within the wait (else "no carrier on cgem0: cable?",
# exit 1), prints media and ether address, the rise of the Ethernet
# vector's counter dev.rp1.0.intr.6.count over 3 s of link, then `cycles`
# times: unload rp1eth, load it, cgem0 and link again.  At the end rp1eth
# is unloaded and the kernel printed no new line with panic or fault.
# Exit 0 pass, 1 fail, 2 usage or refusal.
#
# Safety (the board is reached over Wi-Fi).  The script runs no dhclient,
# adds no address and no route, and touches no interface but cgem0.  What
# it changes: modules, hw.rp1eth.* in kenv, `ifconfig cgem0 up` and
# `inet6 -accept_rtadv` on cgem0 (the link-local IPv6 address that comes
# with link up is what makes traffic for the counter).  It reads the
# default route before and after each phase and fails if it changed.  It
# refuses to start when rp1eth is loaded, when the session's own address
# (SSH_CONNECTION) or the default route is on cgem0, or when rc.conf would
# start dhclient for cgem0 (devd does that on link up).
#
# On exit, also after an error or a signal, it unloads the modules it
# loaded itself and removes hw.rp1eth.ether and .mailbox from kenv.
# Unloading rp1eth removes cgem0, so nothing stays configured.  Run as
# root on the Pi 5 after `make modules`; the fan is not touched.

loadOrder="rp1 rp1gpio rp1eth"
vector=6

usage()
{
	echo "usage: ethcheck.sh [-e mac] [-m] [-c cycles] [-t seconds] [driver-dir]" >&2
	exit 2
}

mac='' mailbox=0 cycles=5 linkWait=15
while getopts e:mc:t: opt; do
	case "$opt" in
	e)	mac=$OPTARG ;;
	m)	mailbox=1 ;;
	c)	cycles=$OPTARG ;;
	t)	linkWait=$OPTARG ;;
	*)	usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -le 1 ] || usage
for n in "$cycles" "$linkWait"; do
	case "$n" in ''|*[!0-9]*|0) usage ;; esac
done
if [ -n "$mac" ]; then
	printf '%s\n' "$mac" | grep -qE '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$' || usage
	mac=$(echo "$mac" | tr '[:upper:]' '[:lower:]')
fi

dir=${1:-$(dirname "$0")/../driver}
for m in $loadOrder; do
	[ -f "$dir/$m/$m.ko" ] || { echo "ethcheck: no $dir/$m/$m.ko" >&2; exit 2; }
done
refuse() { echo "ethcheck: $*" >&2; exit 2; }

# routeNow: interface and gateway of the default route, as one line.
routeNow()
{
	route -n get -inet default 2>/dev/null | awk '$1 == "interface:" || $1 == "gateway:" { printf "%s ", $2 }'
}

kldstat -q -n rp1eth.ko 2>/dev/null && refuse "rp1eth is already loaded; unload it first"
# SSH_CONNECTION is "client-addr client-port server-addr server-port".
ownAddr=$(echo "${SSH_CONNECTION:-}" | awk '{ print $3 }')
if [ -n "$ownAddr" ] && ifconfig cgem0 2>/dev/null | grep -qw "$ownAddr"; then
	refuse "this session's address $ownAddr is on cgem0"
fi
route0=$(routeNow)
case " $route0" in *" cgem0 "*) refuse "the default route is on cgem0" ;; esac
if sysrc -n ifconfig_cgem0 ifconfig_DEFAULT 2>/dev/null | grep -qi dhcp; then
	refuse "rc.conf would start dhclient on cgem0 at link up (ifconfig_cgem0 or ifconfig_DEFAULT)"
fi

status=0 ours='' kenvSet='' cleanFail=0
tmp=$(mktemp -d) || exit 1
bad() { echo "FAIL: $*"; status=1; }

# loadMod name: loads a module that is not there; remembers it as ours.
loadMod()
{
	kldstat -q -n "$1.ko" 2>/dev/null && return 0
	kldload "$dir/$1/$1.ko" || return 1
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
		echo "ethcheck: kldunload $1 failed"
		cleanFail=1
	fi
}

# cleanup: modules in reverse, then the kenv values.  Safe to repeat.
cleanup()
{
	for m in $ours; do
		unloadMod "$m"
	done
	for k in $kenvSet; do
		kenv -u "$k" > /dev/null 2>&1
	done
	kenvSet=''
}
trap 'cleanup; rm -rf "$tmp"; [ "$cleanFail" -eq 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# newLines old new: the lines of file new that were not in file old (the
# message buffer is a ring; same method as tools/loadcycle.sh).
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

dmesg > "$tmp/before"

# kenvPut name value: set and remember for the cleanup.
kenvPut() { kenv "$1=$2" > /dev/null && kenvSet="$1 $kenvSet"; }

# loadAndLink label: loads the modules, checks cgem0 and PHY, brings the
# link up and waits for it.  Returns 1 and says why when something is missing.
loadAndLink()
{
	dmesg > "$tmp/mark"
	for m in $loadOrder; do
		loadMod "$m" || { echo "$1: kldload $m failed"; return 1; }
	done
	dmesg > "$tmp/after"
	newLines "$tmp/mark" "$tmp/after" > "$tmp/new"
	grep -q 'cgem0' "$tmp/new" && ifconfig cgem0 > /dev/null 2>&1 ||
	    { echo "$1: no cgem0 after the load"; return 1; }
	grep -q 'PHY .* on miibus0' "$tmp/new" || { echo "$1: no PHY on miibus0"; return 1; }
	ifconfig cgem0 inet6 -accept_rtadv > /dev/null 2>&1
	ifconfig cgem0 up || { echo "$1: ifconfig cgem0 up failed"; return 1; }
	t=0
	while ! ifconfig cgem0 | grep -q 'status: active'; do
		[ "$t" -lt "$linkWait" ] || { echo "no carrier on cgem0: cable?"; return 1; }
		sleep 1
		t=$((t + 1))
	done
	return 0
}

# sameRoute label: the default route must be as at the start.
sameRoute()
{
	[ "$(routeNow)" = "$route0" ] || bad "$1: the default route changed (was: $route0)"
}

[ -z "$mac" ] || kenvPut hw.rp1eth.ether "$mac"
[ "$mailbox" -eq 0 ] || kenvPut hw.rp1eth.mailbox 1
loadAndLink "first load" || exit 1
echo "cgem0 and a PHY on miibus0 found, link active"
echo "media: $(ifconfig cgem0 | sed -n 's/^[[:space:]]*media: //p')"
got=$(ifconfig cgem0 | sed -n 's/^[[:space:]]*ether //p' | tr '[:upper:]' '[:lower:]')
echo "ether: $got"
if [ -n "$mac" ] && [ "$got" != "$mac" ]; then
	bad "ether address $got, hw.rp1eth.ether says $mac"
fi
irq0=$(sysctl -n "dev.rp1.0.intr.$vector.count")
sleep 3
delta=$(($(sysctl -n "dev.rp1.0.intr.$vector.count") - irq0))
echo "interrupts on vector $vector in 3 s of link: +$delta"
[ "$delta" -gt 0 ] || bad "the Ethernet vector's counter did not rise"
sameRoute "first load"

i=1 good=0
while [ "$i" -le "$cycles" ]; do
	unloadMod rp1eth
	if loadAndLink "cycle $i"; then
		good=$((good + 1))
	else
		status=1
	fi
	sameRoute "cycle $i"
	i=$((i + 1))
done
echo "cycles with cgem0 and link: $good of $cycles"

unloadMod rp1eth
if ifconfig cgem0 > /dev/null 2>&1; then
	bad "cgem0 still exists after the last unload"
fi
dmesg > "$tmp/after"
noise=$(newLines "$tmp/before" "$tmp/after" | grep -c -i -E 'panic|fault')
echo "new kernel lines with panic or fault: $noise"
[ "$noise" -eq 0 ] || bad "kernel lines with panic or fault"
sameRoute "end"
cleanup
[ "$cleanFail" -eq 0 ] || status=1
[ "$status" -eq 0 ] && echo "ethcheck: PASS" || echo "ethcheck: FAIL"
exit "$status"
