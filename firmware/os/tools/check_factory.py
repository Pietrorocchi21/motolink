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


def main():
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
