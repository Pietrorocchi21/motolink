#!/usr/bin/env bash
# Run from a committed snapshot. Private temporary binaries only.
set -euo pipefail
cd "$(dirname "$0")/.."
rev=$(git rev-parse HEAD)
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
git archive "$rev" -- . | tar -x -C "$out"
git -C ../.. archive "$rev" docs/OMNIRIQ_USB.md docs/OMNIRIQ_GPIO.md | tar -x -C "$out"
cd "$out"
# Keep the verified binaries only until the two-way comparison finishes.
sed -i '/^PYIDENTITY$/a\  mkdir -p "$root/$profile/config" "$root/$profile/partition_table"\; cp "$build/config/sdkconfig.json" "$root/$profile/config/"\; cp "$build/partition_table/partition-table.bin" "$root/$profile/partition_table/"\; cp "$build/motolink.bin" "$build/app-flash_args" "$root/$profile/"' tools/build_bench_matrix.sh
sed -i '/^  python .*verify_bench_profile.py/a\  if [[ $profile == n16r8-nav ]]; then bash "$root/tools/check_n16r8.sh" "$build" "$root/docs"; fi' tools/build_bench_matrix.sh
bash tools/build_bench_matrix.sh n16r8-nav n16r8-ble > reports
test "$(wc -l < reports)" -eq 2
head -1 reports > n16r8-nav.report
tail -1 reports > n16r8-ble.report
for p in n16r8-nav n16r8-ble; do
  python tools/bench_manifest.py "$p" "$rev" "$p.report" --create "$(idf.py --version)" > "$p.json"
done
for p in n16r8-nav n16r8-ble; do
  python tools/check_factory.py "$p" "$rev" "$p.json" "$p"
  other=n16r8-nav
  if [[ $p == n16r8-nav ]]; then other=n16r8-ble; fi
  verify=(python tools/bench_manifest.py "$p" "$rev")
  "${verify[@]}" "$p.json" --bin "$p/motolink.bin"
  if "${verify[@]}" "$p.json" --bin "$other/motolink.bin" 2>err; then exit 1; fi
  grep -Fq 'wrong .bin size or SHA-256' err
  if "${verify[@]}" "$other.json" --bin "$p/motolink.bin" 2>err; then exit 1; fi
  grep -Fq 'wrong profile' err
  echo "PASS: $p rejects swapped binary and manifest"
done
