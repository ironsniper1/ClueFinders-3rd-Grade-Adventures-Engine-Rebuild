#!/bin/bash
# Runs every compiled script headless for a moment and reports interpreter problems.
# Writes out/all_usage.txt (what the scripts ask of objects and commands, summed) and out/all_issues.txt.
# usage: tests/all_scripts.sh [disc root]
DATA=${1:-${CF3_DATA:?pass the game folder (the one with Assets/) or set CF3_DATA}}
cd "$(dirname "$0")/.." || exit 1
mkdir -p out
BIN=./build/cf3-headless
names=$($BIN --data "$DATA" --mpstest 2>&1 | sed -n 's/^mps: loaded \([^ ]*\) .*/\1/p')
: > out/all_usage_raw.txt
: > out/all_issues.txt
n=0; ok=0
for s in $names; do
    n=$((n + 1))
    who=""; case "$s" in WS*) who="--player Sam";; esac   # worksheets read the signed-in player's level
    out=$(timeout 20 $BIN --data "$DATA" --script "$s" --save out/save $who --until 400 --report 2>&1)
    rc=$?
    echo "$out" | grep -E '^ +[0-9]+  ' >> out/all_usage_raw.txt
    bad=$(echo "$out" | grep -E 'not handled|budget used up|fatal|corrupt|overflow|nested too deep')
    if [ $rc -ne 0 ] || [ -n "$bad" ]; then
        { echo "== $s rc=$rc"; echo "$bad" | sort | uniq -c | head -5; } >> out/all_issues.txt
    else
        ok=$((ok + 1))
    fi
    echo "$out" | grep -E '^script .* -> ' >> out/all_issues.txt
done
awk '{n=$1; $1=""; sub(/^ /,""); c[$0]+=n} END {for (k in c) printf "%6d  %s\n", c[k], k}' out/all_usage_raw.txt | sort -k2 > out/all_usage.txt
echo "scripts=$n clean=$ok"
