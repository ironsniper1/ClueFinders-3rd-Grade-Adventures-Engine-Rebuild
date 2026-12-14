#!/bin/bash
# Static summary of what every script asks of each class: disassembles all scripts and
# maps each variable to the class it was assigned from, then counts set/get/play members.
# Writes out/disasm/*.txt and out/class_usage.txt ("Class kind member count").
# usage: tests/class_usage.sh [disc root]
DATA=${1:-${CF3_DATA:?pass the game folder (the one with Assets/) or set CF3_DATA}}
cd "$(dirname "$0")/.." || exit 1
mkdir -p out/disasm
BIN=./build/cf3-headless
names=$($BIN --data "$DATA" --mpstest 2>&1 | sed -n 's/^mps: loaded \([^ ]*\) .*/\1/p')
for s in $names; do
    $BIN --data "$DATA" --disasm "$s" > "out/disasm/$s.txt" 2>/dev/null
done
# lines look like: "  12  assign  50  [26 k0 t0 r0]nibEnd [27 k0 t0 r0]EndNIBAction ..."
awk '
$1 == "@@FILE" { delete cls; next }
{
    op = $2
    if (NF < 5) next
    for (i = 4; i <= NF; i++) a[i] = $i
    if (op == "assign") { cls[a[4]] = a[5]; next }
    if (op == "set" || op == "get" || op == "play") {
        c = (a[4] in cls) ? cls[a[4]] : "?" a[4]
        n[c " " op " " a[5]]++
    }
}
END { for (k in n) print k, n[k] }
' <(for f in out/disasm/*.txt; do echo '@@FILE'; sed 's/\[[^]]*\]//g' "$f"; done) | sort > out/class_usage.txt
wc -l out/class_usage.txt
