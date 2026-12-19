"""No device access. Exercise app-only write boundaries and reject extra actions."""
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
