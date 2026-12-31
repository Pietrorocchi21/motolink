#!/usr/bin/env bash
# Compile and verify bench profiles; never flashes or accesses a device.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ -n ${IDF_TARGET:-} && $IDF_TARGET != esp32s3 ]]; then
  printf 'Unsupported IDF_TARGET=%q. Use IDF_TARGET=esp32s3 or unset IDF_TARGET.\n' "$IDF_TARGET" >&2
  exit 2
fi
command -v idf.py >/dev/null || { echo 'Load ESP-IDF 5.4.1 first.' >&2; exit 1; }
version="$(idf.py --version)"
[[ "$version" == 'ESP-IDF v5.4.1' ]] || { printf 'Expected ESP-IDF v5.4.1, got %s\n' "$version" >&2; exit 1; }
delivery=
if [[ ${1:-} == --keep-imu ]]; then
  [[ $# == 2 && -n "$2" ]] || { echo 'Usage: --keep-imu NEW_DIRECTORY' >&2; exit 2; }
  delivery=$(python - "$2" "$root" <<'PYDIR'
from pathlib import Path
import os
import subprocess
import sys
target = Path(sys.argv[1])
if target.exists() or target.is_symlink() or not target.parent.is_dir():
    sys.exit("expected a new directory under an existing parent")
target = target.resolve()
# The ELF is private even when building from a linked worktree.
entries = subprocess.check_output(
    ["git", "-C", sys.argv[2], "worktree", "list", "--porcelain", "-z"])
roots = [Path(os.fsdecode(field[9:])).resolve() for field in entries.split(b"\0")
         if field.startswith(b"worktree ")]
if not roots or "\n" in str(target) or any(root in target.parents for root in roots):
    sys.exit("keep private artifacts outside the checkout")
print(target)
PYDIR
)
  revision=$(git -C "$root" rev-parse HEAD)
  set -- imu
fi
size_report=0
if [[ ${1:-} == --size-report ]]; then
  size_report=1
  shift
fi
gpx=()
gpx_profile=gnss-demo
if [[ ${1:-} == n16r8-nav && ${2:-} == --gpx ]]; then
  gpx_profile=n16r8-nav
  shift
fi
if [[ ${1:-} == --gpx ]]; then
  shift
  gpx=("$@")
  (( ${#gpx[@]} )) || { echo 'Expected GPX file and --turn INDEX:DIRECTION' >&2; exit 2; }
  set -- "$gpx_profile"
fi
if (($# == 0)); then set -- imu sd gnss; fi
for profile; do
  case "$profile" in imu|sd|gnss|gnss-demo|gnss-imu-nav|gnss-imu|gnss-sd|gnss-sd-async|gnss-sd-nav|n16r8-async|n16r8-ble|n16r8-nav|n16r8-gpx|n16r8-lcd) ;; *) printf 'Unknown profile: %s\n' "$profile" >&2; exit 2 ;; esac
done

scratch="$(mktemp -d)"
trap 'rm -rf -- "$scratch"' EXIT
if [[ -n "$delivery" ]]; then
  mkdir "$scratch/snapshot"
  git -C "$root" archive "$revision" -- . | tar -x -C "$scratch/snapshot"
  root="$scratch/snapshot"
fi
mkdir "$scratch/source"
# Copy only source and pinned inputs; do not carry a previous sdkconfig or build.
cp -R "$root/include" "$root/src" "$root/third_party" "$scratch/source/"
if (( ${#gpx[@]} )); then
  python "$root/tools/gpx_demo.py" "${gpx[@]}" > "$scratch/source/include/motolink/demo_primary.inc"
fi
mkdir "$scratch/source/espidf"
cp -R "$root/espidf/main" "$root/espidf/CMakeLists.txt" "$root/espidf/partitions.csv" \
      "$root/espidf/"sdkconfig*.defaults "$scratch/source/espidf/"
cd "$scratch/source/espidf"

while (($#)); do
  profile=$1
  shift
  build="$scratch/build-$profile"
  config="$scratch/sdkconfig-$profile"
  log="$scratch/$profile.log"
  defaults="sdkconfig.defaults;sdkconfig.bench.defaults;sdkconfig.bench.$profile.defaults"
  if [[ "$profile" == n16r8-* ]]; then
    defaults="sdkconfig.defaults;sdkconfig.bench.defaults;sdkconfig.bench.gnss-sd-async.defaults;sdkconfig.bench.n16r8-async.defaults"
    if [[ "$profile" != n16r8-async ]]; then
      defaults+=";sdkconfig.bench.n16r8-ble.defaults"
      if [[ "$profile" != n16r8-ble ]]; then defaults+=";sdkconfig.bench.n16r8-nav.defaults"; fi
      if [[ "$profile" == n16r8-gpx || "$profile" == n16r8-lcd ]]; then
        defaults+=";sdkconfig.bench.n16r8-gpx.defaults"
      fi
      if [[ "$profile" == n16r8-lcd ]]; then defaults+=";sdkconfig.bench.n16r8-lcd.defaults"; fi
    fi
  elif [[ "$profile" == gnss-sd-nav ]]; then
    defaults="sdkconfig.defaults;sdkconfig.bench.defaults;sdkconfig.bench.gnss-sd-async.defaults;sdkconfig.bench.gnss-demo.defaults"
  fi
  printf 'Building %s...\n' "$profile" >&2
  configure=()
  if [[ ! -f "$build/CMakeCache.txt" ]]; then
    configure=(-D "SDKCONFIG=$config" -D "SDKCONFIG_DEFAULTS=$defaults")
  fi
  if ! idf.py -B "$build" "${configure[@]}" build >"$log" 2>&1; then
    tail -100 "$log" >&2
    exit 1
  fi
  if (( size_report )) || [[ "$profile" == n16r8-* ]]; then
    xtensa-esp32s3-elf-size -A "$build/motolink.elf" | awk '$1 ~ /^\.dram0\.(data|bss|noinit)$/ {print $1, $2}' >&2
  fi
  python -m esptool --chip esp32s3 image_info --version 2 "$build/motolink.bin" >"$scratch/image"
  grep -Eq '^Checksum: .+\(valid\)' "$scratch/image"
  grep -Eq '^Validation hash: .+\(valid\)' "$scratch/image"
  python "$root/tools/verify_bench_profile.py" "$profile" "$build" >"$scratch/report"
  KEEP_IMU="$delivery" python - "$scratch/report" "$scratch/image" "$build/motolink.elf" "$log" <<'PYIDENTITY'
import hashlib
import os
import json
from pathlib import Path
import re
import sys

report_file, image_info, elf, build_log = map(Path, sys.argv[1:])
report = json.loads(report_file.read_text())
# Surface IDF 5.4.1 check_sizes.py output before the temporary log is removed.
# The check uses the generated partition table, including SDK defaults.
sizes = re.findall(
    r"motolink\.bin binary size (0x[0-9a-f]+) bytes\. Smallest app partition is "
    r"(0x[0-9a-f]+) bytes\. (0x[0-9a-f]+) bytes",
    build_log.read_text(errors="replace"))
if len(sizes) != 1:
    sys.exit(f"{report['profile']}: expected one ESP-IDF app partition size result")
used, capacity, free = (int(value, 16) for value in sizes[0])
if used != report["bytes"] or used + free != capacity:
    sys.exit(f"{report['profile']}: inconsistent application size report")
report.update(app_partition_bytes=capacity, app_free_bytes=free)
if os.environ["KEEP_IMU"] or report["profile"] in ("n16r8-nav", "n16r8-ble", "n16r8-gpx", "n16r8-lcd"):
    for name, limit in (("bootloader/bootloader.bin", 0x8000),
                        ("partition_table/partition-table.bin", 0x1000)):
        artifact = (elf.parent / name).read_bytes()
        if not 0 < len(artifact) <= limit:
            sys.exit(f"invalid bench artifact size: {name}")
        report[name] = {"bytes": len(artifact), "sha256": hashlib.sha256(artifact).hexdigest()}
if report["profile"] in {"imu", "gnss-imu-nav", "gnss-imu", "gnss-sd-async", "gnss-sd-nav", "n16r8-async", "n16r8-ble", "n16r8-nav", "n16r8-gpx", "n16r8-lcd"}:
    digest = hashlib.sha256()
    with elf.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    expected = digest.hexdigest()
    found = re.findall(r"^ELF file SHA256: ([0-9a-f]{64})$", image_info.read_text(), re.M)
    if found != [expected]:
        sys.exit(f"Embedded ELF digest {found!r} differs from the built motolink.elf ({expected})")
    report["elf_sha256"] = expected
report_file.write_text(json.dumps(report, sort_keys=True) + "\n")
PYIDENTITY
  if [[ -n "$delivery" ]]; then
    python -B "$root/tools/bench_manifest.py" imu "$revision" "$scratch/report" \
      --create "$version" --bin "$build/motolink.bin" > "$scratch/manifest.json"
    mkdir -m 700 -- "$delivery"
    mkdir "$delivery/bootloader" "$delivery/partition_table"
    for file in motolink.bin motolink.elf bootloader/bootloader.bin partition_table/partition-table.bin; do
      (set -C; cat "$build/$file" > "$delivery/$file")
    done
    python -B "$root/tools/bench_manifest.py" imu "$revision" "$scratch/manifest.json" \
      --imu-artifacts "$delivery" >/dev/null
    (set -C; cat "$scratch/manifest.json" > "$delivery/manifest.json")
  fi
  cat "$scratch/report"
  if (( size_report )); then
    printf 'ESP-IDF size report %s\n' "$profile" >&2
    python -m esp_idf_size --archives --format csv "$build/motolink.map" >&2
    python -m esp_idf_size --files --format csv "$build/motolink.map" >&2
  fi
  # Only reuse a tree created for the same profile during this invocation.
  if [[ " $* " != *" $profile "* ]]; then
    rm -rf -- "$build"
    rm -f -- "$config" "$config.old"
  fi
done
