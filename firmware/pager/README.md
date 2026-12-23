# MeshCore pager

A standalone MeshCore pager for the Cardputer ADV with the Cap LoRa-1262. It reads and stores messages, holds drafts, and shares both with the MeshCore phone app over Bluetooth. It needs no Wi-Fi, Pi, C5 or phone.

**It cannot transmit.** There is no transmit call in the firmware. **Not yet run on hardware.**

## What it does

- Opens to an inbox, unread first. ENTER opens a talk, typing starts a draft, ENTER reviews it, ESC goes back.
- Keeps listening while the screen is black. The key that wakes it does nothing else.
- Stores the last 64 messages and 6 drafts through restarts and power cuts.
- Uses the same node identity as PHOSPHOR.
- Uses PHOSPHOR's type and colors, from `firmware/R03.0/src`.

Every action is on screen. H only explains.

## How it is built

| Part | Job |
|---|---|
| MeshCore companion-v1.19.0, unmodified, pinned | Decrypts, keeps contacts and channels, talks to the phone |
| `PagerRadio` | The SX1262, receive only. A packet the engine wants to send is counted and dropped here |
| `PhoneGate` | Only listed phone commands reach the engine. Everything else gets an error |
| `PagerLog` | Messages and drafts, each record with a checksum |
| `main.cpp` | Screens and keys |

It is separate from PHOSPHOR because MeshCore's Bluetooth class needs an older toolchain (Bluedroid) than PHOSPHOR uses.

## What the phone can do

Read messages, contacts and channels, rename the node, edit contacts, join channels, and set the clock.

It gets an error for sending anything, changing radio settings or power, and reading keys or resetting. A command from a newer app is refused until someone has read what it does.

**Text typed on the Cardputer does not appear on the phone.** MeshCore has no way to report it.

## Limits

- **No acknowledgements.** The sender does not learn that a message arrived, and may repeat it. Copies are hidden here and on the phone.
- **Times.** Until the phone sets the clock, anything from before the last restart says `earlier`.
- **Radio.** While it runs, the radio belongs to the pager. RADIO, ENTER pauses it.
- Text shows as plain letters. Accents are dropped and emoji become `?`.

## Flash

**Do not flash yet.** The procedure, backup and rollback are ARGUS's and the decision is HERON's. What it involves:

- It uses the same partition table as PHOSPHOR. The app goes to 0x10000 and **replaces PHOSPHOR's app**. Saved settings and the identity stay.
- On first start it formats the `spiffs` partition, which PHOSPHOR does not use.
- To go back, flash PHOSPHOR's app to 0x10000. If a later layout holds both programs, MORE, Back to PHOSPHOR restarts into the other one.

## First check on the device

1. Wi-Fi, phone, Pi and C5 off. The inbox shows, and RADIO says `LISTENING`.
2. Leave it three minutes with a black screen, then have a MeshCore node send a public message. It beeps and stays black.
3. Press a key. The screen returns with the message unread. Nothing else happens.
4. Write a draft, connect and disconnect the phone. The draft is still there.
5. Try to send from the phone. The phone shows an error and the pager says `REFUSED`.

No packets at all usually means no node nearby. RADIO's second page shows the noise floor.

USB at 115200 answers `?` with one line of counters. It takes no other command.

## Test

```
bash tests/run.sh
```

This runs the whole pager with the real engine on a simulated Cardputer, radio and phone. A second simulated node sends real encrypted packets. `bash tests/run.sh pictures` also writes every screen as an image.
