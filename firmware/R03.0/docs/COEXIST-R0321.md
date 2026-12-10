# R03.2.1 coexistence candidate

Goal: simultaneous USB CLI4 and local S3 Wi-Fi on the user's authorized WLAN, with the independent C5 bridge unchanged. This is a software mitigation and diagnostic release, not a confirmed electrical fix.

- Password submission queues work; no immediate driver start or flash write from that keyboard path. Foreground scheduler separates STA initialization/reassociation and begin by at least 500 ms, confirms association for 2 s, and defers C5 requests for a further 3 s. Battery ADC trend gate is sampled before network service; it is not a rail-voltage measurement.
- Brownout hold is cleared only by physical R in Wi-Fi after checking power; no remote bypass, no detector changes. If no profile exists, R acknowledges hold before W configuration. Existing NVS schema, credentials, C5 endpoint, protocol and partition layout retained.
- Lab shows a hold after CONNECT/NETINFO reports it; refresh NETINFO after physical recovery. A reboot banner or ended USB stream invalidates the session; explicit reconnect runs VERSION/contract again. No automatic command replay. Previous observations stay stale until a new session clears them.
- Regression: staged startup, caution, deferred profile save, reconnect, peer result isolation, hold and simulated USB reboot. Native mocks and browser tests cannot establish actual rail stability.
- Hardware acceptance: known-good cable, battery switch ON and adequate charge; stop other instruments; check POWER/HEALTH/FAULTS/NETINFO before and after Wi-Fi association; verify USB uptime/boot continuity, C5 PING/PEER, and repeat association three times. Stop on reset; preserve transcript, compare powered-alone vs USB attached. No C5 reflash or change to brownout threshold.
- Runtime identity: R03.2.1-COEXIST. Existing installer path/binary labels remain R03.0 for compatibility.
