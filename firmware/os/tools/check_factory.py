"""Read-only check of an IDF app-only bench plan. Never open a device."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def check(config, plan, size):
    if (config.get("IDF_TARGET") != "esp32s3" or
            config.get("PARTITION_TABLE_SINGLE_APP") is not True or
            config.get("PARTITION_TABLE_OFFSET") != 0x8000 or
            config.get("ESPTOOLPY_FLASHSIZE") != "16MB" or
            any(config.get(k) is not False for k in ("BOOTLOADER_APP_ROLLBACK_ENABLE",
                                        "SECURE_BOOT", "SECURE_FLASH_ENC_ENABLED"))):
        raise ValueError("outside supported bench configuration")
    if not 0 < size <= 0x100000:
        raise ValueError("outside factory slot")
    if plan.split() != ["--flash_mode", "dio", "--flash_freq", "80m",
                       "--flash_size", "16MB", "0x10000", "motolink.bin"]:
        raise ValueError("expected only the factory application")


def compare_layout(active, candidate):
    """Compare a generated 16 MiB bench table and a proposed CSV offline."""
    tables = Path(os.environ["IDF_PATH"]) / "components/partition_table"
    expected = subprocess.check_output([sys.executable, tables / "gen_esp32part.py",
                                        "--quiet", tables / "partitions_singleapp.csv"])
    if active.read_bytes() != expected:
        raise ValueError("expected the generated single-app bench table")
    sys.path.insert(0, str(tables))
    try:
        import gen_esp32part as idf
    finally:
        sys.path.pop(0)
    idf.offset_part_table = 0x8000
    try:
        current = idf.PartitionTable.from_binary(expected)
        proposed = idf.PartitionTable.from_csv(candidate.read_text())
        proposed.verify()
        proposed.verify_size_fits(16 << 20)
        proposed.to_binary()  # Also enforce IDF table length and field limits.
        for region in current:
            if region.type == idf.DATA_TYPE and not any(
                    p.to_binary() == region.to_binary() for p in proposed):
                raise ValueError(f"persistent region changed: {region.name}")
        return proposed.flash_size()
    except idf.InputError as error:
        raise ValueError(str(error).split(". Change the flash size")[0]) from error


def main():
    if sys.argv[1:2] == ["--compare-layout"]:
        cli = argparse.ArgumentParser(description=compare_layout.__doc__)
        cli.add_argument("--compare-layout", nargs=2, type=Path, metavar=("ACTIVE_BIN", "CANDIDATE_CSV"))
        try:
            end = compare_layout(*cli.parse_args().compare_layout)
        except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
            cli.exit(1, f"layout rejected: {error}\n")
        print(f"16 MiB single-app baseline, candidate end {end:#x}, NVS and PHY unchanged. "
              "Geometry only, no OTA or migration approval.")
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=("n16r8-nav", "n16r8-ble", "n16r8-gpx", "n16r8-lcd"))
    parser.add_argument("commit")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    root = args.build
    image = root / "motolink.bin"
    try:
        def run(*cmd):
            return subprocess.check_output([sys.executable, *cmd])

        manifest = json.loads(run(HERE / "bench_manifest.py", args.profile, args.commit,
                                  args.manifest, "--bin", image))
        for name in ("bootloader/bootloader.bin", "partition_table/partition-table.bin"):
            artifact = (root / name).read_bytes()
            if not artifact or manifest.get(name) != {
                    "bytes": len(artifact), "sha256": hashlib.sha256(artifact).hexdigest()}:
                raise ValueError(f"missing or mismatched manifest entry: {name}")
        run(HERE / "verify_bench_profile.py", args.profile, root)
        check(json.loads((root / "config/sdkconfig.json").read_text()),
              (root / "app-flash_args").read_text(), image.stat().st_size)
        tables = Path(os.environ["IDF_PATH"]) / "components/partition_table"
        expected = run(tables / "gen_esp32part.py", "--quiet", tables / "partitions_singleapp.csv")
        if not expected or expected != (root / "partition_table/partition-table.bin").read_bytes():
            raise ValueError("unexpected partition table")
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"bench plan rejected: {error}\n")
    print(f"{args.profile}: factory bench only, OTA and rollback unsupported")


if __name__ == "__main__":
    main()
