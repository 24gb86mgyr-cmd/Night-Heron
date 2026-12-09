R03.0: import shared contract.json, contract.js and contract.css along with the paired Lab. Preserve the existing hosted backend and owner access controls. Do not enable device operations on a contract mismatch. No Base44 publication performed.

# Base44 migration brief — Night Heron Lab R03

Target: https://micro-terminal-4218c138.base44.app/
Editor: https://app.base44.com/apps/6aea17b9790d2fde4218c138/editor/preview

As observed December 9, 2026, the editor reports zero remaining message credits and main branch protection. The current session has read access only; no live edits or publishing took place. Use a writable branch and authorized editor access when available. Do not replace the app's backend or user data with a static mock.

## Implementation brief for the editor

Create a Night Heron operations shell matching the supplied R03 `index.html`, `style.css`, `app.js` and firmware art assets. Use the existing application framework and existing Base44 entities and integrations. Preserve the market board, watchlist row-level security, fundamentals, existing authorized mesh client, Earth Desk and firmware manager. Reorganize them under extended services while making the twelve firmware instruments the primary navigation. Retain existing routes and link old bookmarks into the new shell. Add 4CAST as its own route using the supplied weather page; show live data sources, timestamps and unavailable states. Do not claim backend functionality that has not been wired.

Place all device operations behind a shared Web Serial session provider, explicitly authorized by the user. Port settings: 115200 baud, CLI4 prompt `NH> `, one request outstanding, LOCAL prefix for device commands, VERSION verification. Preserve single-operation and power guard controls. Do not introduce remote TCP from browser or credential fields; C5 diagnostics run through S3 firmware. Do not store serial logs on the server by default. Keep firmware flashing in a distinct workspace and release serial locks before starting it.

Implement the supplied diagnostic allowlist and reference dictionary. Do not add arbitrary remote commands, credential capture, injection, or transmit controls. Read-only settings in the browser; hardware configuration remains physical. Keep stale and missing measurements explicit.

## Acceptance

1. Compare overview and all twelve instrument pages against R03 reference screenshots. Verify responsive layout and keyboard navigation.
2. Verify the existing market, watchlist, fundamentals, authorized mesh, Earth Desk and firmware functions still work with their existing backend and permissions.
3. Test USB with the actual R02.9 board; verify VERSION, POWER, NETINFO, C5 INFO, GPS STATUS, LORA STATUS and a passive authorized survey. Check timeout/disconnect, and ensure port release before flashing.
4. Validate public weather provider responses and freshness. Never fabricate values when unavailable.
5. Review security findings and row-level permissions before publishing. Publish only after acceptance, on the user's authorized branch.
