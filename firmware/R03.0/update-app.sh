#!/bin/bash
set -euo pipefail
umask 077
export NH_STABILITY_ROOT="$(cd "$(dirname "$0")" && pwd)"
PY="$HOME/.venvs/bitpirate/bin/python"
if [[ ! -x "$PY" ]]; then PY=$(command -v python3); fi
exec "$PY" - "$@" <<'PYCODE'
import argparse, glob, hashlib, os, pathlib, shutil, stat, subprocess, sys, tempfile, re
from datetime import datetime

MAC = '9c:cc:01:e2:95:dc'
BOOT = '11e0d446204ff66d7fa903f50b3db73d07ac4b504832e2a7435f2d55b6d3d588'
PART = '1b3c270cd085273aa710c0542405906d2908eebee331cb012a1ddf2dc79fac71'
OLD = '6e3d0bad3406681e02782c3c5679266143bbff3ec4375a76be2e2f2996bab9a3'
BASE = 0x10000
LIMIT = 0x400000
HOME = pathlib.Path.home()
ROOT = HOME / 'NightHeron-Recovery'
SOURCE = pathlib.Path(os.environ['NH_STABILITY_ROOT'])
APP_NAME = 'NightHeron-ADV-Unified-R03.0-Sync.bin'
PREVIOUS = HOME / 'Downloads/NightHeron-ADV-Unified-R02.7-Standalone/releases/20261207-193336/NightHeron-ADV-Unified-R02.7-Standalone.bin'

class Stop(Exception): pass

def sha(data): return hashlib.sha256(data).hexdigest()

def checked(path, digest, size):
    data = path.read_bytes()
    if len(data) != size or sha(data) != digest:
        raise Stop(f'Checksum or size mismatch: {path}')
    return data

def locate_rollback():
    candidates = [PREVIOUS]
    candidates += sorted((HOME/'Downloads').glob('NightHeron-ADV-Unified-R02.7-Standalone*/releases/*/NightHeron-ADV-Unified-R02.7-Standalone.bin'))
    candidates += sorted(ROOT.glob('R028-install-*/rollback-R027.bin'))
    candidates += sorted(ROOT.glob('R0271-install-*/rollback-R027.bin'))
    for p in candidates:
        try:
            return p, checked(p, OLD, 1753152)
        except (OSError, Stop):
            continue
    raise Stop('The independently known R02.7 rollback binary was not found or did not match its pinned SHA-256. No writes.')

def output(cmd):
    p = subprocess.Popen([str(x) for x in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', bufsize=1)
    lines = []
    for line in p.stdout:
        print(line, end='', flush=True)
        lines.append(line)
    return p.wait(), ''.join(lines)

class Device:
    def __init__(self, executable, port):
        self.executable = executable
        self.port = port
    def run(self, *args, required=True):
        if not pathlib.Path(self.port).exists() or not stat.S_ISCHR(os.stat(self.port).st_mode):
            raise Stop('USB serial port disappeared. No automatic reset or retry.')
        rc, out = output([self.executable, '--chip','esp32s3','--port',self.port,'--baud','115200','--before','no-reset','--after','no-reset','--no-stub', *args])
        if required and rc:
            raise Stop(f'esptool {args[0]} failed (exit {rc}).')
        return rc, out
    def identity(self):
        _, out = self.run('read-mac')
        if MAC not in out.lower(): raise Stop('Wrong device MAC; no write.')
    def layout(self, boot, part):
        self.run('verify-flash','--flash-mode','keep','--flash-freq','keep','--flash-size','keep','0x0',boot,'0x8000',part)
    def verify(self, path, address=BASE):
        rc, _ = self.run('verify-flash','--flash-mode','keep','--flash-freq','keep','--flash-size','8MB',hex(address),path,required=False)
        return rc == 0

def verify_chunks(device, image, data, workspace):
    # Independent device digest checks cover the exact expected app bytes.
    # Only used if whole-app verification fails. No weakening of coverage.
    folder = workspace/'verify-chunks'; folder.mkdir(exist_ok=True)
    for start in range(0,len(data),0x10000):
        file=folder/f'{start:06x}.bin'; file.write_bytes(data[start:start+0x10000])
    for start in range(0,len(data),0x40000):
        args=[]
        for offset in range(start,min(start+0x40000,len(data)),0x10000):
            args.extend([hex(BASE+offset),folder/f'{offset:06x}.bin'])
        rc,_=device.run('verify-flash','--flash-mode','keep','--flash-freq','keep','--flash-size','8MB',*args,required=False)
        if rc: return False
    return True

def main():
    parser=argparse.ArgumentParser(description='Night Heron R03.0 application installer / known-good R02.7 rollback')
    parser.add_argument('--rollback', action='store_true', help='restore known-good R02.7 application, not necessarily the exact previous app')
    parser.add_argument('--port', help='select a specific USB serial device')
    opts=parser.parse_args()
    ROOT.mkdir(mode=0o700,parents=True,exist_ok=True)
    release_path=(SOURCE/'latest-release.txt').read_text().strip()
    if not re.fullmatch(r'releases/[0-9]{8}-[0-9]{6}',release_path): raise Stop('Invalid release path; run build-only.sh first.')
    RELEASE=SOURCE/release_path
    boot=checked(RELEASE/'bootloader.bin',BOOT,19984)
    part=checked(RELEASE/'partitions.bin',PART,3072)
    entries=[line.split() for line in (RELEASE/'SHA256SUMS').read_text().splitlines()]
    matches=[row[0].lower() for row in entries if len(row)==2 and row[1]==APP_NAME and re.fullmatch(r'[a-fA-F0-9]{64}',row[0])]
    if len(matches)!=1: raise Stop('Missing or ambiguous application manifest entry.')
    NEW=matches[0]
    new=(RELEASE/APP_NAME).read_bytes()
    if not 0<len(new)<=3670016 or sha(new)!=NEW: raise Stop('New application size or checksum invalid.')
    previous,old=locate_rollback()
    print(f'R03.0 and known-good R02.7 rollback SHA-256 checks: PASS\nRollback source: {previous}',flush=True)
    executable=shutil.which('esptool')
    if not executable: raise Stop('esptool not found in PATH.')
    ports=sorted(set(p for pat in ('/dev/cu.usbmodem*','/dev/cu.usbserial*','/dev/cu.SLAB_USBtoUART*','/dev/cu.wchusbserial*') for p in glob.glob(pat)))
    if opts.port: port=opts.port
    elif len(ports)==1: port=ports[0]
    else: raise Stop(f'Expected one USB device; found {ports}. Disconnect other boards or use --port.')
    if not pathlib.Path(port).exists() or not stat.S_ISCHR(os.stat(port).st_mode): raise Stop('Selected port is not a connected serial character device.')
    if shutil.which('lsof'):
        proc=subprocess.run(['lsof',port,port.replace('/cu.','/tty.')],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
        if proc.returncode==0 and proc.stdout.strip(): raise Stop('Close all serial monitors, including Base44, first.')
    d=Device(executable,port)
    print(f'ROM-only path on {port}. No stub, no reset.',flush=True)
    d.identity()
    _,sec=d.run('get-security-info')
    if 'Secure Boot: Disabled' not in sec or 'Flash Encryption: Disabled' not in sec: raise Stop('Unexpected security configuration.')
    _,info=d.run('flash-id')
    if 'Detected flash size: 8MB' not in info and 'Detected flash size: 8 MB' not in info: raise Stop('Expected 8 MiB flash.')
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    workspace=pathlib.Path(tempfile.mkdtemp(prefix='R029-install-',dir=ROOT))
    (workspace/'rollback-R027.bin').write_bytes(old)
    (workspace/'target.bin').write_bytes(old if opts.rollback else new)
    data=old if opts.rollback else new
    target_digest=OLD if opts.rollback else NEW
    target=workspace/'target.bin'
    if len(data)>LIMIT or BASE+((len(data)+4095)//4096)*4096>0x410000: raise Stop('Application does not fit factory partition.')
    (workspace/'SHA256SUMS').write_text(f'{OLD}  rollback-R027.bin\n{target_digest}  target.bin\n')
    print(f'Local rollback copy: {workspace}/rollback-R027.bin')
    print('All existing recovery dumps are preserved. Their exact contents are not assumed valid.')
    print('Rollback is verified against the previously successful R02.7 build, NOT the currently installed application.')
    print('Only 0x10000 factory application is targeted. No full erase, partition or NVS writes. C5 is untouched.')
    print('Rollback may require reconfiguring settings if a newer application changed the NVS schema.')
    word='ROLLBACK' if opts.rollback else 'GO'
    with open('/dev/tty','w') as tty:
        tty.write(f'Type {word} to install {"R02.7 rollback" if opts.rollback else "R03.0 Sync"}: '); tty.flush()
    with open('/dev/tty','r') as tty:
        answer=tty.readline().strip()
    if answer!=word: raise Stop('Cancelled; no writes.')
    checked(workspace/'rollback-R027.bin',OLD,1753152)
    checked(target,target_digest,len(data))
    d.identity()
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    print('Writing application only. Do not unplug USB.',flush=True)
    rc,_=d.run('write-flash','--no-compress','--flash-mode','keep','--flash-freq','keep','--flash-size','8MB',hex(BASE),target,required=False)
    if rc: print(f'Write command returned {rc}; checking actual flash contents without retrying the write.',flush=True)
    if not d.verify(target):
        print('Whole-image verification failed; checking every application byte through smaller digest regions.',flush=True)
        if not verify_chunks(d,target,data,workspace):
            raise Stop('Application verification failed. Do not boot as a verified installation. Preserve logs and use --rollback if needed after reconnecting in G0 mode.')
    print('Application digest verification PASSED.',flush=True)
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    print(f'{"R02.7 rollback" if opts.rollback else "R03.0 Sync"} verified in flash. Reboot normally with G0 released. Physical boot and feature checks are still required.',flush=True)

if __name__=='__main__':
    try: main()
    except (Stop, OSError, KeyboardInterrupt) as e:
        print(f'\nSTOP: {e}',file=sys.stderr,flush=True); sys.exit(1)
PYCODE
