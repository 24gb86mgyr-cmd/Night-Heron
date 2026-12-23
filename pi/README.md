# nh: the Pi and the C5 on a 23x5 screen

A read-only helper for SSH sessions from the Cardputer (ADVian: 23 columns, 5 rows, `TERM=dumb`). One Python file, standard library only.

```
pi> nh
OK C5 online 12s 48ms
OK Pi 51C, 5.0G free
OK SSH open
OK 15 checks, up 3d
pi>
```

| Type | Or | Shows |
|---|---|---|
| `nh` | `nh s` | C5, Pi, SSH, and the worst of everything else |
| `nh c5` | `nh c` | Last answer, answer rate, channel and signal, comebacks |
| `nh pi` | `nh p` | Heat, load, uptime, memory, disk, Wi-Fi, USB serial ports |
| `nh check` | `nh ch` | Preflight, worst first. ENTER for more, `q` to stop |
| `nh key` | `nh k` | This Pi's SSH fingerprint, broken as the Cardputer breaks it |
| `nh watch` | `nh w` | `nh` every 5 seconds. Ctrl+C ends it, or 10 minutes |
| `nh history` | | Four rows of persisted C5 freshness and 24-hour totals from ATLAS |
| `nh report` | | A shareable assessment of Pi health, C5 freshness and overlapping pollers |
| `nh ask MODEL QUESTION` | | A local Ollama assessment using the same report |

`OK` fine, `??` look at it, `!!` broken. Exit code 0, 1 or 2 to match.

## What it does not do

- It changes nothing: no writing, no sudo, no settings, no service control.
- It talks to 127.0.0.1 only. The C5 state comes from `nh-sentinel-watch` and NEXUS. It never opens the C5's own port, because only one poller should.
- It does not trust NEXUS's `ok: true`, which can stay true while the C5 is gone. It goes by the age of the last thing heard.
- It prints no address, host name, user name, network name or position. Keep the output of `nh key` out of issue threads all the same.

## Ask the Pi over SSH

From the Pi's SSH shell, run `nh report` to get an assessment without a model. On the Mac, the same report works in a non-interactive session with `ssh pi-host '~/.local/bin/nh report'`.

For free-form questions, run `ollama list` **on the Pi** to choose a locally installed model, then use `nh ask MODEL 'What should I check next?'`. Configure Ollama for local-only operation with `OLLAMA_NO_CLOUD=1` on its service before using this path for offline work. The helper connects only to the loopback Ollama API, passes the question and the sanitized report, and prints the answer without running it. It does not start Ollama or pull models. Keep the model small enough to leave memory for NEXUS. If the model is unavailable, `nh report` is still usable.

## Install, by HERON, on the Pi

Nothing installs it for you. From a reviewed checkout:

```sh
python3 -m unittest discover -s pi/tests
install -Dm755 pi/nh ~/.local/bin/nh
```

Log in again so the shell finds it. To remove it: `rm ~/.local/bin/nh`.

Armbian's welcome text is wider than 23 columns. To silence it for your own account: `touch ~/.hushlogin`.

## Checking the fingerprint before you type a password on the Cardputer

ADVian shows the Pi's fingerprint in three rows and waits for `Y`. That is the only thing that tells your Pi from another machine answering in its place, so compare it with one you got **without** using that same connection.

1. **Best: at the Pi itself**, with a keyboard and screen, or its serial console. Run `nh key`. It must say `OK ED25519, this Pi`.
2. **Also good: a computer that already knew this Pi.** Log in from it and run `nh key`. It says `?? seen over SSH`. Accept it only if `ssh` did *not* ask "Are you sure you want to continue connecting" this time.
3. On the Cardputer, compare all three rows, every character: 20, 20 and 10. Press `Y` only if they all match.
4. If they do not match, press ESC and type no password.

`nh key` asks the running sshd for its key over loopback and compares it with the file on disk. `!! host key differs` means the two disagree: do not log in until you know why. `?? host key unproven` means only one of them could be read.

Without this helper, at the Pi:

```sh
ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub
```

## Tests

`pi/tests/test_nh.py` checks every state against invented Pis, that no row is longer than 22 columns or cut, and that invented addresses, names and positions never appear in the output. It then starts a real sshd, asks for a `dumb` 23x5 PTY as ADVian does, and draws the result with ADVian's own terminal rules. It has not run on the actual Orange Pi yet.
