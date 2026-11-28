# 10005 — Architecture

One product, multiple clients, shared data infrastructure. Terminal and Embedded are presentation clients; Data and API are proposed service layers. Keep service credentials off distributed firmware. Do not publish or redistribute licensed data until rights and terms have been verified. The initial offline build is independent of all remote services.

## Review of the original Prototype

The historical sketch has good foundations: buffered rendering, keyboard navigation, capped watchlist, refresh scheduling and retries. Its feed expects a JSON object containing d[] entries with s (symbol), p (price), c (percentage change). That contract is inferred from the code, not independently verified against the service.

Risks: embedded feed key; TLS certificate verification bypass; synchronous HTTP calls can block the UI; unvalidated missing/non-numeric quote values can be converted into zero; no explicit market timestamp or stale-data label; no documented build versions. The earlier display layout assumes a fixed horizontal width. Base44 quota and preview permissions are additional external dependencies.

## Staged delivery

1. **v0.1** — offline fixture, rendering, keyboard, reproducible build and hardware acceptance.
2. **v0.2** — optional Wi-Fi connection, bounded reconnect and diagnostics; credentials local only.
3. **v0.3** — verified HTTPS data provider, strict schema validation, timestamp, stale/error states, bounded input; retain prior good snapshot on errors. Verify provider access, terms and quote delay. Keep secrets off public clients.
4. **v0.4** — dashboard integration and documented device protocol. Web Serial requires a supported browser and suitable top-level secure context; no assumption that preview iframes permit it.
5. Versioned builds and releases only after real-device validation.

No shared runtime dependency on Wireless Expander. Keep the working BitPirate image recoverable before flashing 10005 Embedded.

## v0.1.1 implementation boundary

TerminalCore.h contains portable command parsing, bounded input, row clamping and an offline quote provider. The sketch owns the M5 display and keyboard adapters. USB serial provides a small diagnostic/data export surface for later dashboard development. No networking or radio experiments in this build. Keep private.
