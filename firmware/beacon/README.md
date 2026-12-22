# BEACON

A second LoRa node for PHOSPHOR's bench tests: a Heltec WiFi LoRa 32 V3 that listens on PHOSPHOR's BENCH TX preset, shows what it hears, and sends one packet only when you press its button twice.

It takes the radio profile, the transmit rule and the arm / single use / 10 s pause guard straight from `firmware/R03.0/src/RadioPolicy.h`. Wi-Fi and Bluetooth stay off. USB can ask for status (`?`) but cannot transmit.

**Not yet run on hardware.**

## Before power-on

- Use the **902-928 MHz** version of the board.
- Never transmit with nothing on the LoRa connector. Follow the bench rule: a 50 ohm dummy load on the unit that is transmitting, an antenna on the one that is listening, about a meter apart.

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

1. BEACON shows `LISTENING`, `915.0 MHz`, `BW500 SF9`.
2. On PHOSPHOR: RADIO, PROFILE, Preset, press ENTER until it reads BENCH TX.
3. TEXT: press T, type a message, ENTER to review, ENTER to arm, Y to send.
4. **Pass:** BEACON shows the same text, and its count goes up by one.

## Test 2: PHOSPHOR receives

1. On PHOSPHOR: RADIO, RX, ENTER. It listens for 120 s.
2. On BEACON: press the PRG button once. It shows `TX ARMED`. Press again to send.
3. **Pass:** PHOSPHOR's packet count goes up, and its second card shows `BEACON 1 / ...`.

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
