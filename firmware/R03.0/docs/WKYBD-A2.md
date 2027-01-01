# WKYBD A2 — wireless control surface for the P4

A2 extends the working A1 wireless keyboard into a control surface: the ADV
remembers the last paired P4, connects faster, drives P4 navigation, and can
optionally display a bounded mirror of the P4 terminal. A1 pairing,
authentication and physical authorization are unchanged.

The P4-side counterpart of the wire change is described in that repository's
`docs/UPLINK-A2.md`.

## Remembered target

Delivered separately as an A1-compatible ADV improvement so it can be reviewed
and adopted without the A2 wire change. A2 does not depend on it and behaves
exactly as before when it is absent: the operator types the address once per
connection.

## Rapid connection

Two timeouts were tightened: the TCP connect timeout from 5000 ms to 2500 ms,
and the ADV TLS handshake from 10000 ms to 6000 ms. These bound failure
detection, not authorization. The offer, consent and ready deadlines, the
session history anti-replay window, and the physical arm requirement are
untouched, so a faster connection cannot shorten or skip authentication.

Retry after a failed or dropped connection is bounded rather than immediate and
runs inside a single recovery epoch. The epoch starts at the first link loss and
survives every failed attempt within it, so repeated failures can neither extend
the five-attempt limit nor restart the 45 second budget. Attempts use delays of
2, 4, 8, 8 and 8 seconds; when the count or the deadline is spent the view shows
`RECOVERY EXPIRED / ENTER TO RETRY` and waits for an explicit attempt. The epoch
is cleared only by an explicit new attempt, by completed physical authorization,
or by cancellation. Every attempt still requires the P4 to be physically armed,
so bounded retry cannot be used to grind past consent.

## Navigation

Navigation is delivered as authenticated `Nav` records inside the existing
session, using the shared input contract's dispatcher rather than a second
command path. On the WKYBD view, `FN` combines with the deck keys to emit
navigation instead of text:

| chord | action |
| --- | --- |
| `FN` `,` or `FN` `<` | focus previous module |
| `FN` `/` or `FN` `?` | focus next module |
| `FN` `;` or `FN` `:` | previous card |
| `FN` `.` or `FN` `>` | next card |
| `FN` `h` | home |
| `FN` `t` | terminal |
| `FN` `m` | toggle mirror |
| `FN` `Enter` | open focused card |

Other `FN` combinations are rejected rather than being forwarded as text, so an
unmapped chord cannot leak a stray character into the remote terminal. Plain
keys are unchanged and still produce the same text events as A1.

Navigation and keystrokes share one bounded queue with a single sequence, so an
earlier navigation is never overtaken by later text. The queue holds 24 events;
a 25th is refused and the session is stopped rather than silently dropping an
event and reordering the rest. Faults, cancellation and every session boundary
purge the queue, so nothing is carried into or replayed in a later session.

Every navigation action keeps the session alive. `Open`, `Home` and `Terminal`
change the P4 view, which releases the terminal editor but not the authenticated
control session: the transport stays up, the ADV keeps navigating, and no
reconnect or re-authorization is needed. Remote text is accepted only while an
eligible terminal is on screen; text sent after a view change is refused and the
session ends rather than typing into a surface that is not the terminal.
Sensitive configuration surfaces stay local-only. Any local action on the P4
still overrides remote control absolutely and ends the session.

## Output mirroring

Mirroring is opt-in per session via `FN` `m` and can be turned off the same way.
The ADV stores at most 5 rows of 38 columns and applies only the rows the P4
sends. Consent is not inherited: a fault, disconnect, cancellation or new
session clears consent together with the cached rows, so output from a previous
session is never shown as current and the next session starts unmirrored until
the operator opts in again.

The WKYBD view renders the mirror rows below the session status, and displays
`MIRROR ARMED / NO OUTPUT YET` between arming and the first row arriving. Row 0
is the P4 focus status, so module selection feedback is visible on the ADV
without duplicating or restyling the P4 home card. The visual language is
unchanged: same palette, same terminal grid, same footer treatment, with the
second footer label extended to `FN NAV / M MIRROR`.

Mirroring is optional and bounded. It never grows with terminal history, has no
scrollback, and its absence does not affect keyboard function. If the ADV never
arms a mirror, the P4 sends no display records at all.

## Session continuity

Reconnect follows disconnects, power cycles and network interruptions without
replaying commands. Sequence numbers continue to be tracked by the existing
session history: a replayed or out-of-order record closes the session rather
than being applied twice. A new session starts from a fresh sequence, and no
buffered input from a closed session is resent on reconnect.

Reconnect is bounded by the recovery epoch described above, so a power cycle or
a flapping network cannot be used to extend the retry budget indefinitely.

## Rollback

A2 is a matched pair with the P4. The wire version byte moved to 2, so a v1
peer rejects v2 records and the session fails closed rather than misparsing.
Roll back both endpoints together:

1. ADV: revert `firmware/shared/LinkWire.h` plus the R03.0 A2 files to the A1
   state at the commit preceding this change.
2. P4: revert `src/nh_port/LinkWire.h` and the A2 changes to the same effect.

Reverting one side only leaves pairing intact but records refused, which is
safe but non-functional.

## Evidence

Host-native tests cover the wire codec, the recovery epoch across repeated
failed reconnects and its deadline, the ordered event queue with interleaved
navigation and text plus overflow refusal and boundary purge, the mirror store
and its per-session consent, the mapping edges, and the ADV client session state
machine including display inbox and cross-session rejection.

Target build: attempted with PlatformIO 6.2.0 in this environment. The platform
and toolchain download is blocked by the sandbox network proxy, which fails
certificate verification for the GitHub artefacts even with relaxed proxy
verification, so no target binary was produced. The build command for a machine
with normal network access is `pio run -e cardputer-adv` in `firmware/R03.0`.
No flash was performed and nothing here constitutes a hardware qualification.
