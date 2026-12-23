# Third-party software in this firmware and its Lab

Night Heron's own code is MIT (`LICENSE` at the repository root). The build also contains:

| Component | Version used | License | Where its text is |
| --- | --- | --- | --- |
| LibSSH-ESP32, a port of libssh | commit `343fce1c` | **LGPL-2.1**, parts BSD | `licenses/LibSSH-ESP32-LGPL-2.1.txt`, `licenses/LibSSH-ESP32-BSD.txt` |
| MeshCore, with ed25519 | pinned in `tools/prepare-meshcore.py` | MIT; zlib-style for ed25519 | copied next to the sources by that script |
| ESP32 Bit Pirate (compatibility modes) | v1.8 | MIT | `UPSTREAM-LICENSE.txt` |
| Adafruit GFX 5x7 letters | drawn into `src/PanelFont.h` | BSD | `assets/LICENSE-glcdfont.txt` |
| M5Cardputer, M5Unified, M5GFX, M5Unit-NFC, M5UnitUnified, M5Utility, M5HAL | `platformio.ini` | MIT; M5GFX includes BSD parts | their repositories |
| RadioLib | 7.1.2 | MIT | its repository |
| Crypto (rweather) | 0.4.0 | MIT | its repository |
| Arduino core for ESP32 and ESP-IDF | platform 55.03.37 | LGPL-2.1 and Apache-2.0 | their repositories |
| esptool-js (Lab only) | 0.7.1, unmodified | Apache-2.0 | `lab/sync/vendor/esptool-js-LICENSE.txt` |

## The LGPL parts

libssh and the Arduino core are linked into one image. You may change them and build the firmware again: every source file is public, `platformio.ini` pins each version, and `build-only.sh` makes the same image from them. Source for a release is the commit named in its notes.
