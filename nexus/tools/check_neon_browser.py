"""Smoke test with synthetic data using the compatibility job's Chromium."""
import threading
import json
import math

from playwright.sync_api import sync_playwright
import neon


def check():
    feed = neon.Feed()

    def load(**fields):
        data = dict(state="ONLINE", checked="2026-12-19T10:27:46+00:00",
                    probes=120, passed=119, window=120, window_passed=119,
                    median_ms=105.3, p95_ms=185.4, consecutive_misses=0,
                    recoveries=0, rtt_ms=109.8, events=[["2026-12-19T09:30:00", "ONLINE"]])
        data.update(fields)
        feed.last = (neon.time.monotonic(), neon.decode(json.dumps(data)))

    with neon.server(feed) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch()
        page = browser.new_page(viewport={"width": 1180, "height": 960})
        page.set_default_timeout(6000)
        errors = []
        page.on("pageerror", lambda e: errors.append(e))
        url = "http://127.0.0.1:%d%s" % (server.server_port, server.route)
        load()
        page.goto(url)
        page.get_by_text("History requires", exact=False).wait_for()
        radio = dict(rssi_dbm=-52, channel=44, band="5 GHz", nexus_reported="NOT_REPORTED")
        history = [dict(ms=round(100 + math.sin(i)*30) if i != 12 else None,
                        at=f"2026-12-19T10:{i:02d}:00", radio=radio) for i in range(28)]
        load(history=history, radio=radio, radio_checked="2026-12-19T10:27:30")
        page.reload()
        page.get_by_text("-52 dBm").wait_for()
        page.get_by_role("button", name="Signal").click()
        page.get_by_text("Signal strength · dBm").wait_for()
        page.set_viewport_size({"width": 375, "height": 800})
        assert page.evaluate("document.documentElement.scrollWidth") <= 375
        load(state="STALE", radio=radio)
        page.reload()
        page.get_by_text("STALE", exact=True).wait_for()
        assert "-52 dBm" not in page.locator("body").inner_text()
        feed.last = (0, {"notice": "SSH disconnected"})
        page.reload()
        page.get_by_text("UNKNOWN", exact=True).wait_for()
        assert not page.locator("#details").is_visible() and not errors, errors
        browser.close()
        server.shutdown()


if __name__ == "__main__":
    check()
