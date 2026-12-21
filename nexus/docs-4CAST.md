# NH-CORE-03 / 4CAST gateway candidate

Independent stdlib-only NEXUS companion service. It runs on demand, with no
background fetches and no shared health-server worker. It has no MQTT command
path and no radio privileges. Not enabled by the NEXUS installer. No deployment
or live-provider qualification implied.

## Install on NEXUS (R04 4CAST end to end)

Self-contained: its own unit (`nh-fourcast.service`), its own copy of `nh_nexus` in
`/usr/local/lib/nh-fourcast` and its own config directory `/etc/nh-fourcast`. It does not
use or change `night-heron-nexus.service`, its release directories or `/etc/night-heron`.

1. Download the ZIP Code Tabulation Areas national file from the Census Gazetteer files page
   (census.gov, Gazetteer Files) and unzip it. 2020 files are tab-delimited, later years
   pipe-delimited; both load. ZIPs are placed from this local table, never geocoded online.
2. From the `nexus` directory:

       sudo bash tools/install-fourcast.sh <NEXUS LAN IPv4> <ADV IPv4> <NWS contact> <ZCTA .txt>
       # e.g. sudo bash tools/install-fourcast.sh 10.0.0.67 10.0.0.<adv> you@example.com ~/2020_Gaz_zcta_national.txt

   It checks Python 3.11+, that the bind address belongs to this machine, that both addresses
   are private and different, and that the ZCTA file is the national table; installs; starts
   the unit; then checks from the Pi itself that the gateway answers (HTTP 403 there is the
   expected allowlist refusal, since the Pi is not the enrolled ADV). Any failure rolls back.
   No forecast is requested during install. `--uninstall` removes the unit and library and
   keeps `/etc/nh-fourcast`.
3. The ADV address must stay the same (DHCP reservation recommended); a changed address shows
   on the card as `NEXUS REFUSED / ALLOW ADV IP`. Edit `allowed_clients` in
   `/etc/nh-fourcast/fourcast.toml`, then `sudo systemctl restart nh-fourcast`.

## HTTP status codes seen by the ADV

- 200: 4C2 record (FRESH, or STALE from cache when NWS is failing, up to 3 h).
- 503 + Retry-After 3: forecast pending (cold cache, fetch started) or NWS unavailable with
  no usable cache. The ADV retries every 3 s, up to 12 attempts / 45 s.
- 429: more than one request per second. Retried the same way.
- 400: the query can never succeed (ZIP not in the local ZCTA table, malformed query). The ADV
  stops at once and shows `ZIP UNKNOWN TO NEXUS` instead of retrying for 45 s.
- 403: client address not in `allowed_clients`. 404: not the 4CAST route.

End-to-end check without hardware: `python3 -m unittest discover -s tests -p
'test_fourcast_adv_e2e.py' -v` builds the ADV's own client (FourCastClient.h) for the host and
runs it against this gateway with NWS simulated. `NH_SLOW=1` adds the 40 s no-cache case.

## Local configuration

Copy config/fourcast.example.toml to a private config file, set a genuine NWS
application contact, and optionally provide the Census ZCTA Gazetteer TSV
(GEOID, INTPTLAT, INTPTLONG). ZIP codes without a corresponding ZCTA return an
error rather than a guessed location. Default bind is loopback:8788. A private
LAN bind requires explicit client IP enrollment; this is a network restriction,
not cryptographic authentication. Do not expose the service to public networks.
Do not use sensitive coordinates over untrusted LANs. GPS requires deliberate
on-device consent; the service itself cannot establish that consent.

From the nexus directory:

    python3 -m nh_nexus.fourcast --config /etc/night-heron/fourcast.toml
    curl --fail 'http://127.0.0.1:8788/v1/4cast?zip=02129&units=C'

The NWS API uses HTTPS on the gateway. PHOSPHOR need not perform TLS or parse
JSON. Local requests are not logged. Upstream JSON, cache entries and record
length are bounded. Forecast cache TTL 30 min; on upstream error use a cached
forecast only up to 3 h, explicitly marked STALE. Alert cache TTL 5 min, stale
fallback at most 15 min. No alert response means UNKNOWN, not no alerts.
Point lookup TTL 24 h. Single HTTP worker and one-second request admission
interval keep load bounded; NEXUS observation/health workers remain independent.

## 4C2 protocol

Unshipped 4C1 sketch is deliberately superseded so corrected semantics are not
silently interpreted by an older parser. ASCII, LF, at most 1024 bytes:
- Header: 4C2 Z=... G=... L=... A=... U=C|F S=FRESH|STALE
- N temperature|wind|short forecast (first hourly FORECAST, not observation)
- H hour|temperature|precip|wind (up to 12; -1 precip means unknown)
- D weekday|high|low|precip|sky (up to 7; empty low means unavailable)
- Q OK|total|age, STALE|total|age, or UNKNOWN|-1|-1
- W event|expires (up to 3; total in Q indicates omitted alerts)
- E terminal marker. Dropping hourly rows then daily rows preserves the budget.

A is age in seconds of oldest forecast retrieval, not forecast issue time.
All temperatures, including overnight lows, use the requested unit. A dedicated
ADV parser, mini-terminal and actual observed-current-conditions source remain
separate integration tasks. Do not label N as a measured temperature.

NWS reference: https://www.weather.gov/documentation/services-web-api
Offline tests: python3 -m unittest discover -s tests -p test_fourcast.py -v

## Mandatory asynchronous execution

The executable always constructs AsyncWeather; the old async_cache switch is
accepted for migration but cannot re-enable upstream network access in the HTTP
request handler. The 4C2 format and /v1/4cast route are unchanged. The current
ADV source implements 3-second retries for HTTP 503/429, bounded to 12 attempts
and 45 seconds. Supply a genuine operator application contact in configuration;
no contact or private location is embedded in the firmware. A single worker,
16 compact records by default, 32 upstream cache entries, 4 MiB per response,
and bounded socket/soft read deadlines contain resource use. The soft deadline
is not a guaranteed DNS or socket cancellation deadline. No periodic fetch.
