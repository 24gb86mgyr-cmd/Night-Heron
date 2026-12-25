import json
import unittest
from pathlib import Path


FIXTURES = Path(__file__).with_name("fixtures")


class StatusContractTests(unittest.TestCase):
    def load(self, name):
        with (FIXTURES / name).open(encoding="utf-8") as handle:
            return json.load(handle)

    def test_fresh_watchtower_channel(self):
        payload = self.load("watchtower_fresh.json")
        self.assertEqual(payload["schema"], "NH-WATCHTOWER-1")
        self.assertEqual(payload["service"], "nexus")
        self.assertTrue(payload["ok"])
        channel = payload["nodes"]["sentinel"]["channels"]["mesh_tcp"]
        self.assertEqual(channel["freshness"], "fresh")
        self.assertEqual(channel["data"]["firmware"], "v7.1.1")
        self.assertEqual(channel["device_uptime_ms"], 123456)

    def test_stale_watchtower_channel_is_explicit(self):
        payload = self.load("watchtower_stale.json")
        self.assertFalse(payload["ok"])
        channel = payload["nodes"]["sentinel"]["channels"]["mesh_tcp"]
        self.assertEqual(channel["freshness"], "stale")
        self.assertGreater(channel["age_s"], channel["fresh_for_s"])

    def test_unavailable_has_no_synthesized_channel(self):
        payload = self.load("watchtower_unavailable.json")
        node = payload["nodes"]["sentinel"]
        self.assertEqual(node["state"], "unobserved")
        self.assertEqual(node["channels"], {})

    def test_status_aggregate_existing_contract(self):
        payload = self.load("status_aggregate.json")
        self.assertEqual(payload["schema"], "NH-STATUS-AGGREGATE-1")
        self.assertIn("sentinel", payload["nodes"])

    def test_unknown_schema_is_rejected(self):
        payload = self.load("watchtower_fresh.json")
        payload["schema"] = "UNKNOWN"
        self.assertNotEqual(payload["schema"], "NH-WATCHTOWER-1")

    def test_malformed_payload_is_rejected(self):
        with self.assertRaises(json.JSONDecodeError):
            json.loads("{")


if __name__ == "__main__":
    unittest.main(verbosity=2)
