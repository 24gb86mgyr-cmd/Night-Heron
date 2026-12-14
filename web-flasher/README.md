# Public web flasher

Default: NH-1.1 / R03.5.2 PHOSPHOR, pinned to source 20f1d808de0a8c80f0679632b8a70426617e1f7c and the exact application from compatibility run 49260072510. No automatic main-head flashing. NH-1.0 remains at /Night-Heron/nh-1.0/. Both use the same working GitHub Pages origin and ESP Web Tools 10.4.0.

The workflow downloads the pinned CI artifact until NH-1.1 exists, then downloads its release binaries. It validates fixed SHA-256 values, offsets, image headers, lengths and application bounds before deployment. The main-branch release job publishes a prerelease only if NH-1.1 does not already exist. No overwrite. Pages publication is independent of the release job. If the release job fails, the live installer can still work, but the pinned CI artifact expires and must be preserved in a release before then.

## Physical acceptance

Standalone flash overwrites bootloader, partition table and application. Back up first, use only Cardputer ADV, and choose the S3 port; C5 is untouched. Optional full erase removes stored data. Verify BUILD or the boot banner reports PHOSPHOR R03.5.2 (legacy VERSION may show R03.2), navigate all 16 carousel positions and test relevant peripherals. Mesh status is read-only; Thread/NEXUS are not validated. No physical qualification claim until tested.
