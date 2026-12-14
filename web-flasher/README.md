# Public web flasher

The installer is hosted on GitHub Pages at https://24gb86mgyr-cmd.github.io/Night-Heron/ using ESP Web Tools 10.4.0. No Claude account, local server, or manual binary download is required. GitHub Actions fetches the exact NH-1.0 release assets, rejects any checksum/size/offset mismatch, and deploys the files together under one HTTPS origin. The manifest intentionally identifies the R03.0 Sync candidate, not a newer main-branch build.

## Maintainer setup (once)

In repository Settings > Pages, select GitHub Actions as the publishing source. Merge this change and run **Publish Night Heron web flasher** on main if it does not run automatically. Confirm the deployment succeeds and the manifest and binaries return HTTP 200 from the published site. The workflow does not edit release assets or build a different firmware version.

## Acceptance

Open the published page in Chrome or Edge, connect a backed-up Cardputer ADV in G0 mode, select the port and confirm installation. Observe write completion, reboot normally, check runtime VERSION and basic input/display. The stock ESP Web Tools connection and flash path is not the guarded application-only CLI updater; only use this page for intentional standalone installation, never as a data-preserving Launcher upgrade. It cannot identify a Cardputer ADV uniquely among all ESP32-S3 boards. Physical acceptance is outstanding. Report the serial error verbatim if the board cannot be flashed; do not claim acceptance from CI alone.
