# wKYBD — append-only PHOSPHOR NEON candidate

This is a separate draft from the reconstructed December 29 PHOSPHOR NEON source (bdadefd plus the recorded local visual patch). The existing 19 card titles, order, glyphs, fonts, color values, terminal renderer, settings, and dispatchers are unchanged relative to that source candidate. The only changes to previous carousel screens are the denominator and additional indicator segment. A binary fingerprint of the currently preferred installed image is still required; this branch is NOT a replacement for main and is NOT authorized for flash.

The new final card opens a local IPv4 entry page. Enter the P4's address and press Enter. The already-established locally provisioned pair key is required (32 bytes, ignored include/UplinkLocal.h); no provisioned credentials are checked into this branch. Both devices must have direct IP connectivity. Compare the six-digit code with the P4, press Enter on ADV only if they match, and approve on P4. Once both READY and release-to-arm are complete, physical ADV keys travel over the existing TLS-PSK transport. View output on P4. Escape exits and cancels the link; network, power or view loss cancels without automatic resubmission. Overlapping/unsupported edits abort rather than silently resend. One dispatcher remains on the P4.

Transport and shared protocol source copied from the already integrated ADV #91 head 7e3918b38295b6b7594cf4d8398e21f9c85eec2d; no separate interpreter. P4 #37 endpoint remains unchanged. See CHANNEL 6 for governance.

Host: g++ -std=c++11 -Wall -Wextra -Werror tests/wkybd_edges.cpp -o /tmp/wkybd_edges && /tmp/wkybd_edges
This tests edge classification and append-only card order, not physical polling or TLS hardware.

Pending: exact favorite image/source fingerprint; pinned ADV target compile, physical keyboard mapping, pairing with P4, HELP exactly once, touch override and disconnect recovery, before/after screen review, both devices independent of backend/Mac. No erase, flash, merge, or release authorized.
