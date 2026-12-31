# WKYBD A2 — wireless control surface for the P4

A2 extends the working A1 wireless keyboard into a control surface: the ADV
remembers the last paired P4, connects faster, drives P4 navigation, and can
optionally display a bounded mirror of the P4 terminal. A1 pairing,
authentication and physical authorization are unchanged.

The P4-side counterpart of the wire change is described in that repository's
`docs/UPLINK-A2.md`.

## Remembered target

The last address that completed a pairing is stored in NVS under the `nh-uplink`
namespace, key `target`. The record is validated on load — magic `NHPT`,
version 1, a unicast first octet — and a record that fails validation is
discarded rather than used.

When a remembered target exists, the WKYBD connect flow prefills it, so the
operator no longer retypes an address after a restart. Prefilling is a
convenience only: the address is still shown, still editable, and still
requires the ordinary connect action plus physical authorization on the P4.
Nothing connects automatically on boot.

## Rapid connection

Two timeouts were tightened: the TCP connect timeout from 5000 ms to 2500 ms,
and the ADV TLS handshake from 10000 ms to 6000 ms. These bound failure
detection, not authorization. The offer, consent and ready deadlines, the
session history anti-replay window, and the physical arm requirement are
untouched, so a faster connection cannot shorten or skip authentication.

Retry after a failed or dropped connection is bounded rather than immediate:
at most 5 attempts with delays of 2, 4, 8, 8 and 8 seconds inside a 45 second
budget. Attempts stop when the budget or attempt count is exhausted, and any
local cancel clears the schedule. Every attempt still requires the P4 to be
physically armed, so bounded retry cannot be used to grind past consent.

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

Focus changes keep the session alive. `Open`, `Home` and `Terminal` change the
P4 view, which releases remote keyboard ownership under the existing input
contract and closes the transport. The ADV then follows its bounded retry
schedule, and the P4 still requires physical authorization to resume. This
fail-closed behaviour is intentional; carrying a control session across P4 view
changes would require an ownership-contract decision and is not done here.

## Output mirroring

Mirroring is opt-in per session via `FN` `m` and can be turned off the same way.
The ADV stores at most 5 rows of 38 columns and applies only the rows the P4
sends. A session fault or close clears the store, so stale output from a
previous session is never shown as current.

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

The remembered target means a power cycle does not require retyping an address;
it does not mean an automatic reconnect that bypasses consent.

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

Host-native tests cover the wire codec, the remembered-target record, the
retry schedule, the mirror store, the mapping edges, and the ADV client session
state machine including display inbox and cross-session rejection. Target
builds need the PlatformIO toolchain, which is not available in this
environment; no target build or flash was performed, and nothing here
constitutes a hardware qualification.
