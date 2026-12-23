# BEACON

A second LoRa node for PHOSPHOR's bench tests: a Heltec WiFi LoRa 32 V3 that listens on PHOSPHOR's BENCH TX preset, shows what it hears, and sends one packet only when you press its button twice.

It takes the radio profile, the transmit rule and the arm / single use / 10 s pause guard straight from `firmware/R03.0/src/RadioPolicy.h`. Wi-Fi and Bluetooth stay off. USB can ask for status (`?`) but cannot transmit.

**Not yet run on hardware.**

## Before power-on

- Use the **902-928 MHz** version of the board.
- Never transmit with nothing on the LoRa connector.
- The unit that **transmits** wears the 50 ohm dummy load. The unit that **listens** wears the antenna. About a meter apart.
- The two tests send in opposite directions, so the load and the antenna **change places** between them. Swap them with both units unplugged.

| | PHOSPHOR | BEACON |
|---|---|---|
| Test 1: PHOSPHOR transmits | dummy load | antenna |
| Test 2: BEACON transmits | antenna | dummy load |

## What counts as proof

- **Pass:** the receiving unit shows the same text that was sent. Nothing else counts.
- `TX DONE` or a rising sent counter only says the sender finished. It is not proof.
- **Nothing received is inconclusive, not a failure.** A dummy load is built to radiate almost nothing, so a good radio can go unheard. Move the units closer and repeat before suspecting hardware.

## Flash (HERON)

Plug it into the Mac by USB. From this folder:

```
pio run -t upload
```

Or use the CI artifact `beacon-heltec-v3`, which has one file for address 0x0 and its SHA-256:

```
esptool --chip esp32s3 write-flash 0x0 beacon-heltec-v3.bin
```

## Test 1: PHOSPHOR transmits

0. Dummy load on PHOSPHOR, antenna on BEACON.
1. BEACON shows `LISTENING`, `915.0 MHz`, `BW500 SF9`.
2. On PHOSPHOR: RADIO, PROFILE, Preset, press ENTER until it reads BENCH TX.
3. TEXT: press T, type a message, ENTER to review, ENTER to arm, Y to send.
4. **Pass:** BEACON shows the same text.

## Test 2: PHOSPHOR receives

0. Unplug both. Move the dummy load to BEACON and the antenna to PHOSPHOR. Plug both in.
1. On PHOSPHOR: RADIO, RX, ENTER. It listens for 120 s.
2. On BEACON: press the PRG button once. It shows `TX ARMED`. Press again to send.
3. **Pass:** PHOSPHOR's second card shows `BEACON 1 / ...`.

BEACON waits 10 s between packets. An armed button lapses after 30 s.

## Record

USB serial at 115200 prints one line per packet:

```
RX n=1 rssi=-42.0 snr=9.5 bad=0 text="hello"
```

`bad` counts packets that arrived damaged. Signal strength into a dummy load says nothing about range.

## Receive check without this firmware

Stock Meshtastic on the same board, region US, default LongFast channel, matches PHOSPHOR's US LONGFAST preset. PHOSPHOR should count its packets and show signal strength. The text is encrypted, so it will look like noise.

## Test

```
c++ -std=gnu++17 -I tests/board tests/beacon.cpp -o /tmp/beacon && /tmp/beacon
```
