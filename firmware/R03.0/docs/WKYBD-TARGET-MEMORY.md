# Remembered P4 target (A2)

A small ADV-only improvement: after a pairing succeeds, the wKYBD surface
remembers the P4 address and prefills it on the next connect, so the operator
does not retype an IPv4 address after every restart.

This is deliberately independent of the A2 uplink work. It changes no wire
record, no transport behaviour and no authorization rule, so it can be adopted
on the A2 firmware.

## Behaviour

The last address that completed pairing is written to NVS under the `nh-uplink`
namespace, key `target`, as a validated `NHPT` record: magic, version 1, four
address bytes, a valid flag and reserved bytes held at zero. A record that fails
validation — wrong magic, wrong version, non-zero reserved bytes, a broadcast,
multicast, loopback or otherwise unusable first octet — is discarded rather
than used.

On opening the WKYBD view, a valid remembered address prefills the entry field.
Prefilling is a convenience only: the address stays visible, stays editable, and
still requires the ordinary connect action and the P4's physical authorization.
Nothing connects automatically at boot, and prefill never starts recovery. After an explicit connection, A2 retains
its bounded recovery policy and requires fresh authentication.

The write happens only on the transition into an authenticated `Active` session,
so an address that merely accepted a TCP connection is never remembered.

## Rollback

Delete `src/TargetStore.h`, revert the `remembered()`/`rememberTarget()` paths in
`AdvUplinkPort.cpp` and its header, and drop the prefill block in
`WkybdView.h::open()`. The NVS key is ignored by firmware without the feature and
can be cleared by removing only the `target` key from `nh-uplink`; no migration is required.

## Evidence

`tests/target_store.cpp` covers strict dotted-quad parsing (leading zeros,
missing and extra fields, out-of-range octets, whitespace, `0.0.0.0`,
broadcast and multicast), formatting bounds, record encode/decode and rejection
of corrupt magic, version, reserved bytes and unusable addresses. The full
native suite passes. No target build or flash was performed.
