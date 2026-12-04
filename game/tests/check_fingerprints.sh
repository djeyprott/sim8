#!/usr/bin/env bash
# usage: check_fingerprints.sh WORLD_FILE HEADLESS_BINARY [--update]
# Runs each seed in tests/fingerprints.txt and checks the final state hash.
set -euo pipefail
world="$1"; headless="$2"; update="${3:-}"
dir="$(cd "$(dirname "$0")" && pwd)"
file="$dir/fingerprints.txt"
fail=0; out=""
while IFS= read -r line; do
  line="${line%$'\r'}"   # a Windows checkout may add carriage returns
  if [[ -z "$line" || "$line" == \#* ]]; then out+="$line"$'\n'; continue; fi
  read -r seed years threads want <<<"$line"
  got=$("$headless" --world "$world" --years "$years" --seed "$seed" --threads "$threads" | sed -n 's/^hash \([0-9a-f]*\).*/\1/p' | tr -d '\r')
  if [[ "$got" == "$want" ]]; then echo "same history: seed $seed, $years years ($got)"
  else echo "DIFFERENT history: seed $seed, $years years: expected $want, got $got"; fail=1; fi
  out+="$(printf '%-7s %-6s %-8s %s' "$seed" "$years" "$threads" "$got")"$'\n'
done < "$file"
if [[ "$update" == "--update" ]]; then printf '%s' "$out" > "$file"; echo "updated $file"; exit 0; fi
exit $fail
