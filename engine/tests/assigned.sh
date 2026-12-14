#!/bin/bash
# Counts how often each class is created ("assign var Class ...") across all disassembled scripts.
cd "$(dirname "$0")/.." || exit 1
sed 's/\[[^]]*\]//g' out/disasm/*.txt | awk '$2 == "assign" { print $5 }' | sort | uniq -c | sort -rn
