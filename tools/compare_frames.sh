#!/bin/sh
# Compare two compare_run.sh output folders; prints the first differing frame
# (or "identical") and how many differ.
A=$1; B=$2; first=""; n=0; total=0
for f in "$A"/frame_*.png; do
  b=$(basename "$f"); total=$((total+1))
  if ! cmp -s "$f" "$B/$b"; then n=$((n+1)); [ -z "$first" ] && first=$b; fi
done
[ -z "$first" ] && echo "identical ($total frames)" || echo "first difference $first, $n of $total differ"
