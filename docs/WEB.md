# 10005 Terminal — private local preview

The first browser client uses a restrained financial-broadsheet layout, charcoal and aged ivory, muted amber, original street-clock line artwork and compact terminal controls. The art is a schematic illustration, not historical photography. No third-party assets, fonts, APIs or runtime package dependencies.

From the repository root:

```sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory web
```

Open http://127.0.0.1:8000 in Chrome or Edge. Stop the server with Ctrl+C. Do not publish this private project or bind it to an external interface.

Market: sample fixture matches Embedded v0.1.1-demo. Search, sort, select instrument, reset. Device: manually choose the USB port, connect at 115200, PING, VERSION, STATUS, READ TAPE, HELP. A valid complete DEMO frame replaces the local sample table; cached USB snapshots are labelled when disconnected. No connection is opened automatically. No network or market credentials and no live trading. Firmware and its tests remain unchanged.

Browser acceptance: verify layout at desktop/mobile, filter, sort, selected row, reset, tabs, keyboard navigation, unsupported-browser notice, permission cancellation, connect/disconnect/reconnect, PONG and 12-row demo tape. Disconnect the C5 from the computer and close any other serial monitor before testing. Use only a Cardputer running the appropriate firmware. Do not flash as part of website testing.

Portable checks: seven assertions of the exact core parser/line-reader functions were executed before committing (valid/incomplete/duplicate/non-demo/malformed/overflow frames and bounded chunking). Full browser rendering and actual USB hardware tests are pending.
