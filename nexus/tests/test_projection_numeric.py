import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from nh_nexus.projection import real, telemetry, observation


class TestNumericProjection(unittest.TestCase):
    def test_real_boundary(self):
        valid = real(0, 120000)
        for value in (0, 120000, 0.5):
            self.assertTrue(valid(value))
        for value in (10**400, -(10**400), float("inf"),
                      float("-inf"), float("nan"), True, None, "1", -1, 120001):
            with self.subTest(value=value):
                self.assertFalse(valid(value))

    def test_telemetry_drops_oversized_rtt(self):
        self.assertEqual(telemetry({"rtt_ms": 10**400, "heap_free": 100}),
                         {"heap_free": 100})

    def test_observation_rejects_oversized_timestamp(self):
        self.assertIsNone(observation({"source": "node", "boot_id": "aabbccdd",
                                       "sequence": 1, "received_at": 10**400}))


if __name__ == "__main__":
    unittest.main()
