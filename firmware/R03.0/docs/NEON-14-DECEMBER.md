# The 14 December look, readable

![Screens drawn by the firmware](../assets/neon-preview.png)

HERON's reference is R03.5.2 of 14 December: a dark plate with a green name, a pink stroke under it, an amber counter, the full-color neon signs, thin amber arrows and a row of page dots. This is that look at the type size the panel needs. Only the drawing changed: keys, commands, pages and radio behavior are as before, and so is the startup picture. DICTIONARY and ADVian are drawn in it too; the SSH shell uses the Terminal's type and cursor.

- **Signs:** the original artwork (`src/CarouselArt.h`) is drawn again. It was still in the source, but nothing had drawn it since 15 December. `tools/neon-icons.py` adds ZIGBEE/THREAD and MESHCORE in the same style.
- **Lettering:** the classic 5x7 letters, bent into tubes. They are the display library's own default, which R03.5.2 used and ESP32 Bit Pirate still uses. `tools/generate-panel-font.py` joins each letter's dots with a round pen, so the shapes stay and the pixels go. Capitals are 15 px. A line uses the wide cut when it fits and the narrow one when it needs all 23 columns. Only `l` is redrawn, with a foot, because the original is nearly a twin of `1`. BSD license, `assets/LICENSE-glcdfont.txt`.
- **Selection:** a lit plate, a pink stroke at its edge, and the value in amber.
- **Terminal:** laid out like a Linux console. Fixed-width type, a login greeting, `heron@nh:~$` with the mode as the path, the prompt on the line after the last answer, long commands wrapping instead of sliding out of view, a block cursor, and `--More--` for long answers. Seven lines in place of six.

`tests/screens` measures the result as drawn: every letter against each pixel beside it, halo included, at 4.5:1 or better.
