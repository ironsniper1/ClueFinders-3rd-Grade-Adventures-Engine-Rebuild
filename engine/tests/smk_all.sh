#!/bin/bash
# Checks the Smacker decoder against every reference the game's own Smackw32.dll produced
# (_decomp/output/smkref/<movie>.ref.txt, made by _decomp/tools/SmackRef.ps1).
# usage: tests/smk_all.sh [disc root]
DATA=${1:-${CF3_DATA:?pass the game folder (the one with Assets/) or set CF3_DATA}}
cd "$(dirname "$0")/.." || exit 1
REF=../output/smkref
n=0; ok=0
for r in "$REF"/*.ref.txt; do
    name=$(basename "$r" .ref.txt)
    movie=$(find "$DATA/Movies" "$DATA" -maxdepth 1 -iname "$name.smk" 2>/dev/null | head -1)
    n=$((n + 1))
    if [ -z "$movie" ]; then echo "no movie for $name"; continue; fi
    if ./build/cf3-headless --data "$DATA" --smktest "$movie" "$r" 2>&1 | tail -6; then ok=$((ok + 1)); fi
done
echo "movies=$n match=$ok"
