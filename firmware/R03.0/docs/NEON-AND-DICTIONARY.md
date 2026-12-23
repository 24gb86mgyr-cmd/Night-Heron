# The neon look, and the DICTIONARY card

![Screens drawn by the firmware](../assets/neon-preview.png)

## Look

Colored tubes and a soft halo on black, in the palette of the original carousel art. The type sizes of RC1 did not change.

- **Home screen:** the original twelve signs (`src/CarouselArt.h`) are drawn again, full size. They were still in the source, but nothing had drawn them since 15 December. `tools/neon-icons.py` adds the two they do not cover, ZIGBEE/THREAD and MESHCORE.
- **Every screen:** `src/PanelDraw.h` paints each row as one strip: field, halo, letters, outline. There are no filled bars left except TX ARMED and other states that must not be missed, which stay solid red.
- **Selection** is a lit amber outline. **Terminal** answers are phosphor green, what was typed is pink, errors are amber.
- **SETTINGS / Neon glow** switches the halo off. It uses the byte that was "High contrast", with the same default, so saved settings carry over.
- **Legibility is measured.** `tests/screens` still requires 15 px capitals and 4.5:1 contrast. It now also compares every letter with the pixels beside it as drawn, halo included, with the glow on and off.
- The startup picture is unchanged. The MeshCore pager uses the same drawing code and gets the same look.

## Words that work everywhere

In every Terminal mode, and over USB:

| Type | For |
| :--- | :--- |
| `c` | connect to the saved Wi-Fi |
| `s` | status of the mode you are in |
| `scan` | look around: Wi-Fi, or what the mode hears. `scan ble`, `scan nfc`, `scan 24`, `scan 5` |
| `x` | stop whatever is running |
| `ls`, `ls -l`, `ls -a` | commands here, with details, all of them. `ls ble` lists one module |
| `d gps` | every command about GPS (`h gps` and `man gps` too) |
| `cd radio`, `cd ..` | open a card, go home (on the device only) |
| `g=gps start`, `unalias g` | make and remove your own |
| `q`, `cls`, `h` | leave the mode, clear, this list |

`ls -a` did not exist before; `ls -al` now lists everything, not only the current mode. Your own shortcuts win over synonyms such as `ip` or `bat`, never over the words above. If a saved shortcut has a name that is now built in (`X`, `SC`), only that one is dropped.

None of these reaches a transmit or write command; `tests/universal.cpp` checks that.

## The card

DICTIONARY is the last card, and `D` opens it from home. Fn+D opens it from the Terminal and ESC returns to the same line. Three tabs: BASICS, ALL, YOURS. ENTER explains the chosen entry; ENTER again types it into the Terminal without running it.
