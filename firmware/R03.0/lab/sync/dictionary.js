const DICTIONARY=[
  {
    "name": "LAB CONTRACT",
    "alias": "",
    "detail": "Shared UI and CLI contract"
  },
  {
    "name": "LAB STATUS",
    "alias": "",
    "detail": "Current instrument / busy state"
  },
  {
    "name": "SURVEY STATUS",
    "alias": "",
    "detail": "Merged S3/C5 snapshot status"
  },
  {
    "name": "SURVEY START",
    "alias": "",
    "detail": "Guarded passive S3/C5 survey"
  },
  {
    "name": "SURVEY CANCEL",
    "alias": "",
    "detail": "Cancel merged survey"
  },
  {
    "name": "SURVEY PAGE",
    "alias": "",
    "detail": "Read completed snapshot page 1-4"
  },
  {
    "name": "4CAST",
    "alias": "4C",
    "detail": "Forecast via C5; default 02129 or five-digit US ZIP"
  },
  {
    "name": "ALIAS",
    "alias": "",
    "detail": "SET name command / DEL name / LIST"
  },
  {
    "name": "FAULTS",
    "alias": "",
    "detail": "Recent system faults"
  },
  {
    "name": "SELFTEST",
    "alias": "",
    "detail": "Passive subsystem state"
  },
  {
    "name": "MODE",
    "alias": "M",
    "detail": "List 1-26 or select by number/name"
  },
  {
    "name": "MODE STATUS",
    "alias": "MS",
    "detail": "Selected compatibility mode"
  },
  {
    "name": "EXIT",
    "alias": "",
    "detail": "Return to logical idle"
  },
  {
    "name": "FIELD STATUS",
    "alias": "FS",
    "detail": "Bounded field session and link recovery"
  },
  {
    "name": "FIELD CANCEL",
    "alias": "FC",
    "detail": "Stop active or queued field session"
  },
  {
    "name": "BUILD",
    "alias": "B",
    "detail": "Candidate identity"
  },
  {
    "name": "HEALTH",
    "alias": "HL",
    "detail": "Instrument state and reset"
  },
  {
    "name": "CHRONOS",
    "alias": "CH",
    "detail": "Monotonic clock and last C5 RTT"
  },
  {
    "name": "NFC PROBE",
    "alias": "NP",
    "detail": "Grove and cap ACK probe"
  },
  {
    "name": "NFC WRITE TEST",
    "alias": "NWT",
    "detail": "Write fixed text to empty formatted NTAG213"
  },
  {
    "name": "NFC EMU TEST",
    "alias": "NE",
    "detail": "Original NDEF text profile 20s"
  },
  {
    "name": "BLE SCAN",
    "alias": "BS",
    "detail": "Passive 5 second scan"
  },
  {
    "name": "BLE STATUS",
    "alias": "BT",
    "detail": "Volatile BLE summary"
  },
  {
    "name": "BLE CANCEL",
    "alias": "BC",
    "detail": "Stop scan"
  },
  {
    "name": "LORA INIT",
    "alias": "LI",
    "detail": "Initialize cap"
  },
  {
    "name": "LORA RX",
    "alias": "LR",
    "detail": "120s receive window"
  },
  {
    "name": "LORA STATUS",
    "alias": "LT",
    "detail": "Radio status"
  },
  {
    "name": "LORA STOP",
    "alias": "LX",
    "detail": "Stop radio"
  },
  {
    "name": "LORA CONFIG",
    "alias": "LC",
    "detail": "kHz BW SF CR sync hex"
  },
  {
    "name": "LORA PACKET",
    "alias": "LP",
    "detail": "Last received packet hex"
  },
  {
    "name": "LORA TX",
    "alias": "LTX",
    "detail": "One armed bench hex packet"
  },
  {
    "name": "GPS START",
    "alias": "GS",
    "detail": "10min GNSS acquisition"
  },
  {
    "name": "GPS STATUS",
    "alias": "GT",
    "detail": "GGA/RMC/GSV fix / motion / age"
  },
  {
    "name": "GPS STOP",
    "alias": "GX",
    "detail": "Stop probe"
  },
  {
    "name": "CONNECT",
    "alias": "C",
    "detail": "Resume saved S3 Wi-Fi; physical R after brownout"
  },
  {
    "name": "STATUS",
    "alias": "S",
    "detail": "Local terminal status"
  },
  {
    "name": "VERSION",
    "alias": "V",
    "detail": "Firmware identity"
  },
  {
    "name": "UPTIME",
    "alias": "UP",
    "detail": "Seconds since boot"
  },
  {
    "name": "MEMORY",
    "alias": "MEM",
    "detail": "Internal heap and stack"
  },
  {
    "name": "PING",
    "alias": "P",
    "detail": "Local responsiveness"
  },
  {
    "name": "SYSTEM",
    "alias": "SYS",
    "detail": "Chip and partition details"
  },
  {
    "name": "INFO",
    "alias": "I",
    "detail": "Same as SYSTEM"
  },
  {
    "name": "POWER",
    "alias": "PWR",
    "detail": "Battery estimate / uptime / CPU / charge / ADC guard"
  },
  {
    "name": "NETINFO",
    "alias": "NET",
    "detail": "Network availability"
  },
  {
    "name": "CAPS",
    "alias": "CAP",
    "detail": "Supported instruments"
  },
  {
    "name": "NFC INFO",
    "alias": "N",
    "detail": "Reader information"
  },
  {
    "name": "NFC SCAN",
    "alias": "NS",
    "detail": "Start read-only tag scan"
  },
  {
    "name": "NFC STATUS",
    "alias": "NR",
    "detail": "Tag scan result"
  },
  {
    "name": "NFC NDEF",
    "alias": "ND",
    "detail": "Read decoded NDEF result"
  },
  {
    "name": "NFC CANCEL",
    "alias": "NC",
    "detail": "Close reader session"
  },
  {
    "name": "BUS INFO",
    "alias": "BUS",
    "detail": "Grove pin mapping"
  },
  {
    "name": "DISPLAY STATUS",
    "alias": "DS",
    "detail": "Artwork and display timing"
  },
  {
    "name": "HEX",
    "alias": "HX",
    "detail": "Decimal to hexadecimal"
  },
  {
    "name": "DEC",
    "alias": "DC",
    "detail": "Hexadecimal to decimal"
  },
  {
    "name": "HELP",
    "alias": "H",
    "detail": "Quick command guide"
  },
  {
    "name": "DICT",
    "alias": "D",
    "detail": "Dictionary page or search; e.g. D NFC 2"
  },
  {
    "name": "ALIASES",
    "alias": "A",
    "detail": "List command shortcuts"
  },
  {
    "name": "CLEAR",
    "alias": "CLS",
    "detail": "Clear local terminal screen/history"
  },
  {
    "name": "WEB STATUS",
    "alias": "WEB",
    "detail": "HTTP availability"
  },
  {
    "name": "C5 INFO",
    "alias": "C5",
    "detail": "Direct C5 connection state"
  },
  {
    "name": "C5 RESULT",
    "alias": "WR",
    "detail": "Last framed diagnostic"
  },
  {
    "name": "C5 CANCEL",
    "alias": "WC",
    "detail": "Cancel pending request"
  },
  {
    "name": "C5 PING",
    "alias": "WP",
    "detail": "Start direct diagnostic"
  },
  {
    "name": "C5 STATUS",
    "alias": "WS",
    "detail": "Start C5 status request"
  },
  {
    "name": "C5 MEMORY",
    "alias": "WM",
    "detail": "Start C5 heap request"
  },
  {
    "name": "C5 REMOTE INFO",
    "alias": "WI",
    "detail": "Remote chip info"
  },
  {
    "name": "C5 VERSION",
    "alias": "WV",
    "detail": "Remote firmware"
  },
  {
    "name": "C5 NETINFO",
    "alias": "WN",
    "detail": "Remote network"
  },
  {
    "name": "C5 CHANNEL",
    "alias": "WCH",
    "detail": "Remote channel"
  },
  {
    "name": "C5 UPTIME",
    "alias": "WU",
    "detail": "Remote uptime"
  },
  {
    "name": "C5 COMMANDS",
    "alias": "WLS",
    "detail": "Remote command inventory (v6.7)"
  },
  {
    "name": "C5 WIFI HELP",
    "alias": "WWH",
    "detail": "Remote Wi-Fi help"
  },
  {
    "name": "C5 WIFI SCAN24",
    "alias": "W24",
    "detail": "2.4 GHz AP discovery"
  },
  {
    "name": "C5 WIFI SCAN5",
    "alias": "W5",
    "detail": "5 GHz AP discovery"
  },
  {
    "name": "C5 CAPS",
    "alias": "WCP",
    "detail": "Remote capability list"
  },
  {
    "name": "C5 TIME",
    "alias": "WT",
    "detail": "Remote time"
  },
  {
    "name": "C5 BRIDGE STATUS",
    "alias": "WB",
    "detail": "Remote bridge status"
  },
  {
    "name": "MARKET STATUS",
    "alias": "MKT",
    "detail": "Desktop market guidance"
  },
  {
    "name": "TAPE",
    "alias": "TP",
    "detail": "Desktop ticker guidance"
  },
  {
    "name": "LAB EVIDENCE STATUS",
    "alias": "",
    "detail": "Read volatile edge journal status"
  },
  {
    "name": "LAB EVIDENCE SNAPSHOT",
    "alias": "",
    "detail": "Freeze metadata-only journal copy"
  },
  {
    "name": "LAB EVIDENCE PAGE",
    "alias": "",
    "detail": "Read frozen journal page 1-8"
  },
  {
    "name": "C5 PEER",
    "alias": "",
    "detail": "Observed bridge identity and freshness"
  },
  {
    "name": "C5 MESH STATUS",
    "alias": "",
    "detail": "Read native C5 mesh profile / state"
  },
  {
    "name": "H2 STATUS",
    "alias": "",
    "detail": "Read local H2 UART state"
  },
  {
    "name": "H2 RESULT",
    "alias": "",
    "detail": "Read bounded raw H2 capture"
  },
  {
    "name": "H2 STATE",
    "alias": "",
    "detail": "Query armed H2 role / address"
  },
  {
    "name": "H2 CHANNEL",
    "alias": "",
    "detail": "Query armed H2 channel"
  },
  {
    "name": "H2 ADDRESS",
    "alias": "",
    "detail": "Query armed H2 addresses"
  },
  {
    "name": "H2 NEIGHBORS",
    "alias": "",
    "detail": "Query armed Thread H2 neighbors"
  }
];
