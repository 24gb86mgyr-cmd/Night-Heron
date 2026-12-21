"""Protocol fixtures only: no claim about physical Zigbee/Thread operation."""
import copy
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from test_nexus import Base, FakeC5
from nh_nexus import nhmesh
from nh_nexus.fabric import Sentinel
from nh_nexus.observer import Observer, Target


class TestObserverJobValidation(Base):
    def run_fixture(self, alter=lambda cmd, records: records, elapsed=0, timeout=120):
        c5 = FakeC5()
        c5.close()
        target = Target(Sentinel("sentinel", "fixture"), proto="zb")
        clock = [1000.0]
        calls = []

        def request(host, cmd, port, deadline):
            calls.append((cmd, deadline))
            records = alter(cmd, copy.deepcopy(c5.answer(cmd)))
            clock[0] += elapsed
            lines = [json.dumps(x) for x in records]
            return nhmesh.Reply("fixture", lines, 1.0, records)

        obs = Observer(self.ch, [target], request=request,
                       clock=lambda: clock[0],
                       sleep=lambda s: clock.__setitem__(0, clock[0] + s))
        return obs.run_job(target, "MESH START ZB SCAN", timeout=timeout), calls

    def assert_not_completed(self):
        job = self.ch.db.execute("SELECT state,code FROM jobs").fetchall()
        self.assertFalse(any(state == "done" and code == "OK" for state, code in job))
        self.assertGreater(self.ch.stats()["transport_events"], 0)

    def test_valid_job(self):
        result, calls = self.run_fixture()
        self.assertEqual(result, "done")
        self.assertEqual(self.ch.stats()["observations"], 4)
        self.assertEqual(self.ch.stats()["jobs"], 1)
        self.assertTrue(calls[-1][0].startswith("MESH PAGE "))

    def test_successful_zero_beacon_scan(self):
        # Hardware qualification observed a completed scan with no beacons.
        def alter(cmd, r):
            if cmd.startswith("MESH POLL") and r[1]["state"] == "done":
                r[1].update(records=0, pages=0)
            return r
        result, calls = self.run_fixture(alter)
        self.assertEqual(result, "done")
        self.assertFalse(any(cmd.startswith("MESH PAGE") for cmd, _ in calls))
        self.assertEqual(self.ch.db.execute("SELECT state,code,records FROM jobs").fetchall(),
                         [("done", "OK", 0)])

    def test_real_timeout_shape_is_not_a_successful_scan(self):
        def alter(cmd, r):
            if cmd.startswith("MESH POLL") and r[1]["state"] == "done":
                r[1].update(state="failed", code="TIMEOUT", records=0, pages=0)
            return r
        result, calls = self.run_fixture(alter)
        self.assertEqual(result, "failed")
        self.assertFalse(any(cmd.startswith("MESH PAGE") for cmd, _ in calls))
        self.assertEqual(self.ch.db.execute("SELECT state,code,records FROM jobs").fetchall(),
                         [("failed", "TIMEOUT", 0)])

    def test_missing_mutation_flag_is_rejected(self):
        def alter(cmd, r):
            if cmd.startswith("MESH START"):
                r[1].pop("mut")
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_unexpected_mutation_in_page_is_rejected(self):
        def alter(cmd, r):
            if cmd.startswith("MESH PAGE"):
                r[1]["mut"] = True
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_rejected_page(self):
        def alter(cmd, r):
            if cmd.startswith("MESH PAGE"):
                return [dict(r[0], ok=False, code="INVALID")]
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_missing_result_rows(self):
        def alter(cmd, r):
            return [r[0], r[1], r[-1]] if cmd.startswith("MESH PAGE") else r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_wrong_page_descriptor(self):
        def alter(cmd, r):
            if cmd.startswith("MESH PAGE"):
                r[-1]["page"] = 2
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_changed_job_identity(self):
        def alter(cmd, r):
            if cmd.startswith("MESH POLL"):
                r[1]["job"] = "9f3a12bc-9"
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_invalid_start_token(self):
        def alter(cmd, r):
            if cmd.startswith("MESH START"):
                r[1].pop("job")
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_missing_poll_job(self):
        def alter(cmd, r):
            return r[:1] if cmd.startswith("MESH POLL") else r
        self.assertNotEqual(self.run_fixture(alter, timeout=5)[0], "done")
        self.assert_not_completed()

    def test_non_ok_terminal_job(self):
        def alter(cmd, r):
            if cmd.startswith("MESH POLL") and r[1]["state"] == "done":
                r[1].update(code="TIMEOUT", records=0, pages=0)
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")

    def test_budget_caps_poll_deadline(self):
        result, calls = self.run_fixture(timeout=3)
        self.assertEqual(result, "timeout")
        self.assertLessEqual(calls[1][1], 1.0)
        self.assertEqual(len(calls), 2)
        self.assert_not_completed()

    def test_result_type_mismatch(self):
        def alter(cmd, r):
            if cmd.startswith("MESH PAGE"):
                r[2]["t"] = "th.net"
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_page_terminal_state_changed(self):
        def alter(cmd, r):
            if cmd.startswith("MESH PAGE"):
                r[1]["state"] = "failed"
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()

    def test_partial_multi_page_result_not_committed(self):
        def alter(cmd, r):
            if len(r) >= 2 and r[1].get("state") == "done":
                r[1].update(records=2, pages=2)
            if cmd.startswith("MESH PAGE"):
                if cmd.endswith(" 1"):
                    r[-1].update(pages=2, total=2)
                else:
                    r = [dict(r[0], ok=False, code="INVALID")]
            return r
        self.assertNotEqual(self.run_fixture(alter)[0], "done")
        self.assert_not_completed()
        self.assertEqual(self.ch.stats()["observations"], 2)  # running replies only
        self.assertFalse(self.ch.db.execute(
            "SELECT 1 FROM observations WHERE command LIKE 'MESH PAGE%'").fetchone())
