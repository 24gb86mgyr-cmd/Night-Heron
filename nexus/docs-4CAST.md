# NH-CORE-03 / 4CAST gateway candidate

Independent stdlib-only NEXUS companion service. It runs on demand, with no
background fetches and no shared health-server worker. It has no MQTT command
path and no radio privileges. Not enabled by the NEXUS installer. No deployment
or live-provider qualification implied.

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
