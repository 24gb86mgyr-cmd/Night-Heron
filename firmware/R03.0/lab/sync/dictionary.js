const DICTIONARY=[
  {
    "name": "LAB CONTRACT",
    "alias": "LBC",
    "detail": "The agreed list of screens and commands this firmware and the desktop Lab share. Use it to check the Lab is speaking the same version."
  },
  {
    "name": "LAB STATUS",
    "alias": "LBS",
    "detail": "What the device is doing for the Lab right now: which instrument is busy, what is idle."
  },
  {
    "name": "SURVEY STATUS",
    "alias": "SVS",
    "detail": "A merged view of the last Wi-Fi survey from this board and the C5: how many networks, and whether a scan is still running."
  },
  {
    "name": "SURVEY START",
    "alias": "SVR",
    "detail": "Starts a passive Wi-Fi survey across this board and the C5. It listens only and never connects. Watch SURVEY STATUS for the count."
  },
  {
    "name": "SURVEY CANCEL",
    "alias": "SVC",
    "detail": "Stops a survey that is running."
  },
  {
    "name": "SURVEY PAGE",
    "alias": "SVP",
    "detail": "Reads one page (1-4) of the finished survey, once it has stopped."
  },
  {
    "name": "4CAST",
    "alias": "4C",
    "detail": "Weather from NEXUS. Bare 4CAST uses ZIP 02129; add a five-digit US ZIP for anywhere else."
  },
  {
    "name": "SCAN",
    "alias": "SC",
    "detail": "Looks around with whatever the mode you are in hears: Wi-Fi here, or add BLE, NFC, 24 or 5 to aim it."
  },
  {
    "name": "STOP",
    "alias": "X",
    "detail": "Stops whatever instrument is running right now."
  },
  {
    "name": "ALIAS",
    "alias": "ALS",
    "detail": "Your own shortcuts. Type NAME=COMMAND to make one, UNALIAS name to remove it, ALIAS on its own to list them."
  },
  {
    "name": "FAULTS",
    "alias": "FLT",
    "detail": "The faults the device has logged recently: brownouts, driver errors, resets."
  },
  {
    "name": "SELFTEST",
    "alias": "ST",
    "detail": "Checks each subsystem without starting it, and reports what is ready."
  },
  {
    "name": "MODE",
    "alias": "M",
    "detail": "Lists the compatibility modes and their numbers. M 26 is the C5 bridge."
  },
  {
    "name": "MODE STATUS",
    "alias": "MS",
    "detail": "Which mode is selected now."
  },
  {
    "name": "EXIT",
    "alias": "QUIT",
    "detail": "Leaves the current mode, back to the plain Terminal."
  },
  {
    "name": "FIELD STATUS",
    "alias": "FS",
    "detail": "Whether a bounded field session (radio, NFC, GNSS, BLE) is active, and how Wi-Fi recovers once it ends."
  },
  {
    "name": "FIELD CANCEL",
    "alias": "FC",
    "detail": "Stops an active or queued field session and frees the radios."
  },
  {
    "name": "BUILD",
    "alias": "B",
    "detail": "The exact build this firmware was made from."
  },
  {
    "name": "HEALTH",
    "alias": "HL",
    "detail": "Each instrument's state, with a way to reset the health counters."
  },
  {
    "name": "CHRONOS",
    "alias": "CH",
    "detail": "The device clock since boot, and the last round-trip time to the C5."
  },
  {
    "name": "NFC PROBE",
    "alias": "NP",
    "detail": "Checks the NFC reader answers on the Grove and cap buses without starting a session. Use it first when a tag read keeps failing."
  },
  {
    "name": "NFC WRITE TEST",
    "alias": "NWT",
    "detail": "Writes the fixed text 'Night Heron lab' to a blank, formatted NTAG213. It refuses any tag that already holds data. Present one blank tag."
  },
  {
    "name": "NFC EMU TEST",
    "alias": "NE",
    "detail": "Makes this board act as a small read-only NDEF text tag for 20 seconds, so you can test a reader. It answers reads only."
  },
  {
    "name": "BLE SCAN",
    "alias": "BS",
    "detail": "Listens for nearby Bluetooth LE devices for about five seconds, then lists them strongest first. Passive; it never connects."
  },
  {
    "name": "BLE STATUS",
    "alias": "BT",
    "detail": "The devices from the last BLE scan, strongest first."
  },
  {
    "name": "BLE CANCEL",
    "alias": "BC",
    "detail": "Stops a BLE scan early."
  },
  {
    "name": "LORA INIT",
    "alias": "LI",
    "detail": "Brings the LoRa radio up on the current profile. Do this before RX if the radio is cold."
  },
  {
    "name": "LORA RX",
    "alias": "LR",
    "detail": "Opens a receive window and shows each packet with its signal. On the RADIO card, left/right picks RX, GNSS, PROFILE or TEXT."
  },
  {
    "name": "LORA STATUS",
    "alias": "LT",
    "detail": "The radio's state: profile, packet counts, last error, and whether TX is armed."
  },
  {
    "name": "LORA STOP",
    "alias": "LX",
    "detail": "Stops the radio and disarms TX."
  },
  {
    "name": "LORA CONFIG",
    "alias": "LC",
    "detail": "Sets the radio profile: kHz BW SF CR sync-hex. It takes effect on the next INIT or RX."
  },
  {
    "name": "LORA PACKET",
    "alias": "LP",
    "detail": "The last packet received this session, in hex and text."
  },
  {
    "name": "LORA TX",
    "alias": "LTX",
    "detail": "Sends one hex packet, bench only. Needs a valid TX profile and a physical arm (ENTER on the TEXT card), then the Y key. Dummy load only."
  },
  {
    "name": "LORA TEXT",
    "alias": "LMSG",
    "detail": "Sends up to 56 printable characters over the raw radio. Write it on the TEXT card, ENTER to review and arm, then press Y. Bench, dummy load only."
  },
  {
    "name": "GPS START",
    "alias": "GS",
    "detail": "Starts GNSS and tries for a fix for up to ten minutes. It needs a view of the sky. Watch the GNSS card for satellites and position."
  },
  {
    "name": "GPS STATUS",
    "alias": "GT",
    "detail": "The current fix: satellites, position, age and motion."
  },
  {
    "name": "GPS STOP",
    "alias": "GX",
    "detail": "Stops the GNSS receiver."
  },
  {
    "name": "CONNECT",
    "alias": "C",
    "detail": "Joins the Wi-Fi network you saved. After a brownout, press the physical R to resume."
  },
  {
    "name": "STATUS",
    "alias": "S",
    "detail": "How things stand in the mode you are in."
  },
  {
    "name": "VERSION",
    "alias": "V",
    "detail": "Which firmware is running."
  },
  {
    "name": "UPTIME",
    "alias": "UP",
    "detail": "Seconds since the last boot."
  },
  {
    "name": "MEMORY",
    "alias": "MEM",
    "detail": "Free heap and stack headroom."
  },
  {
    "name": "PING",
    "alias": "P",
    "detail": "A quick check that the Terminal is answering."
  },
  {
    "name": "SYSTEM",
    "alias": "SYS",
    "detail": "Chip, flash and partition details."
  },
  {
    "name": "INFO",
    "alias": "I",
    "detail": "Same as SYSTEM: chip, memory and storage."
  },
  {
    "name": "POWER",
    "alias": "PWR",
    "detail": "Battery estimate, uptime, CPU, charge state and the voltage guard."
  },
  {
    "name": "NETINFO",
    "alias": "NET",
    "detail": "Whether Wi-Fi is up, and the address it has."
  },
  {
    "name": "CAPS",
    "alias": "CAP",
    "detail": "Which instruments this build supports."
  },
  {
    "name": "NFC INFO",
    "alias": "N",
    "detail": "About the NFC reader: the chip, and what READ, WRITE TEST and EMU TEST each do."
  },
  {
    "name": "NFC SCAN",
    "alias": "NS",
    "detail": "Reads one tag, read-only. Present a single tag within five seconds; it shows the UID, type, capacity and any NDEF."
  },
  {
    "name": "NFC STATUS",
    "alias": "NR",
    "detail": "The result of the last tag read."
  },
  {
    "name": "NFC NDEF",
    "alias": "ND",
    "detail": "The decoded NDEF records from the last read."
  },
  {
    "name": "NFC CANCEL",
    "alias": "NC",
    "detail": "Closes the reader session and clears any RF warning."
  },
  {
    "name": "BUS INFO",
    "alias": "BUS",
    "detail": "Which Grove pins carry the I2C bus."
  },
  {
    "name": "DISPLAY STATUS",
    "alias": "DS",
    "detail": "Boot-art and idle timing, brightness, and the panel geometry."
  },
  {
    "name": "HEX",
    "alias": "HX",
    "detail": "Converts a decimal number to hexadecimal."
  },
  {
    "name": "DEC",
    "alias": "DC",
    "detail": "Converts a hex number to decimal."
  },
  {
    "name": "HELP",
    "alias": "H",
    "detail": "The plain-English basics. H and a word (H GPS) finds the commands about it."
  },
  {
    "name": "DICT",
    "alias": "D",
    "detail": "Searches the dictionary. D and a word lists every command about it; add a page number for more."
  },
  {
    "name": "ALIASES",
    "alias": "A",
    "detail": "Your shortcuts first, then every built-in short form."
  },
  {
    "name": "CLEAR",
    "alias": "CLS",
    "detail": "Empties the Terminal screen and its history."
  },
  {
    "name": "WEB STATUS",
    "alias": "WEB",
    "detail": "Whether the on-device web console is reachable."
  },
  {
    "name": "C5 INFO",
    "alias": "C5",
    "detail": "The direct connection state to the C5 bridge."
  },
  {
    "name": "C5 RESULT",
    "alias": "WR",
    "detail": "The last framed answer the C5 returned."
  },
  {
    "name": "C5 CANCEL",
    "alias": "WC",
    "detail": "Cancels a C5 request that is still pending."
  },
  {
    "name": "C5 PING",
    "alias": "WP",
    "detail": "Starts a direct round-trip check to the C5."
  },
  {
    "name": "C5 STATUS",
    "alias": "WS",
    "detail": "Asks the C5 for its status."
  },
  {
    "name": "C5 MEMORY",
    "alias": "WM",
    "detail": "Asks the C5 for its free heap."
  },
  {
    "name": "C5 REMOTE INFO",
    "alias": "WI",
    "detail": "The C5's own chip details."
  },
  {
    "name": "C5 VERSION",
    "alias": "WV",
    "detail": "The firmware the C5 is running."
  },
  {
    "name": "C5 NETINFO",
    "alias": "WN",
    "detail": "The C5's network state."
  },
  {
    "name": "C5 CHANNEL",
    "alias": "WCH",
    "detail": "The radio channel the C5 is on."
  },
  {
    "name": "C5 UPTIME",
    "alias": "WU",
    "detail": "How long the C5 has been up."
  },
  {
    "name": "C5 COMMANDS",
    "alias": "WLS",
    "detail": "The commands the connected C5 image offers (v6.7)."
  },
  {
    "name": "C5 WIFI HELP",
    "alias": "WWH",
    "detail": "The C5's own Wi-Fi help."
  },
  {
    "name": "C5 WIFI SCAN24",
    "alias": "W24",
    "detail": "Asks the C5 to find 2.4 GHz access points."
  },
  {
    "name": "C5 WIFI SCAN5",
    "alias": "W5",
    "detail": "Asks the C5 to find 5 GHz access points, which this board cannot hear on its own."
  },
  {
    "name": "C5 CAPS",
    "alias": "WCP",
    "detail": "What the connected C5 image can do."
  },
  {
    "name": "C5 TIME",
    "alias": "WT",
    "detail": "The C5's clock."
  },
  {
    "name": "C5 BRIDGE STATUS",
    "alias": "WB",
    "detail": "The health of the C5 bridge link."
  },
  {
    "name": "MARKET STATUS",
    "alias": "MKT",
    "detail": "Market data lives in the desktop Lab; the S3 has no provider."
  },
  {
    "name": "TAPE",
    "alias": "TP",
    "detail": "The ticker lives in the desktop Lab."
  },
  {
    "name": "LAB EVIDENCE STATUS",
    "alias": "LES",
    "detail": "The live edge journal: how many samples it holds, how many pages, and any drops."
  },
  {
    "name": "LAB EVIDENCE SNAPSHOT",
    "alias": "LEF",
    "detail": "Freezes a metadata-only copy of the journal so it can be read out."
  },
  {
    "name": "LAB EVIDENCE PAGE",
    "alias": "LEP",
    "detail": "Reads one frozen journal page (1-8)."
  },
  {
    "name": "C5 PEER",
    "alias": "CPR",
    "detail": "The bridge identity the device has observed, and how fresh it is."
  },
  {
    "name": "ZT",
    "alias": "",
    "detail": "A summary of the Zigbee/Thread card, with its own help."
  },
  {
    "name": "ZT STATUS",
    "alias": "ZTS",
    "detail": "The local NH-MESH view; queues a refresh from the C5."
  },
  {
    "name": "ZT KEY STATUS",
    "alias": "",
    "detail": "The Zigbee/Thread key fingerprint only, never the key itself."
  },
  {
    "name": "ZT KEY CLEAR",
    "alias": "",
    "detail": "Erases the Cardputer's Zigbee/Thread key."
  },
  {
    "name": "ZT DO",
    "alias": "",
    "detail": "Signs and sends one mesh operation, e.g. ZT DO ZB PERMIT 60."
  }
];
