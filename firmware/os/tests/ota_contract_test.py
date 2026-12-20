"""Host-only specification. Symbolic regions and synthetic data, no device API."""
import unittest

CHECKS = {"expected_build", "main_loop_progress", "compatible_data"}


class Trial:
    """One proposal with an already confirmed, bootable A and inactive B."""

    def __init__(self):
        self.regions = {key: key.encode() for key in
                        ("boot", "table", "nvs", "phy", "user", "other", "A", "B")}
        self.regions["otadata"] = None  # No selection of B yet.
        self.original = self.regions.copy()
        self.writes = []
        self.running = "A"
        self.ready = False

    @property
    def state(self):
        return self.regions["otadata"]

    def write(self, region, value):
        if region != "otadata" and not (region == "B" and self.running == "A" and self.state is None):
            raise ValueError("outside trial write set")
        self.writes.append(region)
        self.regions[region] = value

    def stage(self, fragment):
        self.write("B", fragment)
        self.ready = fragment == b"synthetic-complete"

    def select(self):
        if not self.ready or self.state is not None or self.running != "A":
            raise ValueError("candidate not eligible")
        self.write("otadata", "NEW")

    def restart(self):
        self.ready = False
        if self.state == "PENDING_VERIFY":
            self.write("otadata", "ABORTED")
        elif self.state == "NEW":
            self.write("otadata", "PENDING_VERIFY")
        self.running = "B" if self.state in ("PENDING_VERIFY", "VALID") else "A"

    def decide(self, checks, fallback_available=True):
        if self.running != "B" or self.state != "PENDING_VERIFY":
            raise ValueError("no pending trial")
        if any(checks.get(key) is False for key in CHECKS):
            if not fallback_available:
                raise ValueError("return unavailable")
            self.write("otadata", "INVALID")
            self.restart()
        elif all(checks.get(key) is True for key in CHECKS):
            self.write("otadata", "VALID")
        # Incomplete evidence leaves B unconfirmed.


class Contract(unittest.TestCase):
    def setUp(self):
        self.model = Trial()

    def tearDown(self):
        m = self.model
        self.assertLessEqual(set(m.writes), {"B", "otadata"})
        for key in m.regions.keys() - {"B", "otadata"}:
            self.assertEqual(m.regions[key], m.original[key], key)

    def pending(self):
        m = self.model
        m.stage(b"synthetic-complete")
        m.select()
        self.assertEqual((m.running, m.state), ("A", "NEW"))
        m.restart()
        self.assertEqual((m.running, m.state), ("B", "PENDING_VERIFY"))
        return m

    def test_partial_interrupted(self):
        m = self.model
        m.stage(b"synthetic-")
        with self.assertRaises(ValueError):
            m.select()
        m.restart()
        self.assertEqual((m.running, m.writes), ("A", ["B"]))

    def test_complete_but_not_selected(self):
        m = self.model
        m.stage(b"synthetic-complete")
        m.restart()
        self.assertEqual((m.running, m.state), ("A", None))

    def test_missing_evidence_then_reset(self):
        m = self.pending()
        m.decide({"expected_build": True, "main_loop_progress": True})
        self.assertEqual(m.state, "PENDING_VERIFY")
        m.restart()
        m.restart()
        self.assertEqual((m.running, m.state), ("A", "ABORTED"))

    def test_confirmed(self):
        m = self.pending()
        m.decide(dict.fromkeys(CHECKS, True))
        m.restart()
        self.assertEqual((m.running, m.state), ("B", "VALID"))
        with self.assertRaises(ValueError):
            m.stage(b"replacement")

    def test_explicit_failure(self):
        m = self.pending()
        m.decide({"compatible_data": False})
        self.assertEqual((m.running, m.state), ("A", "INVALID"))

    def test_no_assumed_return(self):
        m = self.pending()
        with self.assertRaisesRegex(ValueError, "return unavailable"):
            m.decide({"main_loop_progress": False}, fallback_available=False)
        self.assertEqual((m.running, m.state), ("B", "PENDING_VERIFY"))

    def test_protected_regions_refused(self):
        m = self.model
        for key in m.regions.keys() - {"B", "otadata"}:
            with self.assertRaises(ValueError):
                m.write(key, b"changed")
        self.assertEqual(m.writes, [])


if __name__ == "__main__":
    unittest.main()
