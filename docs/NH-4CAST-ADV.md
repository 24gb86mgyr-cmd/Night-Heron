# PHOSPHOR 4CAST candidate — bench acceptance

Stacked on NH-CORE-03 (#20), paired with the NEXUS 4C2 gateway (#21).
On the 18-instrument baseline, F selects the appended 19th card; ENTER opens it.
Later integration with NH-LORA-02 can place it at card 22. Existing card IDs
and shared CLI4 module indices remain unchanged.

First configure NEXUS with a real NWS application contact and local Census
ZCTA file. Bind it to an explicitly chosen private address with the ADV's
client IP enrolled; the gateway is off by default. This is not an authenticated
or encrypted local transport, so use a trusted LAN. No GPS coordinates are
sent by this candidate.

On the card, type:
- HOST <NEXUS private IPv4> then ENTER
- ZIP 02129 (or a bare five-digit ZIP) then ENTER
- UNITS C or UNITS F
- NOW, HOURLY, WEEK, ALERTS; Fn+left/right switches tabs
- Fn+up/down scrolls hourly rows; REFRESH or empty ENTER fetches
- STATUS reports local request state. ESC clears the draft or closes the card.

R04 end to end (branch phosphor/4cast-e2e):
- HOST, ZIP and UNITS are saved in NVS (namespace nh-4cast, versioned 25-byte record, no
  coordinates or credentials) and restored at boot. A failed save shows `SET, NOT SAVED`;
  `STATUS` shows `CFG SAVED / NOT SAVED`; terminal `4CAST` prints the saved configuration.
- Opening the card loads once when a host is saved and there is no forecast or it is over
  30 min old. One foreground request per opening; still no periodic fetch.
- Header: `<place> / FRESH|STALE / UPD <age> AGO`. Age is time since NEXUS retrieved it from
  NWS, advanced on the device; STALE is the gateway's flag or over 3 h.
- A failed refresh keeps the last forecast on screen with `OFFLINE: <reason>` in amber.
  Without a forecast the card says NOT CONFIGURED, LOADING FROM NEXUS, NO FORECAST / NEXUS
  OFFLINE (with the reason) or NO FORECAST YET.
- Reasons: NEXUS UNREACHABLE (no answer within 2 s or refused), NEXUS TIMEOUT (45 s),
  ZIP UNKNOWN TO NEXUS (400, no retry), NEXUS REFUSED / ALLOW ADV IP (403),
  NOT A 4CAST GATEWAY (404), NWS UNAVAILABLE / NO CACHE (503 after 12 tries),
  INVALID FORECAST (record failed the strict 4C2 check or is for another ZIP/unit).

4C2 N is a near-term forecast, not a measured current observation.
Unknown precipitation, missing nighttime low, stale data and unknown alerts
must remain visibly distinct from zero or no alerts. The forecast cache is
RAM-only; host, ZIP and units persist (see above).

Bench gates: verify source checksums and actual ESP32-S3 compile; back up the
working ADV before flashing a candidate; configure known NEXUS address; verify
ZIP and unit changes; compare high/low and alerts with NWS; stop the gateway
and verify last matching cache with visible age; send truncated/malformed
responses; close the card during fetch; enter ECO and CHARGE ONLY and ensure
the client socket is closed and no periodic fetch resumes. Compare heap, loop
latency and USB current against the prior firmware. No live test claimed.
