# NH-FABRIC-04 gateway integration candidate

Implements REV 0.2 option A: existing 8788 listener forwards bounded signed
health requests to loopback-only core 8787. The core verifies the exact bytes,
device enrollment, HMAC, clock synchronization and schema before storing.
Gateway does not hold device keys. Core performs the single authoritative
authentication rather than duplicating verification. Health has no MQTT
command path. No automatic key provisioning or public network exposure.

Both switches default off. Set health_ingest.enabled and key_files in
nexus.toml, health_forward in fourcast.toml only after DOCTOR and a trusted
LAN are configured. The key is 32 random bytes represented as 64 hex digits;
never commit it. The current firmware has no health sender. Records are
stored in CHRONICLE using the health tables, but health WATCHTOWER projection
and export are not yet integrated. No historical files are deleted.

async_fetch is opt-in because the current ADV treats HTTP 503 as a failure.
A cold request returns 503 Retry-After: 2; one fetch runs at a time, no
unbounded queue and no background refresh. Repeated requests for the same
location deduplicate. Existing compact records age on each read. Alerts
become stale at five minutes and unknown after fifteen. Failed fetches
back off five seconds. Keep the old synchronous mode until ADV retry is
qualified. This still uses the existing stdlib HTTP server and is a trusted
LAN candidate, not a production internet server. A slow request can block
other gateway requests; maintained bounded server replacement remains open.

Tests: python3 -m unittest discover -s tests -v (from nexus).
Hardware, live NWS, actual SNTP, ACL and 72-hour soak remain unqualified.
