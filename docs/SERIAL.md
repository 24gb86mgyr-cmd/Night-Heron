# 10005 serial interface (v0.1.1-demo)

USB serial, 115200 baud, LF or CRLF terminated ASCII. Command names are case-insensitive; outer spaces/tabs are ignored. Maximum 96 characters excluding CR/LF. Overlong or invalid lines are rejected in full until the next LF. No authentication is provided: local USB lab interface only.

| Command | Function |
| --- | --- |
| HELP / ? | List commands |
| PING | PONG |
| VERSION | Firmware version |
| STATUS | Source, rows, position, screen, uptime |
| TAPE | BEGIN TAPE DEMO count, Q symbol price change rows, END TAPE |
| NEXT / PREV | Scroll one row |
| PAGE UP / PAGE DOWN | Scroll one page |
| HOME | First row |
| REFRESH | Reload fixed sample data; no network request |
| ROTATE | Flip landscape |
| MARKET / ABOUT | Switch view |

Keyboard: ; . scroll, , / page, r or Enter reload, o flip, a about, m market. All data in this revision are fictional examples, not trading signals or market observations. Future live feeds require explicit source and time metadata. The demo transport must never accept or represent live data as validated.
