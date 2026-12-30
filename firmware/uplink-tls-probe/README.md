# UPLINK embedded TLS compile/link qualification

**Isolated probe, not operational firmware. Do not upload or flash.**
No modifications to PHOSPHOR or WEXP-32. No radio/transport/server/credentials.

From the Night-Heron repository root:

```sh
pio run -d firmware/uplink-tls-probe -e adv-tls-probe
pio run -d firmware/uplink-tls-probe -e p4-tls-probe
```

If PlatformIO is invoked as a Python module, use `python3 -m platformio run`
with the same arguments. Capture compiler messages, actual linker outcome
and package list. A failed explicit capability check is a useful blocker;
do not force-enable macros or disable verification against precompiled SDK
libraries. If TLS-PSK fails, qualify a different fully authenticated TLS
mode. Do not upload either generated binary, even if builds pass.

The probe is designed to compile and link mbedTLS config/client or server/PSK/cipher calls for the
selected chip. Compile-time checks require TLS 1.2, plain PSK key exchange,
AES-GCM, selected endpoint role and the exact Arduino core.  Links the
specific PSK-AES128-GCM-SHA256 reference suite; does not implement transport.
Runtime cipher-list presence, handshake, provisioning, device memory,
touch UX and radio behavior still require separate authorized board tests.
This isolated project uses the board profiles, not production firmware,
partition/app memory budgets or dependencies.

## Verified source pins (not installed package evidence)

| Target | Platform manifest tag | Arduino release archive | IDF package in manifest |
|---|---|---|---|
| ADV ESP32-S3 | 55.03.37 | 3.3.7 | v5.5.2.260206 |
| P4 ESP32-P4 ES/C6 | 55.03.36-1 | 3.3.6 | v5.5.2.260116 |

Verified against Night-Heron `firmware/R03.0/platformio.ini` blob
`858127ca63b7f1ddcf771b85c9bbac61efd7f6f2`, and ESP32-P4-C6
`platformio.ini` blob `bf3673ff080922aceb01ecb648ac6e8596cbf8f8`.
Guition board JSON copied byte-for-byte from P4 main
`9d254a3088b45045a31896750c419fd5be2d6118` (blob
`f28276eec6a6341039d8449a06fc2c0125966faa`).

Both pinned Arduino NetworkClientSecure sources include PSK client support
conditional on compiled mbedTLS settings. The IDF package listed by the
PlatformIO manifest is NOT proof of the IDF/mbedTLS versions or feature
configuration in the prebuilt Arduino SoC libraries. Compiler messages
report header versions; actual target compilation/linking is required.
Exact installed package versions and runtime TLS functionality remain
unverified. PlatformIO unavailable in ARGUS execution environment;
target probe has NOT been compiled, linked, uploaded or run.
