# Short words, and the DICTIONARY card

![Screens drawn by the firmware](../assets/neon-preview.png)

## Look

HERON chose the 14 December look on 23 December: see [NEON-14-DECEMBER.md](NEON-14-DECEMBER.md). It replaces the violet headers and outlined rows this page used to describe.

**SETTINGS / Neon glow** switches the halo off. It uses the byte that was "High contrast", with the same default, so saved settings carry over. `tests/screens` checks every screen with the glow on and off.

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
