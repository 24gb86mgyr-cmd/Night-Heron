# R03.1 evidence workbench candidate

A browser-only increment on the R03.0 source baseline. No changes to firmware, C5 framing, command allowlists, flashing, RF controls or persisted device settings.

Export a session JSON from Console, open Evidence Workbench in the Lab sidebar, then import one or two files. The comparison operates on the last recorded response per command and displays raw text with timestamps. Changes are literal text differences, not fault diagnoses. No automatic upload, serial connection or device action. Imported files are untrusted and rendered with textContent. Records are limited to 180, each response to 32768 characters, file to 2 MiB. Clear discards references to imported data; it does not guarantee secure memory erasure. Exported change index omits response bodies but may still include command text and timestamps.

Run `node lab/sync/test-evidence.cjs` from the R03.0 directory. Candidate requires browser smoke testing before promotion; native firmware unchanged. Existing source checksums remain enforced. This is a Lab feature version, not a new device firmware version.
