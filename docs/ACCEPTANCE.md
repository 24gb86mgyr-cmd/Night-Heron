# Hardware acceptance — v0.1.1-demo

Status: pending. Record the board, Arduino core, M5Cardputer/M5Unified/M5GFX versions and actual settings before upload.

| Check | Expected |
| --- | --- |
| Verify | No compiler or linker errors |
| Boot | 10005 title and DEMO indicator |
| Display | Landscape, readable header/columns/footer |
| . and ; | Scroll down/up; bounded at first and last page |
| / and , | Page down/up; no blank or invalid rows |
| r or Enter | Redraw fixed fixture; no live request |
| o | Flip display 180 degrees; navigation still works |
| USB serial | Version, display dimensions, sprite allocation and page indices (CDC permitting) |
| a / m | About and market views |
| HELP, ping, VERSION, STATUS | Case-insensitive command responses |
| TAPE | Framed 12-row DEMO snapshot |
| Overlong line then PING | Rejected in full; subsequent PONG |
| Idle 10 minutes | No reboot, hang or unintended changes |
| Reboot | Initial page restored |
| Rollback | Known working BitPirate image can be restored |

Never interpret demo data as live quotes. Keep both the C5 firmware and its configuration unchanged. If the build or upload fails, capture the complete error and stop rather than guessing new settings.
