"""Regression tests for qualification results; no physical radio involved."""
import contextlib
import io
import json
import pathlib
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import nh_mesh

BOOT = "9f3a12bc"
TOKEN = BOOT + "-1"


def reply(op, *records, boot=BOOT, ok=True, code="OK"):
    recs = [{"t": "hdr", "v": 1, "op": op, "boot": boot, "ok": ok, "code": code}, *records]
    return nh_mesh.Reply("a1b2c3d4", [json.dumps(r) for r in recs], 1.0, recs)


def job(state="running", code="OK", records=0, pages=0, token=TOKEN, op="zb.energy"):
    return {"t": "job", "job": token, "state": state, "code": code,
            "op": op, "records": records, "pages": pages}


class Scripted(nh_mesh.Client):
    def __init__(self, script):
        super().__init__("127.0.0.1")
        self.script = list(script)
        self.calls = []

    def cmd(self, command, deadline=nh_mesh.RESPONSE_DEADLINE):
        self.calls.append((command, deadline))
        expected, response = self.script.pop(0)
        if command != expected:
            raise AssertionError((command, expected))
        return response

    def mutate(self, op):
        return self.cmd("MESH X TEST " + op)


class JobTests(unittest.TestCase):
    def execute(self, script, *, mutation=False, **kwargs):
        c = Scripted(script)
        last, records = c.run_job("ZB ENERGY", poll=.001, mutation=mutation, **kwargs)
        self.assertFalse(c.script)
        return last, records

    def test_success_two_pages(self):
        done = job("done", records=2, pages=2)
        expected = [{"t": "zb.ed", "ch": 11}, {"t": "zb.ed", "ch": 12}]
        last, data = self.execute([
            ("MESH START ZB ENERGY", reply("start", job())),
            ("MESH POLL " + TOKEN, reply("poll", done)),
            ("MESH PAGE " + TOKEN + " 1", reply("page", done, expected[0])),
            ("MESH PAGE " + TOKEN + " 2", reply("page", done, expected[1])),
        ])
        self.assertTrue(last.ok)
        self.assertEqual(data, [done, *expected])

    def test_thread_energy_with_page_descriptor(self):
        done = job("done", records=1, pages=1, op="th.energy")
        energy = {"t": "th.ed", "ch": 11, "max_rssi": -70}
        c = Scripted([
            ("MESH START TH ENERGY", reply("start", job(op="th.energy"))),
            ("MESH POLL " + TOKEN, reply("poll", done)),
            ("MESH PAGE " + TOKEN + " 1", reply("page", done, energy,
             {"t": "page", "page": 1, "pages": 1, "total": 1})),
        ])
        last, records = c.run_job("TH ENERGY", timeout=3, poll=.001)
        self.assertTrue(last.ok)
        self.assertEqual(records, [done, energy])
        self.assertTrue(all(0 < deadline <= 3 for _, deadline in c.calls[1:]))

    def test_non_mesh_reply_not_success(self):
        c = Scripted([("MESH START ZB ENERGY",
                       nh_mesh.Reply("a1b2c3d4", ["ERR unsupported"], 1.0))])
        with self.assertRaises(nh_mesh.FrameError):
            c.run_job("ZB ENERGY")

    def test_running_past_deadline_is_failure(self):
        c = Scripted([("MESH START ZB ENERGY", reply("start", job()))])
        with self.assertRaisesRegex(nh_mesh.FrameError, "deadline"):
            c.run_job("ZB ENERGY", timeout=.001, poll=1)
        self.assertEqual(len(c.calls), 1)

    def test_poll_error_is_not_silently_ignored(self):
        last, data = self.execute([
            ("MESH START ZB ENERGY", reply("start", job())),
            ("MESH POLL " + TOKEN, reply("poll", ok=False, code="INVALID")),
        ])
        self.assertFalse(last.ok)
        self.assertEqual(data[0]["code"], "INVALID")

    def test_mismatched_token_or_boot_rejected(self):
        for response in (reply("poll", job("done", token=BOOT+"-2")),
                         reply("poll", job("done"), boot="01020304")):
            with self.subTest(response=response):
                with self.assertRaises(nh_mesh.FrameError):
                    self.execute([
                        ("MESH START ZB ENERGY", reply("start", job())),
                        ("MESH POLL " + TOKEN, response),
                    ])

    def test_missing_job_rejected(self):
        with self.assertRaises(nh_mesh.FrameError):
            self.execute([("MESH START ZB ENERGY", reply("start"))])

    def test_failed_page_cannot_be_success(self):
        done = job("done", records=1, pages=1)
        with self.assertRaisesRegex(nh_mesh.FrameError, "page"):
            self.execute([
                ("MESH START ZB ENERGY", reply("start", done)),
                ("MESH PAGE " + TOKEN + " 1", reply("page", ok=False, code="INVALID")),
            ])

    def test_incomplete_page_records_rejected(self):
        done = job("done", records=2, pages=1)
        with self.assertRaises(nh_mesh.FrameError):
            self.execute([
                ("MESH START ZB ENERGY", reply("start", done)),
                ("MESH PAGE " + TOKEN + " 1", reply("page", done, {"t":"zb.ed","ch":11})),
            ])

    def test_unbounded_page_count_rejected(self):
        done = job("done", records=48, pages=99999)
        with self.assertRaises(nh_mesh.FrameError):
            self.execute([("MESH START ZB ENERGY", reply("start", done))])

    def test_zero_results_are_valid(self):
        done = job("done")
        last, data = self.execute([("MESH START ZB ENERGY", reply("start", done))])
        self.assertTrue(last.ok)
        self.assertEqual(data, [done])

    def test_cli_terminal_outcome(self):
        for state, code, expected in (("done", "OK", 0), ("failed","TIMEOUT",1),
                                      ("done","PARTIAL",1), ("cancelled","OK",1)):
            with self.subTest(state=state, code=code):
                response = reply("start", job(state, code))
                c = Scripted([("MESH START ZB ENERGY", response)])
                with patch.object(nh_mesh, "Client", return_value=c), contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(nh_mesh.main(["run", "ZB", "ENERGY"]), expected)

    def test_immediate_signed_reply_not_duplicated(self):
        result = reply("x", {"t":"zb.permit","seconds":60})
        c = Scripted([("MESH X TEST ZB PERMIT 60", result)])
        out = io.StringIO()
        with patch.object(nh_mesh, "Client", return_value=c), contextlib.redirect_stdout(out):
            self.assertEqual(nh_mesh.main(["do","ZB","PERMIT","60"]), 0)
        self.assertEqual(len(out.getvalue().splitlines()), 2)


if __name__ == "__main__":
    unittest.main()
