#!/usr/bin/env bash
# Repeated fills must preserve both user files and previous benchmark runs.
set -euo pipefail
bench="$1"
root="$(mktemp -d)"
trap 'rm -rf -- "$root"' EXIT
echo "preserve" > "$root/MANIFEST"
for run in 1 2; do
  "$bench" --num=16 --dir="$root" --benchmarks=fillseq,fillrandom,readrandom
  [[ "$(cat "$root/MANIFEST")" == preserve ]]
  manifests=("$root"/kvbench-*/*/MANIFEST)
  [[ "${#manifests[@]}" -eq $((2 * run)) ]]
done

for flag in --num=0 --memtable_kb=0 --reads=abc --value_size=-1 --benchmarks=typo; do
  if "$bench" --num=10 "$flag"; then
    echo "Unexpected success for $flag" >&2
    exit 1
  fi
done
