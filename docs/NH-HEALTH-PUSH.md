# PHOSPHOR health sender candidate

USB-only, RAM-only enrollment. No default endpoint or key. Use an enrolled
private IPv4 gateway and the 32-byte key provisioned separately in NEXUS.
Do not paste the key into a web console, keyboard history or public logs.

    HP SET <private-NEXUS-IP> <device-label> <64-hex-digits>
    HP TIME <trusted-UTC-epoch-seconds>
    HP STATUS
    HP OFF

The operator supplies UTC from a trusted clock, valid for up to 12 hours
of monotonic uptime. NEXUS independently requires synchronized time.
No automatic SNTP, Wi-Fi wake, DNS or background task. After reboot,
re-enroll and set time again. Normal/ECO send at most one new sample per
five minutes after success, with a 30-second retry delay and at most one
pending record. Retries preserve bytes/sequence while refreshing timestamp
and HMAC. Pending data expires after five minutes. Actual Wi-Fi must
already be connected, radio/field and other socket guards clear, heap and
power guard healthy. CHARGE ONLY closes the socket before network shutdown.
No telemetry is sent from charge-only. HTTP is not confidential or
server-authenticated; use a trusted isolated LAN.

NH-HEALTH-1 remains compatible with original records. Explicit null is
allowed for unavailable radio/GNSS counters. Optional metrics contains
heap_free, actual CPU MHz and per-core usage (null if unavailable/stale).
Raw radio tx is raw bench TX count; rx is the most recent raw RX session
count, not an aggregate across protocols. Current radio profile is OFF
during an admitted send. No GNSS coordinates, Wi-Fi identifiers, payloads
or third-party data. The health sender build label NH-CORE-03-HP1 is not a
release binary digest. Hardware qualification and time provisioning on ADV
are required before enabling; no flash or measured-device claim.
