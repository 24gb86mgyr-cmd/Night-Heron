# Build gate

The existing Arduino sketch path is retained. Open firmware/MicroTerminal/MicroTerminal.ino with TerminalCore.h in the same folder. Select the installed M5Cardputer board and ADV-compatible library. Record installed core and library versions. Verify before upload. Preserve recoverable BitPirate source and binary; disconnect C5 from Mac before any Cardputer upload.

Host-side tests (no Arduino libraries required):

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/terminal_core_test.cpp -o /tmp/10005-core-test
/tmp/10005-core-test
```

These tests exercise the parser, line framing, fixture and navigation bounds only. They do not establish successful cross-compilation, display compatibility, USB behavior or hardware acceptance. Do not publish a binary until actual hardware tests pass.

Rollback: prior offline v0.1.0-demo source at commit cbf20357eb2dcc1aee63bc734bf06a7efbfa9df6. Restore a known working BitPirate binary if returning to Wireless Expander.
