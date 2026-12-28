"""Check which features and diagnostic commands made it into a bench image."""

import argparse
import hashlib
import json
from pathlib import Path

PROFILES = {
    "gnss-imu": {"BENCH_BUILD_ID", "GNSS_ENABLED", "GNSS_RX_GUARD", "BENCH_STACK_STATS", "IMU_ENABLED", "BLE_ENABLED", "IMU_POLL_STATS"},
    "imu": {"BENCH_BUILD_ID", "IMU_ENABLED", "BLE_ENABLED", "IMU_POLL_STATS"},
    "sd": {"STORAGE_ENABLED", "STORAGE_PROBE", "BLE_ENABLED"},
    "gnss-demo": {"GNSS_ENABLED", "GNSS_RX_GUARD", "GNSS_DEMO_ROUTE"},
    "gnss": {"GNSS_ENABLED"},
    "gnss-sd-async": {"NAV_RASTER_BENCH", "BENCH_BUILD_ID", "GNSS_ENABLED", "GNSS_RX_GUARD", "BENCH_STACK_STATS", "STORAGE_ENABLED", "GNSS_TRIP_BENCH", "GNSS_TRIP_ASYNC_BENCH"},
    "gnss-sd": {"GNSS_ENABLED", "STORAGE_ENABLED", "GNSS_STORAGE_PROBE", "GNSS_TRIP_BENCH"},
}
PROFILES["gnss-imu-nav"] = PROFILES["gnss-imu"] | {"GNSS_DEMO_ROUTE", "BENCH_INTERNAL_HEAP"}
PROFILES["gnss-sd-nav"] = PROFILES["gnss-sd-async"] | PROFILES["gnss-demo"]
PROFILES["n16r8-async"] = PROFILES["gnss-sd-async"] | {"IMU_ENABLED", "N16R8_CANDIDATE"}
PROFILES["n16r8-ble"] = PROFILES["n16r8-async"] | {"BLE_ENABLED", "N16R8_BLE_BENCH"}
PROFILES["n16r8-nav"] = PROFILES["n16r8-ble"] | {"GNSS_DEMO_ROUTE", "BENCH_INTERNAL_HEAP", "IMU_POLL_STATS"}
PROFILES["n16r8-gpx"] = PROFILES["n16r8-nav"] | {"N16R8_GPX_BENCH"}
PROFILES["n16r8-lcd"] = PROFILES["n16r8-gpx"] | {"N16R8_LCD_BENCH"}
FLAGS = set().union(*PROFILES.values(), {"BLE_CLIENT_ENABLED", "POWER_MONITOR", "CAN_ENABLED", "LOCAL_GPX_BENCH", "TRIP_MARK_BENCH"})
COMMANDS = {
    b"BENCH_MODULES\0": {"n16r8-async", "n16r8-ble", "n16r8-nav"},
    b"GNSS_RX\0": {"n16r8-nav"},
    b"GNSS_QUALITY\0": {"n16r8-nav"},
    b"GPX_LOAD 3 LEFT\0": {"n16r8-gpx", "n16r8-lcd"},
    b"BENCH_STACK_SD\0": {"n16r8-gpx", "n16r8-lcd"},
    b"BENCH_STACK_LCD\0": {"n16r8-lcd"},
    b"BENCH_LCD\0": {"n16r8-lcd"},
    b"IMU_TIMING\0": {"n16r8-lcd"},
    b"BENCH_INFO\0": {"imu", "gnss-imu", "gnss-sd-async"},
    b"BENCH_STACK\0": {"gnss-imu", "gnss-sd-async"},
    b"IMU_POLL_STATS\0": {"imu", "gnss-imu", "n16r8-nav"},
    b"IMU_HEALTH\0": {"imu", "gnss-imu", "n16r8-nav"},
    b"IMU_NOTIFY_STATS\0": {"imu", "gnss-imu", "n16r8-nav"},
    b"SD_TEST\0": {"sd"},
    b"GNSS_STATS\0": {"gnss", "gnss-demo", "gnss-imu", "gnss-sd", "gnss-sd-async"},
    b"STORAGE_CAPACITY\0": {"gnss-sd-async"},
    b"GNSS_SD_CAPTURE\0": {"gnss-sd"},
    b"GNSS_TRIP_START\0": {"gnss-sd", "gnss-sd-async"},
    b"GNSS_TRIP_STOP\0": {"gnss-sd", "gnss-sd-async"},
    b"GNSS_TIME\0": {"gnss-sd-async"},
    b"DTC_REPLAY\0": {"gnss-sd-async"},
    b"NAV_RASTER\0": {"gnss-sd-async"},
    b"NAV_REPLAY\0": {"gnss-sd-async"},
    b"NAV_REPLAY ARROW\0": {"gnss-sd-async"},
    b"NAV_REPLAY MINIMAP\0": {"gnss-sd-async"},
    b"GNSS_TRIP_DISPLAY\0": {"gnss-sd-async"},
    b"gnss_sd\0": {"gnss-sd-async"},
}


for owners in COMMANDS.values():
    if "gnss-imu" in owners:
        owners.add("gnss-imu-nav")
    if "gnss-sd-async" in owners:
        owners.update({"gnss-sd-nav", "n16r8-async", "n16r8-ble", "n16r8-nav"})
    if "n16r8-nav" in owners:
        owners.update({"n16r8-gpx", "n16r8-lcd"})

# Fixed contract of the reference bench images, not of future production
# boards. Validate the effective SDK configuration, not the defaults files.
BENCH_REQUIREMENTS = {
    "ESPTOOLPY_FLASHSIZE": "16MB",
    "ESP_CONSOLE_UART_DEFAULT": True,
    "ESP_CONSOLE_UART_NUM": 0,
    "ESP_CONSOLE_UART_BAUDRATE": 115200,
    "ESP_TASK_WDT_EN": True,
    "ESP_TASK_WDT_INIT": True,
    "ESP_TASK_WDT_PANIC": True,
    "ESP_TASK_WDT_TIMEOUT_S": 5,
}

def verify(profile, config, image):
    if config.get("IDF_TARGET") != "esp32s3":
        raise ValueError("unexpected IDF target")
    requirements = BENCH_REQUIREMENTS
    if "IMU_ENABLED" in PROFILES[profile]:
        # A generated sdkconfig takes precedence over the reference defaults.
        requirements = dict(requirements, MOTOLINK_IMU_SPI_HOST=2)
    for key, expected in requirements.items():
        actual = config.get(key)
        if type(actual) is not type(expected) or actual != expected:
            raise ValueError(f"{profile}: {key} must be {expected!r}, found {actual!r}")
    actually_enabled = {flag for flag in FLAGS if config.get(f"MOTOLINK_{flag}")}
    if actually_enabled != PROFILES[profile]:
        raise ValueError(f"{profile}: unexpected enabled switches: {sorted(actually_enabled)}")
    if "STORAGE_ENABLED" in PROFILES[profile] and not config.get("FATFS_LFN_HEAP"):
        raise ValueError("SD profile requires long FAT filenames")
    for marker, owners in COMMANDS.items():
        if (marker in image) != (profile in owners):
            raise ValueError(f"{profile}: unexpected availability of {marker[:-1].decode()}")
    if (b"DEMO route " in image) != ("GNSS_DEMO_ROUTE" in PROFILES[profile]):
        raise ValueError(f"{profile}: unexpected demo route diagnostics")
    if not image:
        raise ValueError("empty firmware image")
    return {"profile": profile, "bytes": len(image), "sha256": hashlib.sha256(image).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("build_dir", type=Path)
    args = parser.parse_args()
    try:
        config = json.loads((args.build_dir / "config" / "sdkconfig.json").read_text())
        image = (args.build_dir / "motolink.bin").read_bytes()
        print(json.dumps(verify(args.profile, config, image), sort_keys=True))
    except (OSError, ValueError) as exc:
        parser.exit(1, f"invalid bench build: {exc}\n")


if __name__ == "__main__":
    main()
