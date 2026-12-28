from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_bench_profile import COMMANDS, PROFILES, verify


def baseline(**overrides):
    config = {
        "IDF_TARGET": "esp32s3",
        "MOTOLINK_IMU_SPI_HOST": 2,
        "ESPTOOLPY_FLASHSIZE": "16MB",
        "ESP_CONSOLE_UART_DEFAULT": True,
        "ESP_CONSOLE_UART_NUM": 0,
        "ESP_CONSOLE_UART_BAUDRATE": 115200,
        "ESP_TASK_WDT_EN": True,
        "ESP_TASK_WDT_INIT": True,
        "ESP_TASK_WDT_PANIC": True,
        "ESP_TASK_WDT_TIMEOUT_S": 5,
    }
    config.update(overrides)
    return config


class Profiles(unittest.TestCase):
    def test_allowed(self):
        for profile, config, image in (
            ("imu", {"MOTOLINK_BENCH_BUILD_ID": True, "MOTOLINK_BLE_ENABLED": True, "MOTOLINK_IMU_ENABLED": True,
                     "MOTOLINK_IMU_POLL_STATS": True}, b"xBENCH_INFO\0IMU_POLL_STATS\0IMU_NOTIFY_STATS\0IMU_HEALTH\0"),
            ("gnss-imu", {"MOTOLINK_BENCH_BUILD_ID": True, "MOTOLINK_GNSS_ENABLED": True, "MOTOLINK_GNSS_RX_GUARD": True, "MOTOLINK_BENCH_STACK_STATS": True, "MOTOLINK_IMU_ENABLED": True,
                          "MOTOLINK_BLE_ENABLED": True, "MOTOLINK_IMU_POLL_STATS": True},
             b"xBENCH_INFO\0BENCH_STACK\0GNSS_STATS\0IMU_POLL_STATS\0IMU_NOTIFY_STATS\0IMU_HEALTH\0"),
            ("gnss-demo", {"MOTOLINK_GNSS_ENABLED": True, "MOTOLINK_GNSS_RX_GUARD": True,
                           "MOTOLINK_GNSS_DEMO_ROUTE": True}, b"xGNSS_STATS\0DEMO route %s %lu m"),
            ("gnss", {"MOTOLINK_GNSS_ENABLED": True}, b"xGNSS_STATS\0"),
            ("gnss-sd", {"MOTOLINK_GNSS_ENABLED": True, "MOTOLINK_STORAGE_ENABLED": True,
                         "MOTOLINK_GNSS_STORAGE_PROBE": True, "MOTOLINK_GNSS_TRIP_BENCH": True, "FATFS_LFN_HEAP": True},
             b"xGNSS_STATS\0GNSS_SD_CAPTURE\0GNSS_TRIP_START\0GNSS_TRIP_STOP\0"),
            ("gnss-sd-async", {"MOTOLINK_NAV_RASTER_BENCH": True, "MOTOLINK_BENCH_BUILD_ID": True, "MOTOLINK_GNSS_ENABLED": True, "MOTOLINK_GNSS_RX_GUARD": True, "MOTOLINK_BENCH_STACK_STATS": True, "MOTOLINK_STORAGE_ENABLED": True,
                               "MOTOLINK_GNSS_TRIP_BENCH": True, "MOTOLINK_GNSS_TRIP_ASYNC_BENCH": True,
                               "FATFS_LFN_HEAP": True},
             b"xBENCH_INFO\0BENCH_STACK\0GNSS_STATS\0GNSS_TRIP_START\0GNSS_TRIP_STOP\0GNSS_TRIP_DISPLAY\0GNSS_TIME\0STORAGE_CAPACITY\0DTC_REPLAY\0NAV_RASTER\0NAV_REPLAY\0NAV_REPLAY ARROW\0NAV_REPLAY MINIMAP\0gnss_sd\0"),
            ("sd", {"MOTOLINK_STORAGE_ENABLED": True, "MOTOLINK_STORAGE_PROBE": True,
                    "MOTOLINK_BLE_ENABLED": True, "FATFS_LFN_HEAP": True}, b"xSD_TEST\0"),
        ):
            result = verify(profile, baseline(**config), image)
            self.assertEqual((result["profile"], result["bytes"]), (profile, len(image)))

    def test_startup_diagnostics(self):
        nav = {"n16r8-nav", "n16r8-gpx", "n16r8-lcd"}
        expected = {b"BENCH_MODULES\0": nav | {"n16r8-async", "n16r8-ble"},
                    b"GNSS_RX\0": nav, b"GNSS_QUALITY\0": nav}
        for profile, flags in PROFILES.items():
            config = baseline(FATFS_LFN_HEAP=True, **{"MOTOLINK_" + f: True for f in flags})
            image = b"".join(m for m, owners in COMMANDS.items()
                             if profile in owners and m not in expected)
            if "GNSS_DEMO_ROUTE" in flags:
                image += b"DEMO route "
            image += b"".join(m for m, owners in expected.items() if profile in owners)
            verify(profile, config, image)
            for marker, owners in expected.items():
                wrong = image.replace(marker, b"") if profile in owners else image + marker
                with self.subTest(profile=profile, marker=marker):
                    with self.assertRaisesRegex(ValueError, marker[:-1].decode()):
                        verify(profile, config, wrong)

    def test_previous_spi_host_is_not_a_reference_imu_build(self):
        for profile in ("imu", "n16r8-lcd"):
            config = baseline(FATFS_LFN_HEAP=True, MOTOLINK_IMU_SPI_HOST=1,
                              **{"MOTOLINK_" + f: True for f in PROFILES[profile]})
            image = b"".join(marker for marker, owners in COMMANDS.items() if profile in owners)
            if profile == "n16r8-lcd":
                image += b"DEMO route "
            with self.subTest(profile=profile):
                with self.assertRaisesRegex(ValueError, "MOTOLINK_IMU_SPI_HOST"):
                    verify(profile, config, image)

    def test_runtime_overlays(self):
        profiles = ("n16r8-nav", "n16r8-gpx", "n16r8-lcd")
        config = baseline(FATFS_LFN_HEAP=True, **{
            "MOTOLINK_" + flag: True for flag in PROFILES["n16r8-nav"]})
        image = b"DEMO route " + b"".join(
            marker for marker, owners in COMMANDS.items() if "n16r8-nav" in owners)
        variants = [(config.copy(), image)]
        for flag, extra in (("GPX", b"GPX_LOAD 3 LEFT\0BENCH_STACK_SD\0"),
                            ("LCD", b"BENCH_STACK_LCD\0BENCH_LCD\0IMU_TIMING\0")):
            config["MOTOLINK_N16R8_" + flag + "_BENCH"] = True
            image += extra
            variants.append((config.copy(), image))
        for marker in (b"BENCH_LCD\0", b"IMU_TIMING\0"):
            with self.assertRaisesRegex(ValueError, marker[:-1].decode()):
                verify("n16r8-lcd", config, image.replace(marker, b""))
            with self.assertRaisesRegex(ValueError, marker[:-1].decode()):
                verify("n16r8-gpx", variants[1][0], variants[1][1] + marker)
        for i, profile in enumerate(profiles):
            verify(profile, *variants[i])
            for j, (other, binary) in enumerate(variants):
                if i != j:
                    with self.assertRaises(ValueError):
                        verify(profile, other, variants[i][1])
                    with self.assertRaises(ValueError):
                        verify(profile, variants[i][0], binary)

    def test_rejects_mixed_and_missing(self):
        config = baseline(MOTOLINK_GNSS_ENABLED=True)
        for modified, image in (
            (dict(config, MOTOLINK_IMU_ENABLED=True), b"xGNSS_STATS\0"),
            (config, b"xGNSS_STATS\0SD_TEST\0"),
            (config, b"xGNSS_STATS\0BENCH_STACK\0"),
            (config, b"xGNSS_STATS\0BENCH_INFO\0"),
            (config, b"xGNSS_STATS\0GNSS_TIME\0"),
            (config, b"xGNSS_STATS\0NAV_REPLAY\0"),
            (config, b"xGNSS_STATS\0DTC_REPLAY\0"),
            (config, b"xGNSS_STATS\0GNSS_TRIP_START\0"),
            (config, b"xGNSS_STATS\0IMU_POLL_STATS\0"),
            (config, b"xGNSS_STATS\0GNSS_SD_CAPTURE\0GNSS_TRIP_START\0GNSS_TRIP_STOP\0"),
            (config, b"xGNSS_STATS\0DEMO route %s %lu m"),
            (dict(config, MOTOLINK_GNSS_DEMO_ROUTE=True), b"xGNSS_STATS\0"),
            (config, b"missing"),
            (dict(config, IDF_TARGET="esp32c3"), b"xGNSS_STATS\0"),
        ):
            with self.assertRaises(ValueError):
                verify("gnss", modified, image)


    def test_requires_boot_and_console_configuration(self):
        for key, wrong in (
            ("ESPTOOLPY_FLASHSIZE", "4MB"),
            ("ESP_CONSOLE_UART_DEFAULT", False),
            ("ESP_CONSOLE_UART_NUM", False),  # bool is not an integer SDK option.
            ("ESP_CONSOLE_UART_NUM", 1),
            ("ESP_CONSOLE_UART_BAUDRATE", 9600),
            ("ESP_TASK_WDT_EN", False),
            ("ESP_TASK_WDT_INIT", False),
            ("ESP_TASK_WDT_PANIC", False),
            ("ESP_TASK_WDT_TIMEOUT_S", 10),
        ):
            with self.subTest(key=key, bad=wrong):
                config = baseline(MOTOLINK_GNSS_ENABLED=True)
                config[key] = wrong
                with self.assertRaisesRegex(ValueError, key):
                    verify("gnss", config, b"GNSS_STATS\0")
        config = baseline(MOTOLINK_GNSS_ENABLED=True)
        del config["ESP_CONSOLE_UART_NUM"]
        with self.assertRaisesRegex(ValueError, "ESP_CONSOLE_UART_NUM"):
            verify("gnss", config, b"GNSS_STATS\0")

if __name__ == "__main__":
    unittest.main()
