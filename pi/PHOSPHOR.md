# PHOSPHOR instruments from the Orange Pi

The Pi accepts SSH using its existing OpenSSH service. The Pi then queries the Cardputer ADV over its directly connected USB serial CLI. This works without the Cardputer's Wi-Fi or a new firmware image when the installed firmware exposes CLI4 and the Cardputer is awake. Keep the Mac and Lab serial monitor disconnected from that USB port.

From the Pi shell after checking out this branch, use an explicit Cardputer device path:

```sh
python3 pi/adv-status --device /dev/serial/by-id/YOUR_CARDPUTER report
```

Select `system`, `power`, `gnss`, or `lora` in place of `report` for a shorter response. The account needs access to the selected serial device. A reset, disconnected cable, incompatible USB prompt, or timeout is reported as an error. Use a 5 V supply arrangement proven stable on the bench. The Cardputer's charge-only and idle behavior still apply.

The interface returns the S3's CPU, flash and power readings, GNSS fix state and age, and LoRa counters and signal measurements. Start GNSS and LoRa receive locally on the Cardputer first. The report excludes coordinates, motion, packet payloads and audio. Give agents a restricted SSH command for this report only after the hardware check; keep the Pi shell and unrelated serial devices outside that account's access. There is no SSH server on the Cardputer in this design. The Pi can continue its own NEXUS work even when this instrument is absent.

## OTA design constraints

The checked-in PHOSPHOR and C5 layouts each have one factory app slot. A two-slot, rollback-capable OTA transition requires a one-time guarded USB migration of the relevant bootloader and partition table. First verify the actual board layout, image sizes, storage requirements, and tested recovery backup. Preserve Zigbee, Thread and application settings explicitly in that migration. A candidate rollout starts with one board, validates the image through the platform's standard OTA APIs and authenticated release mechanism, and marks the new boot healthy only after the board and the Pi see valid local health. Keep application uploads and signing separate from the SSH diagnostics command.

For changes on the Pi itself, use NEXUS's versioned installation and previous-version rollback. Test collection with the Mac and Cardputer disconnected and check CHRONICLE after a Pi restart. A second host is a separate requirement if the Pi itself must be redundant.

The USB path is still pending a physical test. The present Cardputer firmware initializes with its microphone and speaker disabled. Audio alerts can start on the Pi; Cardputer microphone capture or playback needs explicit firmware work and a local opt-in.
