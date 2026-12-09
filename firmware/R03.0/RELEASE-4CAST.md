# R02.8.1 — 4CAST, stage 1

This candidate extends R02.8 (not physically accepted yet); R02.7 is the known-good rollback. No new boot initialization, display buffer, background request or TLS client on ADV. `4CAST` or `4C` defaults to 02129; `4CAST 90210` selects an exact five-digit US ZIP. The existing framed C5 connection performs the lookup. Connect via saved Wi-Fi first. On keyboard, the existing asynchronous terminal renderer prints the framed response; over USB use C5 RESULT. A complete frame is not a guarantee of successful weather retrieval: read the C5 payload for upstream errors. The C5's currently installed build and exact weather allowlist are not hardware verified in this release. Do not reflash C5 just to test this route.

## Web Lab
Open `lab/4cast.html` in a browser (if direct file-origin requests fail, serve using `python3 -m http.server 8080 --bind 127.0.0.1` from the lab directory). The preview is an independent, live-data implementation; it does not modify the deployed Base44 app. See lab/BASE44.md for the small integration change. Weather uses Open-Meteo model estimates; NWS alerts are independent. NOAA radar is a composite MRMS reflectivity image, not a station-specific scan. No fake weather values. Source time availability is identified separately from retrieval time. Radar animation stays on NOAA's official site for now. SWPC and weather radio remain links, not integrated data services.

## Validation
Run `bash test-native.sh` and `bash build-only.sh`. Native tests do not prove ESP32 compilation or physical operation. Verify existing boot, Wi-Fi, WEXP PING, 4CAST, invalid ZIP, disconnect, and R02.7 rollback on hardware before acceptance. No additional C5 firmware or Base44 deployment has been performed.
