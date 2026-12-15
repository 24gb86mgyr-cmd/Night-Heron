# NH-FABRIC-04 qualification candidate

REV 0.2 implementation increment. The integration branch preserves #18–#22.

- D1: strict core health validator, canonical HMAC, persistent per-boot replay watermark and atomic record insertion. No network route or ADV sender yet. Caller must check synchronized time. Identical latest retry survives pruning; older unavailable retry is 409. Health store refuses writes at capacity rather than erasing replay history. Keys must be 32 bytes and externally provisioned.
- D3: opt-in transactional observation/job outbox eviction, age then count, bounded 500-row batches per table/reason; durable aggregate drop totals survive detailed ledger retention. Range endpoints are not a claim of contiguous sequences. Budget checks pause observer and journal imports on subsequent loops. Soft size guard, not a hard filesystem quota; published history, WAL, journal cursors, health store and suspension span accounting still need complete integration. Never enable against existing history without backup.
- Core health listener now enforces loopback. No new LAN route enabled.
- Existing compatibility topics, raw projection and export not yet migrated. D2/D4 must precede expanded LAN access. D5/6/7 remain to implement. No physical or live-provider qualification.

D2 increment: type/range/enum allow-lists for common status, capability, job, Wi-Fi and scan records; unknown record types and arbitrary diagnostics dropped. Reprojects historical observation bodies at MQTT/export/WATCHTOWER reads; no historical file rewrite. D4 observation-ID builder available, not dual-published yet. Full schema coverage, historical metadata validation, drop counters, job-key migration, ACL and consumer migration remain open. Acknowledgement now matches observation identity as well as SQLite rowid to avoid eviction/reuse races.

D6 increment: non-destructive doctor CLI, twelve check categories, structured output and exit status. Run `python -m nh_nexus doctor --config /etc/night-heron/nexus.toml --json`; optional `--network` performs read-only VERSION probes. No ACL canary publish, live bind, full integrity_check or restore is performed; absent/unverified checks report WARN rather than PASS. No credential contents are printed.

D5 increment: opt-in asynchronous 4CAST cache, one in-flight fetch, no queue, bounded RAM and advancing forecast/alert age. Preserves query route, 4C2 and the legacy synchronous default. ADV candidate retries 503/429 at 3 s intervals, maximum 12 attempts within 45 s; no new background task. Still needs unified health handoff, maintained gateway server, live provider and hardware retry testing.

D4 increment: SQLite schema 2 migrates jobs to (source,boot_id,token), adds event_seq for state/code changes, and includes identity/revision in acknowledgements. Optional dual-publish mode emits NH-PUB-OBS-1 and NH-PUB-JOB-1 alongside legacy topics; both sends must acknowledge before marking a row. Updated example ACL and top-level schemas included. Existing history is copied transactionally; backup before upgrade, do not downgrade the DB in place. Job storage retains latest state, not a complete event history; eviction can lose revision continuity and needs a durable job-event watermark before claiming full event history. Schema fixtures and MQTT 5 negative-ack handling still pending.

D1/D5 follow-up: optional `/v1/health` gateway -> fixed `127.0.0.1` `/internal/health` handoff, with original signed bytes; the gateway never reads keys. Core loads unique 32-byte hex keys only from regular root:nightheron 0640 files, independently checks synchronization and validates the HMAC/schema/replay ledger. Both config switches default off. Health records use a separate bounded SQLite file; no ADV health sender, health projection in WATCHTOWER, or live device qualification yet. Standard-library server remains private-LAN qualification only, not public-facing.

D7 increment: projected owner-captured v7.1.1 VERSION/PING fixtures with per-file SHA-256, full-line allow-list, and loopback replay with regenerated request IDs. Exact image digest is not established from these captures; FIX1 structured STATUS/CAPS/NETINFO captures remain required. Raw logs and credentials are not committed.

## MQTT 5 acknowledgement gate

MQTT 5 is the default. The publisher observes the VERSION2 on_publish reason
code, and only marks a CHRONICLE row published after a positive PUBACK for
that send. An ACL denial, missing callback, timeout or reconnect preserves the
row. The bounded callback map handles early acknowledgements and MID reuse;
Paho queue/inflight limits prevent a second unbounded outbox. A positive ACK
means broker acceptance, not subscriber delivery. Explicit protocol = "3.1.1"
retains compatibility but cannot distinguish ACL denial and is not qualified
for the MQTT 5 commissioning gate. A real Mosquitto regression test exercises
a read-only account's denied publication. No production broker was probed.
