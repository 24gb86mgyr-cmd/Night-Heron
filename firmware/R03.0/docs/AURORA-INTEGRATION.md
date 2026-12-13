# Aurora / Fabric stacked candidate
Baseline: r03.3-mqtt-fabric (includes COEXIST). Do not merge the earlier standalone r03.3-aurora branch. It is superseded by this stacked integration; retain it only as a historical checkpoint. Existing authenticated loopback MQTT fabric, independent Mac-side C5 health and USB recovery are unchanged.

## Topology
- Cardputer ADV: local instruments, 3 x 4 launcher, CLI4 over USB, direct framed C5 diagnostics over Wi-Fi, optional Grove H2 native CLI.
- Lab: responsive Aurora skin, retained evidence/MQTT views, H2 commands in BUS, C5 MESH STATUS in WEXP, direct Mesh Studio USB page.
- C5: production v6.7 stays online. Separate candidate branch at https://github.com/24gb86mgyr-cmd/BitPirateC5WirelessExpander/tree/v6.9-aurora-candidate supports bounded framed diagnostics and separate C5-native Thread or Zigbee build profiles. It is NOT feature-equivalent to v6.7 and NOT flash-ready. Mac broker continues host observation only.
- H2 optional second independent radio. Native CLI firmware required; vendor binary RCP/NCP is not a text console. Grove yellow G2 host TX to H2 RX, white G1 host RX from H2 TX; see https://docs.m5stack.com/en/unit/Unit_Gateway_H2 and https://docs.m5stack.com/en/core/Cardputer-Adv.

## Operation
Power off before swapping modules. Unplug NFC before H2. In BUS press T or Z to physically arm the matching UART CLI; Enter, C, A, N request bounded state/channel/address/Thread neighbors. X or leaving BUS releases UART. The Lab can request those queries only after physical arm and an Aurora capability marker in the handshake. Raw UART replies are deliberately not treated as verified operations. Mesh Studio can connect directly to a radio running a compatible vendor CLI, with read-only shortcuts; commissioning and full network management remain vendor CLI operations. Check H2 2 MB flash and SDK configuration before building; USB/Grove console routing is not automatically configured. Do not power simultaneously through USB and Grove until confirmed safe.

## Validation and release gates
- Run native suite, source manifest verification, browser tests and actual PlatformIO build; test power and USB recovery, keyboard grid, legacy instruments, field guards, C5 framed PING, host telemetry.
- C5: compile transport-only, Thread and Zigbee separately; verify supported core/version, chip revision, partition and rollback; test PING endurance and association recovery. No legacy replacement until feature parity and hardware validation. No new broker command topic.
- H2: configure/flash vendor native CLI profiles separately, verify UART electrical behavior and no conflicts with NFC or GNSS. Test real Thread and Zigbee network formation/join/reporting on owned lab devices. No claim of full Zigbee/Thread commissioning, Matter, border routing or concurrent stacks. Espressif recommends separate SoCs for robust gateway coexistence: https://docs.espressif.com/projects/esp-idf/en/latest/esp32c5/api-guides/coexist.html.
- Do not merge or flash on the strength of source changes alone.
