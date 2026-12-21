# SENTINEL Zigbee bench qualification and containment — 21 December 2026

**Source-only candidate. Do not flash this branch.** No new firmware images or release manifests have been built. The existing release manifests describe the previous source. Rebuild all three profiles with the pinned SDK and regenerate and independently verify their manifests before any flash or merge.

## Hardware evidence

The installed candidate was CI-built from commit 80468467118545fc55d5504253ab947aac36b165, version v8.0.0-mesh-zigbee. A complete verified 8 MiB legacy flash backup remains with the operator; bootloader, partition table and candidate application were independently verified. No credentials, external network identifiers or device MACs are recorded here.

| Check | Observed outcome |
|---|---|
| Coordinator initialization, USB, TCP and retained 5 GHz Wi-Fi | Successful |
| Active scan, channels 11–26 | Three completed, counts 1 / 0 / 2; reported durations 4176 / 4295 / 3168 ms |
| Concurrent TCP ping series and active scan | 30/30 responses, p50 16.64 ms, p95 77.95 ms, max 78.39 ms |
| Energy scan, boot bb6a5d49, job 1 | FAILED/TIMEOUT, zero records/pages, poll age 20992 ms |
| Active scan after this energy timeout, same boot | Rejected by stack, 0x0003 (EZB_ERR_INV_STATE in pinned SDK header) |
| Formation channel 20, boot 461f5b81, job 4 | Accepted, later FAILED/TIMEOUT, zero records, poll age 129217 ms; that is age at poll, not the configured deadline |
| Status after formation timeout | Governor READY, owner NONE, net forming; permit 0; Wi-Fi remained up |
| After normal restart, boot 6ae2b49e | USB and TCP recovered, net none, no persistent formed network observed |

TCP status transiently timed out after the test; ICMP and TCP port reachability were later confirmed, then framed status resumed. No firm cause was established. No network commissioning, endpoint control or Thread radio qualification has been performed.

## Source findings and proposed containment

The candidate's `nh_jobs_service()` releases the governor on a local deadline before the engine's abort handler. Zigbee's scan guard expires after 60 s regardless of SDK completion. Its abort handler discards the formation job identity but leaves `forming` true. The source therefore permits misleading READY status and can admit work while an earlier SDK operation is unresolved.

This branch retains the Zigbee governor lease under the application lock until the corresponding completion callback; the job can be terminal while the governor is STOPPING. No wall-clock expiry asserts radio completion. New Zigbee work returns BUSY; cached read-only status and Wi-Fi remain separately observable. Late scan callbacks do not overwrite previously failed jobs or release another job's lease. Formation identity remains until the SDK signal, with explicit pending notes and non-secret logs. A stuck operation requires operator-controlled normal reboot if it never completes; no automatic erase, reboot, retry or joining is introduced.

The pinned SDK exposes `ezb_bdb_cancel_formation()` as an asynchronous scheduled cancellation (see [bdb.h](https://github.com/espressif/esp-zigbee-sdk/blob/9787e9b2727afbc67923f6f55d407a441cc45e29/components/esp-zigbee-lib/include/ezbee/bdb.h)); this source-only containment deliberately does not invoke it. The [scan API](https://github.com/espressif/esp-zigbee-sdk/blob/9787e9b2727afbc67923f6f55d407a441cc45e29/components/esp-zigbee-lib/include/ezbee/nwk.h) documents terminal NULL callbacks. Further SDK-level instrumentation is necessary to determine why either operation failed. Active scan success proves discovery, not successful formation or energy detection.

## Validation and next gates

Host suite: 144 C checks, framed host-client vectors/round trip and 13 Python job-client tests passed. Address/undefined-behavior sanitizers remained enabled; the environment's LeakSanitizer failed under ptrace and was disabled for the passing run. These tests simulate governor ownership and terminal-job semantics; they do not execute the ESP-IDF SDK or radio. Toolchain/SDK not installed here; no firmware compile and no new hardware test.

1. Compile WEXP, Zigbee and Thread using sdk.lock; regenerate source/image manifests and verify artifact checksums without weakening CI gates.
2. Preserve the installed candidate and verified full-flash recovery image; verify the exact target before any future flash. Do not substitute an old artifact.
3. Re-run active scans, including zero results, and TCP responsiveness. From a clean boot execute ENERGY once, collect submit/completion logs and terminal job status. If the SDK never completes, confirm STOPPING, rejection of subsequent radio work, responsive USB/TCP status, and recovery after a normal reboot.
4. From a clean reboot test one FORM on a provisional operator-owned test channel, joining closed. Record actual BDB status and confirm persistent state after restart. Do not issue repeated mutations against an uncertain SDK state.
5. Resolve the SDK ENERGY/FORM failures and complete independent radio and Thread qualification before promotion.

PHOSPHOR, the shared wire contract, NEXUS and 4CAST are outside this branch.
