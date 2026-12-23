# PHOSPHOR, the Cardputer ADV firmware

Current source: **NH-1.2-RC1** (`src/Release.h`). Release notes and the bench checklist: [`releases/NH-1.2-RC1/RELEASE.md`](../../releases/NH-1.2-RC1/RELEASE.md). The folder and the binary keep the R03.0 name so that the installer and its backups keep working.

| To | Run |
| --- | --- |
| Test without hardware | `bash test-native.sh` |
| Build | `bash build-only.sh` |
| Save what is installed (G0 mode) | `bash update-app.sh --backup` |
| Install (G0 mode again) | `bash flash.command` |
| Put a saved copy back (G0 mode) | `bash update-app.sh --restore FOLDER` |
| Open the Lab | `bash "lab/sync/Start Lab.command"` |

The screens: [look](docs/NEON-14-DECEMBER.md), [commands and dictionary](docs/NEON-AND-DICTIONARY.md). Licenses: [`THIRD-PARTY.md`](THIRD-PARTY.md). Older notes are kept below and in `docs/`.

---

# R03.0 Sync candidate

See RELEASE-R030.md for scope and the matched Lab in `lab/sync/`. ESP32 target compilation and hardware acceptance remain pending.

---

# Night Heron ADV R02.9 — Refinement

Source candidate; see RELEASE-R029.md and VALIDATION.txt. Read before flashing. Local build uses pinned PlatformIO dependencies. No C5 update, no full erase, no SD integration. Native tests are not a substitute for target compilation or hardware acceptance.

```sh
bash build-only.sh
# After success, close serial Lab, place correct Cardputer into G0 mode:
bash flash.command
# Known-good R02.7 rollback in G0 mode:
bash update-app.sh --rollback
```

Open lab/phosphorescent.html through a localhost HTTP server for local USB diagnostics. lab/BASE44-R029.md is the Base44 integration handoff.
