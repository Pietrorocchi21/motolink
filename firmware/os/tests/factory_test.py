"""No device access. Exercise app-only write boundaries and reject extra actions."""
import os
import subprocess
import tempfile
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_factory import check

CONFIG = dict(IDF_TARGET="esp32s3", PARTITION_TABLE_SINGLE_APP=True,
              PARTITION_TABLE_OFFSET=0x8000, ESPTOOLPY_FLASHSIZE="16MB",
              BOOTLOADER_APP_ROLLBACK_ENABLE=False, SECURE_BOOT=False,
              SECURE_FLASH_ENC_ENABLED=False)
HEADER = "--flash_mode dio --flash_freq 80m --flash_size 16MB\n"
APP = "0x10000 motolink.bin"


class Factory(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("IDF_PATH"), "needs ESP-IDF partition tool")
    def test_layout_cli(self):
        tables = Path(os.environ["IDF_PATH"]) / "components/partition_table"
        tool = Path(__file__).resolve().parents[1] / "tools/check_factory.py"
        with tempfile.TemporaryDirectory() as folder:
            active = Path(folder) / "active.bin"
            csv = Path(folder) / "proposal.csv"
            subprocess.run([sys.executable, tables / "gen_esp32part.py", "--quiet",
                            tables / "partitions_singleapp.csv", active], check=True)

            def run():
                return subprocess.run([sys.executable, "-B", tool, "--compare-layout", active, csv],
                                      capture_output=True, text=True)

            valid = ("nvs,data,nvs,0x9000,24K,\nphy_init,data,phy,0xf000,4K,\n"
                     "ota_0,app,ota_0,0x10000,1M,\nota_1,app,ota_1,0x110000,1M,\n"
                     "otadata,data,ota,0x210000,8K,\n")
            csv.write_text(valid)
            self.assertEqual(run().returncode, 0)
            for old, new, reason in (("24K", "16K,\nother,data,spiffs,0xd000,8K", "nvs"), ("phy_init", "other", "phy_init"),
                                     ("0x210000", "0x1000000", "does not fit")):
                csv.write_text(valid.replace(old, new))
                result = run()
                self.assertEqual(result.returncode, 1)
                self.assertIn(reason, result.stderr)

    def test_sector_footprint(self):
        # Synthetic 16 MiB only. Model whole-sector erasure before programming.
        edges = (0, 0x8000, 0x9000, 0xf000, 0x10000, 0x110000, 0x1000000)
        original = b"".join(bytes([i]) * (end - start)
                            for i, (start, end) in enumerate(zip(edges, edges[1:]), 1))
        plan = HEADER + APP
        for size in (940752, 0x100000):
            check(CONFIG, plan, size)
            image = bytearray(original)
            start = int(plan.split()[-2], 16)
            end = start + size
            limit = (end + 4095) & ~4095
            image[start:limit] = b"\xff" * (limit - start)
            image[start:end] = b"\xa5" * size
            self.assertEqual(image[start:end], b"\xa5" * size)
            self.assertEqual(len(image), len(original))
            for lo, hi in zip(edges, edges[1:]):
                if lo != 0x10000:
                    self.assertTrue(image[lo:hi] == original[lo:hi], hex(lo))
        with self.assertRaises(ValueError):
            check(CONFIG, plan + " --erase-all", 940752)

    def test_boundary(self):
        check(CONFIG, HEADER + APP, 0x100000)
        for size in (0, 0x100001):
            with self.assertRaises(ValueError):
                check(CONFIG, HEADER + APP, size)

    def test_other_regions(self):
        for plan in ("0x9000 motolink.bin", "0xf000 motolink.bin", APP + "\n0x9000 data",
                     "0x10000 other.bin", "0x710000 motolink.bin", APP + "\n" + APP):
            with self.assertRaises(ValueError):
                check(CONFIG, HEADER + plan, 100)

    def test_other_layout(self):
        with self.assertRaises(ValueError):
            check(dict(CONFIG, PARTITION_TABLE_SINGLE_APP=False), HEADER + APP, 100)


if __name__ == "__main__":
    unittest.main()
