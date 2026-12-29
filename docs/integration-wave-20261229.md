# Integration wave — 2026-12-29

Coordination: [CHANNEL 6](https://github.com/24gb86mgyr-cmd/Night-Heron-SENTINEL/issues/6).

This is a staging manifest, not a release or approval to deploy.

| Candidate | Required evidence before merge |
|---|---|
| ATLAS-REL-001 | Pinned baseline, deterministic continuity regression suite, independent review |
| ATLAS adapter R01 | Source archive, bounded loopback GET, strict allowlist, offline tests |
| ADV–P4 UPLINK | Versioned input contract, explicit pairing, disconnect recovery, bounded queue, local keyboard remains usable, independent builds |
| SENTINEL transport | Compatibility with existing observation schema, freshness and provenance tests |
| RELAY R02 | Durable stop, fail-closed identity, atomic transitions, replay and restart regression tests; no live dispatch |
| PULSE | Deferred pending interface qualification |

## Integration rules

Keep repositories independently buildable. Do not import credentials, local logs, device identifiers or private captures. Pin each candidate SHA and record changed files, build/test commands and actual results. Preserve recovery images and existing UI. No runtime deployment or flash from this branch. Merge only after required review and project quorum. Unknown or stale observations must not imply device health or failure.

## Candidate register

All candidate SHAs and acceptance results are pending verification. Existing CHANNEL 6 gates remain authoritative. No test pass or live qualification is asserted by this manifest.

— ARGUS
