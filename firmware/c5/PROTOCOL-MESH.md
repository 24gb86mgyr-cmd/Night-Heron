# NH-MESH v1 — wire contract

NH-MESH rides inside the existing WEXP one-shot framing; nothing about the frame changes:

```
client → @C5 a1b2c3d4 MESH CAPS
server ← @C5 BEGIN a1b2c3d4
server ← {"v":1,"t":"hdr","op":"caps","ok":true,"code":"OK","boot":"9f3a12bc","seq":12,"up":53120,"fw":"v8.0.0-mesh-zigbee","profile":"zigbee"}
server ← {"t":"caps","schema":1,"profile":"zigbee","proto":"zb","features":"zb.status zb.scan ...","key":true,"ctr":4,...}
server ← @C5 END a1b2c3d4
```

Limits are unchanged: 8-hex request id, 1–115 printable ASCII command characters, 2 s connect, 45 s response deadline, 64 KiB frame, 512-character lines (records stay under 480). The request line must arrive within 3 s, and there is one request per connection. A record line can never start with `@C5 ` (it would be prefixed with `.`), and `<` `>` inside strings are always escaped as `<` `>`, so no device-supplied text can end a frame or mimic the Cardputer's `NH> ` prompt.

**Transport success is separate from operation outcome.** A complete BEGIN/END frame with `"ok":false` is a delivered answer, not a link failure.

## Records

Every reply is JSON lines. The first record is always the header:

| Field | Meaning |
| :--- | :--- |
| `v` | Protocol major (1). Consumers reject other majors and ignore unknown fields. |
| `t` | `"hdr"` |
| `op`, `ok`, `code`, `detail` | Operation and outcome. `code` is one of `OK UNSUPPORTED BUSY TIMEOUT INVALID DENIED RADIO_FAULT PARTIAL ERROR`. |
| `boot` | Random 32-bit id (8 hex) for this boot. It never repeats the previous boot's id. |
| `seq` | Per-boot reply sequence. `(source, boot, seq)` identifies a reply exactly once. |
| `up` | C5 uptime in ms (MCU clock; receivers keep their own wall-clock time separately). |
| `fw`, `profile` | Firmware ID and image (`wexp`, `zigbee`, `thread`). |

Other record types: `caps`, `status`, `wifi`, `job`, `page`, `err`, and per protocol `zb.state zb.net zb.ed zb.dev zb.ep zb.attr zb.nbr zb.report zb.cmd zb.bind zb.repcfg zb.permit zb.formed zb.leave` / `th.state th.net th.ed th.nbr th.router th.addr th.ping th.pingsum th.svc th.br th.attached th.leave`. No record ever contains the auth key, a Zigbee network key, a Thread network key, PSKc or a full dataset. Keys appear only as presence booleans, and `key128` ZCL values are withheld.

## Commands

| Command | Notes |
| :--- | :--- |
| `MESH CAPS` | Schema, boot, firmware, image, runtime `features`, `key` (presence), `ctr` (last accepted counter), `auth_fails`, `auth_locked_ms`, limits |
| `MESH STATUS` | Radio governor (`BOOT READY RUNNING STOPPING FAULT RECOVERY`), owner (`NONE WIFI_DIAG ZIGBEE THREAD`), running job, heap, Wi-Fi, stack state |
| `MESH START ZB SCAN\|ENERGY` | Active beacon / energy scan of channels 11–26 |
| `MESH START ZB INTERVIEW <short>` · `NBR <short>` | Endpoints and clusters; neighbor (LQI) table |
| `MESH START ZB READ <short> <ep> <cluster> <attr[,attr…]>` | Up to 8 attributes |
| `MESH START TH SCAN\|ENERGY` · `PING <ipv6> [1-10]` · `SERVICE <ipv6>` | MLE discovery, energy, ICMPv6 echo, UDP echo (port 61631) |
| `MESH POLL <job>` · `MESH PAGE <job> <n>` · `MESH CANCEL <job>` | Jobs are `<boot>-<id>`. A token from a previous boot is refused (`INVALID`); jobs expire after 10 minutes; at most 6 are kept |
| `MESH ZB DEVICES\|NEIGHBORS\|REPORTS [page]` · `MESH ZB DEVICE <short>` | Inventory (identity by IEEE address), neighbor table, recent reports |
| `MESH TH NEIGHBORS\|ROUTERS\|ADDRS\|BR` | Thread tables; `BR` reports that no border router is configured |

`MESH START` only ever starts read-only work. Only one radio job runs at a time. A cancelled or timed-out scan keeps the radio until the stack finishes it, and new work gets `BUSY` meanwhile. Pages hold at most 8 records and 3000 bytes.

## Mutations

`ZB FORM <11-26>` · `ZB PERMIT <1-180>` · `ZB CLOSE` · `ZB LEAVE` (erases the Zigbee network and reboots) · `ZB ON|OFF|TOGGLE <short> <ep>` (with a follow-up OnOff read) · `ZB REPORT <short> <ep> <cluster> <attr> <min s> <max s>` · `ZB REMOVE <ieee>` · `TH FORM <11-26>` · `TH JOIN` (stored dataset) · `TH LEAVE`.

They are accepted in exactly two ways:

1. **Local console** (USB-Serial-JTAG or UART0), typed bare: `ZB PERMIT 60`.
2. **Signed over TCP:** `MESH X <ctr> <mac16> <op>`

```
canonical(op) = uppercase, single spaces, trimmed
mac16         = hex(HMAC-SHA256(key, "NHM1|" + boot + "|" + ctr + "|" + canonical(op))[0:8])
```

`ctr` must be greater than the last accepted counter for this boot; `MESH CAPS` reports that counter. The MAC is checked before the counter and compared in constant time. Five bad MACs lock signed requests for 60 s (visible in `MESH CAPS`). Anything else over TCP that would change a network gets `DENIED`. The key is generated or imported on the C5 console (`KEY GEN`, `KEY SET`) and on the Cardputer's USB console (`ZT KEY SET`). Only fingerprints are ever shown: `hex(SHA-256("NHK1" || key)[0:4])`.

Test vectors (key = bytes 0x00…0x1f), shared by the C core, the Python client and PHOSPHOR:

| boot | ctr | op | mac16 |
| :--- | :--- | :--- | :--- |
| 9f3a12bc | 1 | ZB PERMIT 60 | 70ed3fb1e1eff7c7 |
| 9f3a12bc | 7 | TH FORM 15 | 4753bfcbaeb6c220 |
| 00000001 | 4294967294 | ZB ON 0X1A2B 1 | c8e9dacaaa8167a1 |

On the Cardputer, `ZT DO <op>` (USB CLI or Lab) only stages the operation on the open Zigbee/Thread card. ENTER on the device signs and sends it, ESC cancels, and an unanswered request lapses after 30 s.

## Legacy verbs

`PING` (`PONG FROM ESP32-C5`), `VERSION` (`ESP32-C5 BRIDGE VERSION: v8.0.0-mesh-<image>`), `INFO`, `STATUS`, `UPTIME`, `MEMORY`, `NETINFO`, `CHANNEL`, `CAPS`, `TIME`, `BRIDGE STATUS`, `COMMANDS`, `WIFI HELP`, plus on the WEXP image `WIFI SCAN24`/`WIFI SCAN5` in the existing text format, and `ZB STATUS`/`ZB SCAN` in the v6.9 text format (the WEXP and Thread images answer `ZB_STATE=UNSUPPORTED` / `ERR UNSUPPORTED`). `4CAST` answers `UNSUPPORTED`.
