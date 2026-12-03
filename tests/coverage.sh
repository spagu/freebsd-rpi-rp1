#!/bin/sh
# Print the line and branch coverage of one driver file and fail when its
# lines are below the project's threshold of 98%.
#
#   coverage.sh <test program> <driver file without .c>

set -eu

testName=$1
sourceName=$2
threshold=98

report=$(gcov -b -o . "${testName}-${sourceName}.gcda" 2>/dev/null |
    grep -A4 "${sourceName}.c'")
echo "$report"

lines=$(echo "$report" | sed -n 's/^Lines executed:\([0-9.]*\)%.*/\1/p')
[ -n "$lines" ] || {
	echo "coverage: ${sourceName}.c: no report" >&2
	exit 1
}
awk -v l="$lines" -v t="$threshold" 'BEGIN { exit !(l >= t) }' || {
	echo "coverage: ${sourceName}.c: lines ${lines}% < ${threshold}%" >&2
	exit 1
}
