#!/usr/bin/env bash
# Run from a committed snapshot. Private temporary binaries only.
set -euo pipefail
cd "$(dirname "$0")/.."
rev=$(git rev-parse HEAD)
other_profile=n16r8-ble
case "$*" in
  "") ;;
  --isolation) other_profile=n16r8-lcd ;;
  --imu-delivery) ;;

  *) echo "Usage: bash tests/bench_images.sh [--isolation|--imu-delivery]" >&2; exit 2 ;;
esac
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
if [[ ${1:-} == --imu-delivery ]]; then
  dest="$out/private imu"
  bash tools/build_bench_matrix.sh --keep-imu "$dest"
  check=(python3 -B tools/bench_manifest.py imu "$rev" "$dest/manifest.json" --imu-artifacts "$dest")
  "${check[@]}" >/dev/null
  # Reject an inherited target before invoking even the SDK version check.
  (
    idf.py() { touch "$out/sdk-called"; return 1; }
    export -f idf.py
    if IDF_TARGET=esp32 bash tools/build_bench_matrix.sh --keep-imu "$out/rejected" >"$out/result" 2>"$out/error"; then
      exit 1
    fi
    grep -q 'IDF_TARGET=esp32.*IDF_TARGET=esp32s3' "$out/error"
    [[ ! -e "$out/sdk-called" && ! -e "$out/rejected" && ! -s "$out/result" ]]
  )
  "${check[@]}" >/dev/null
  if bash tools/build_bench_matrix.sh --keep-imu "$dest" 2>"$out/error"; then exit 1; fi
  grep -q 'expected a new directory' "$out/error"
  for name in motolink.bin motolink.elf bootloader/bootloader.bin partition_table/partition-table.bin; do
    mv "$dest/$name" "$out/original"
    other=motolink.bin
    if [[ $name == motolink.bin ]]; then other=bootloader/bootloader.bin; fi
    cp "$dest/$other" "$dest/$name"
    if "${check[@]}" >"$out/result" 2>"$out/error"; then exit 1; fi
    grep -Eq 'wrong .bin size|wrong motolink.elf|mismatched manifest entry' "$out/error"
    mv "$out/original" "$dest/$name"
  done
  "${check[@]}" >/dev/null
  echo 'PASS: private imu delivery, exclusive destination and four mismatched artifacts'
  exit 0
fi
git archive "$rev" -- . | tar -x -C "$out"
git -C ../.. archive "$rev" docs/OMNIRIQ_USB.md docs/OMNIRIQ_GPIO.md | tar -x -C "$out"
cd "$out"
# Keep the verified binaries only until the two-way comparison finishes.
cat > keep-bench.sh <<'KEEP'
if [[ -d "$root/$profile" ]]; then
  cmp "$root/$profile/config/sdkconfig.json" "$build/config/sdkconfig.json"
  cmp "$root/$profile/motolink.bin" "$build/motolink.bin"
fi
mkdir -p "$root/$profile"/{bootloader,partition_table,config}
for file in bootloader/bootloader.bin partition_table/partition-table.bin config/sdkconfig.json motolink.bin app-flash_args; do
  cp "$build/$file" "$root/$profile/$file"
done
KEEP
sed -i '/^PYIDENTITY$/r keep-bench.sh' tools/build_bench_matrix.sh
sed -i '/^  python .*verify_bench_profile.py/a\  if [[ $profile == n16r8-nav ]]; then bash "$root/tools/check_n16r8.sh" "$build" "$root/docs"; fi' tools/build_bench_matrix.sh
if [[ $other_profile == n16r8-lcd ]]; then
  bash tools/build_bench_matrix.sh n16r8-nav n16r8-lcd n16r8-nav > reports
  test "$(wc -l < reports)" -eq 3
  cmp <(head -1 reports) <(tail -1 reports)
  python - <<'CONFIG'
import json
from pathlib import Path
def enabled(profile):
    cfg = json.loads(Path(profile, "config/sdkconfig.json").read_text())
    return {k: v for k, v in cfg.items() if k.startswith("MOTOLINK_") and v is not False}
normal = enabled("n16r8-nav")
expected = dict(normal, MOTOLINK_N16R8_GPX_BENCH=True, MOTOLINK_N16R8_LCD_BENCH=True)
if enabled("n16r8-lcd") != expected:
    raise SystemExit("unexpected effective profile difference")
CONFIG
  echo "PASS: normal config, image and report unchanged after LCD build"
else
  bash tools/build_bench_matrix.sh n16r8-nav n16r8-ble > reports
  test "$(wc -l < reports)" -eq 2
fi
head -1 reports > n16r8-nav.report
sed -n '2p' reports > "$other_profile.report"
for p in n16r8-nav "$other_profile"; do
  python tools/bench_manifest.py "$p" "$rev" "$p.report" --create "$(idf.py --version)" > "$p.json"
done
for p in n16r8-nav "$other_profile"; do
  python tools/check_factory.py "$p" "$rev" "$p.json" "$p"
  for file in bootloader/bootloader.bin partition_table/partition-table.bin; do
    mv "$p/$file" "$out/held.bin"
    if python tools/check_factory.py "$p" "$rev" "$p.json" "$p" 2>err; then exit 1; fi
    grep -Fq "$file" err
    substitute=bootloader/bootloader.bin
    if [[ "$file" == "$substitute" ]]; then substitute=partition_table/partition-table.bin; fi
    cp "$p/$substitute" "$p/$file"
    if python tools/check_factory.py "$p" "$rev" "$p.json" "$p" 2>err; then exit 1; fi
    grep -Fq "mismatched manifest entry: $file" err
    mv "$out/held.bin" "$p/$file"
    echo "PASS: $p rejects missing and substituted $file"
  done
  other=n16r8-nav
  if [[ $p == n16r8-nav ]]; then other=$other_profile; fi
  if python tools/verify_bench_profile.py "$p" "$other" 2>err; then exit 1; fi
  grep -Fq 'unexpected enabled switches' err
  verify=(python tools/bench_manifest.py "$p" "$rev")
  "${verify[@]}" "$p.json" --bin "$p/motolink.bin"
  if "${verify[@]}" "$p.json" --bin "$other/motolink.bin" 2>err; then exit 1; fi
  grep -Fq 'wrong .bin size or SHA-256' err
  if "${verify[@]}" "$other.json" --bin "$p/motolink.bin" 2>err; then exit 1; fi
  grep -Fq 'wrong profile' err
  echo "PASS: $p rejects swapped binary and manifest"
done
