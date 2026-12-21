#!/bin/bash
set -euo pipefail
umask 077
export NH_STABILITY_ROOT="$(cd "$(dirname "$0")" && pwd)"
PY="$HOME/.venvs/bitpirate/bin/python"
if [[ ! -x "$PY" ]]; then PY=$(command -v python3); fi
exec "$PY" - "$@" <<'PYCODE'
import argparse, functools, glob, hashlib, operator, os, pathlib, shutil, stat, subprocess, sys, tempfile, re, struct
from datetime import datetime

MAC = '9c:cc:01:e2:95:dc'
BOOT = '11e0d446204ff66d7fa903f50b3db73d07ac4b504832e2a7435f2d55b6d3d588'
PART = '1b3c270cd085273aa710c0542405906d2908eebee331cb012a1ddf2dc79fac71'
OLD = '6e3d0bad3406681e02782c3c5679266143bbff3ec4375a76be2e2f2996bab9a3'
BASE = 0x10000
LIMIT = 0x400000
S3_CHIP_ID = 9
PUNCTUATION_FIX = 'b1a02fc'
HOME = pathlib.Path.home()
ROOT = HOME / 'NightHeron-Recovery'
BACKUPS = ROOT / 'installed-backups'
LOG = ROOT / 'install-log.txt'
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

def app_image(data):
    """Validate the ESP32-S3 application image at the start of data; return (length, description).
    Follows the esptool image layout: 24-byte header, segments, checksum byte (XOR of segment data
    with 0xEF) at the end of a 16-byte block, then the SHA-256 of all of that when hash_appended=1."""
    if len(data) < 24 or data[0] != 0xE9: raise Stop('No application image (magic 0xE9) at 0x10000.')
    count = data[1]
    if not 1 <= count <= 16: raise Stop(f'Implausible segment count {count}.')
    chip = struct.unpack_from('<H', data, 12)[0]
    if chip != S3_CHIP_ID: raise Stop(f'Image chip id {chip} is not ESP32-S3.')
    hashed = data[23] == 1
    off, check, first = 24, 0xEF, b''
    for i in range(count):
        if off + 8 > len(data): raise Stop('Segment header lies outside the factory partition.')
        _, size = struct.unpack_from('<II', data, off)
        if off + 8 + size > len(data): raise Stop('Segment lies outside the factory partition.')
        seg = data[off+8:off+8+size]
        if i == 0: first = seg
        check = functools.reduce(operator.xor, seg, check)
        off += 8 + size
    pos = off + (15 - off % 16)
    if pos >= len(data): raise Stop('Image checksum lies outside the factory partition.')
    if data[pos] != check: raise Stop('Image checksum does not match its segments.')
    length = pos + 1
    if hashed:
        if length + 32 > len(data) or hashlib.sha256(data[:length]).digest() != data[length:length+32]:
            raise Stop('Image SHA-256 does not match its contents.')
        length += 32
    if length > LIMIT: raise Stop('Image is larger than the factory partition.')
    # The app descriptor's name/version/date belong to the prebuilt Arduino framework, not to this
    # build, so only the per-build ELF SHA-256 that esptool writes into it is reported.
    desc = {}
    if first[:4] == b'\x32\x54\xcd\xab' and len(first) >= 176:
        desc = {'elf-sha256': first[144:176].hex()}
    return length, desc

def git(*args):
    p = subprocess.run(['git', '-C', str(SOURCE), *args], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    return p.returncode, p.stdout

def release_roots():
    roots = [SOURCE]
    skip = {'Library', 'Documents', 'Desktop', 'Pictures', 'Movies', 'Music', 'Applications'}
    for parent in (HOME, HOME/'Downloads'):
        try:
            for child in parent.iterdir():
                if child.name.startswith('.') or child.name in skip: continue
                r = child/'firmware'/'R03.0'
                if r.is_dir() and r.resolve() not in [x.resolve() for x in roots]: roots.append(r)
        except OSError:
            continue
    return roots

def identify(digest):
    """Name the local build archive the installed app came from, and whether its source had the
    terminal punctuation fix, using that archive's SOURCE-SHA256SUMS and this checkout's history."""
    lines = []
    for root in release_roots():
        for sums in sorted(root.glob('releases/*/SHA256SUMS')):
            try:
                rows = [l.split() for l in sums.read_text(errors='replace').splitlines()]
            except OSError:
                continue
            if not any(len(r) == 2 and r[0].lower() == digest for r in rows): continue
            rel = sums.parent
            lines.append(f'matches build archive: {rel}')
            info = rel/'BUILD-INFO.txt'
            if info.exists(): lines += ['  ' + l for l in info.read_text(errors='replace').splitlines() if l.startswith(('commit:', 'built:'))]
            main = None
            try:
                for l in (rel/'SOURCE-SHA256SUMS').read_text(errors='replace').splitlines():
                    if l.endswith('  src/main.cpp'): main = l.split()[0]
            except OSError:
                pass
            if not main: lines.append('  src/main.cpp digest: not recorded'); continue
            lines.append(f'  src/main.cpp sha256: {main}')
            rc, out = git('rev-list', 'HEAD', '--', 'src/main.cpp')
            commit = None
            if rc == 0:
                for c in out.decode().split():
                    rc2, blob = git('show', f'{c}:./src/main.cpp')
                    if rc2 == 0 and sha(blob) == main: commit = c; break
            if not commit:
                lines.append('  source commit: not found in this checkout\'s history'); continue
            rc3, _ = git('merge-base', '--is-ancestor', PUNCTUATION_FIX, commit)
            lines.append(f'  src/main.cpp matches commit {commit[:7]}')
            lines.append(f'  terminal punctuation fix ({PUNCTUATION_FIX}): {"INCLUDED" if rc3 == 0 else "NOT INCLUDED" if rc3 == 1 else "unknown (commit not in this history)"}')
    return lines or ['no local build archive has this exact application (built elsewhere or archive deleted)']

def log(text):
    ROOT.mkdir(mode=0o700, parents=True, exist_ok=True)
    with open(LOG, 'a') as f: f.write(f'{datetime.now():%Y-%m-%d %H:%M:%S} {text}\n')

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
    def run(self, *args, required=True, stub=False):
        if not pathlib.Path(self.port).exists() or not stat.S_ISCHR(os.stat(self.port).st_mode):
            raise Stop('USB serial port disappeared. No automatic reset or retry.')
        loader = [] if stub else ['--no-stub']
        rc, out = output([self.executable, '--chip','esp32s3','--port',self.port,'--baud','115200','--before','no-reset','--after','no-reset', *loader, *args])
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

def load_backup(path):
    path = pathlib.Path(path).expanduser()
    if path.is_dir(): path = path/'installed-app.bin' if (path/'installed-app.bin').exists() else path/APP_NAME
    data = path.read_bytes()
    sums = path.parent/'SHA256SUMS'
    rows = [l.split() for l in sums.read_text().splitlines()] if sums.exists() else []
    if not any(len(r) == 2 and r[1] == path.name and r[0].lower() == sha(data) for r in rows):
        raise Stop(f'{path} does not match its SHA256SUMS. No writes.')
    length, _ = app_image(data)
    if length != len(data): raise Stop(f'{path} is not exactly one application image. No writes.')
    return path, data

def matching_backup(d):
    """Newest saved copy whose bytes the device itself confirms are what is installed now: a backup
    made with --backup, or a local build archive (an app this script installed is byte-identical
    to its archive, so that archive already is an exact backup)."""
    candidates = sorted(BACKUPS.glob('*/installed-app.bin'), reverse=True)[:5]
    candidates += sorted((SOURCE/'releases').glob(f'*/{APP_NAME}'), reverse=True)[:5]
    for path in candidates:
        try:
            path, _ = load_backup(path)
        except (OSError, Stop) as e:
            print(f'Skipping {path}: {e}', flush=True); continue
        print(f'Checking saved copy {path.parent.name} against the device (a mismatch here only means it is not the installed one):', flush=True)
        if d.verify(path): return path
    return None

def connect(opts):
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
    return d

def release():
    release_path=(SOURCE/'latest-release.txt').read_text().strip()
    if not re.fullmatch(r'releases/[0-9]{8}-[0-9]{6}',release_path): raise Stop('Invalid release path; run build-only.sh first.')
    return release_path, SOURCE/release_path

def backup(opts):
    """Read-only: save the application installed now. The ESP32-S3 ROM loader cannot read flash,
    so this one read uses esptool's RAM stub; nothing is written to flash. The stub stays running,
    so the board must re-enter G0 ROM mode before any install, which then re-checks this backup
    against the device through the ROM loader before writing anything."""
    d=connect(opts)
    try:
        _, RELEASE = release()
        checked(RELEASE/'bootloader.bin',BOOT,19984); checked(RELEASE/'partitions.bin',PART,3072)
        d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    except (OSError, Stop) as e:
        print(f'Bootloader/partition check skipped ({e}). Read-only step; the install step still checks them.',flush=True)
    folder=BACKUPS/datetime.now().strftime('%Y%m%d-%H%M%S')
    folder.mkdir(mode=0o700,parents=True)
    raw=folder/'factory-partition.read'
    print('Reading the installed application (read-only, esptool RAM stub). Do not unplug USB.',flush=True)
    d.run('read-flash',hex(BASE),hex(LIMIT),raw,stub=True)
    data=raw.read_bytes()
    if len(data)!=LIMIT: raise Stop(f'Read returned {len(data)} bytes, expected {LIMIT}. Backup incomplete; {folder} kept for inspection.')
    length,desc=app_image(data)
    app=data[:length]; digest=sha(app)
    (folder/'installed-app.bin').write_bytes(app)
    (folder/'SHA256SUMS').write_text(f'{digest}  installed-app.bin\n')
    raw.unlink()
    found=identify(digest)
    info=[f'saved: {datetime.now():%Y-%m-%d %H:%M:%S}', f'device MAC: {MAC}', f'address: {hex(BASE)}', f'length: {length} bytes',
          f'sha256: {digest}', 'image checksum and appended SHA-256: valid']
    info+=[f'{k}: {v}' for k,v in desc.items()]+found
    (folder/'INFO.txt').write_text('\n'.join(info)+'\n')
    log(f'BACKUP {digest} {length} -> {folder}')
    print('\n'.join(['', 'Installed application saved:', f'  {folder}/installed-app.bin', *('  '+l for l in info)]),flush=True)
    print('\nThe board is still running the esptool stub. Unplug USB, hold G0, plug back in, release G0, then install.',flush=True)
    print(f'To put this exact application back later: bash update-app.sh --restore {folder}',flush=True)

def main():
    parser=argparse.ArgumentParser(description='Night Heron R03.0 application installer, installed-app backup/restore, known-good R02.7 rollback')
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--backup', action='store_true', help='read-only: save the application installed now to ~/NightHeron-Recovery/installed-backups')
    mode.add_argument('--restore', metavar='BACKUP', help='put back a saved backup (folder or installed-app.bin)')
    mode.add_argument('--rollback', action='store_true', help='restore known-good R02.7 application, not necessarily the exact previous app')
    parser.add_argument('--no-backup', action='store_true', help='install without a verified backup of the installed app (only if it cannot be read)')
    parser.add_argument('--port', help='select a specific USB serial device')
    opts=parser.parse_args()
    ROOT.mkdir(mode=0o700,parents=True,exist_ok=True)
    if opts.backup: return backup(opts)
    release_path,RELEASE=release()
    boot=checked(RELEASE/'bootloader.bin',BOOT,19984)
    part=checked(RELEASE/'partitions.bin',PART,3072)
    commit='not recorded (built before BUILD-INFO.txt existed)'
    if (RELEASE/'BUILD-INFO.txt').exists():
        for l in (RELEASE/'BUILD-INFO.txt').read_text().splitlines():
            if l.startswith('commit:'): commit=l.split(':',1)[1].strip()
    if opts.restore:
        source,data=load_backup(opts.restore)
        target_digest=sha(data); label=f'backup {source.parent.name}'; word='RESTORE'; old=None
        print(f'Backup SHA-256 and image checks: PASS\nRestore source: {source}',flush=True)
    else:
        entries=[line.split() for line in (RELEASE/'SHA256SUMS').read_text().splitlines()]
        matches=[row[0].lower() for row in entries if len(row)==2 and row[1]==APP_NAME and re.fullmatch(r'[a-fA-F0-9]{64}',row[0])]
        if len(matches)!=1: raise Stop('Missing or ambiguous application manifest entry.')
        NEW=matches[0]
        new=(RELEASE/APP_NAME).read_bytes()
        if not 0<len(new)<=3670016 or sha(new)!=NEW: raise Stop('New application size or checksum invalid.')
        previous,old=locate_rollback()
        print(f'R03.0 and known-good R02.7 rollback SHA-256 checks: PASS\nRollback source: {previous}',flush=True)
        data=old if opts.rollback else new
        target_digest=OLD if opts.rollback else NEW
        label='R02.7 rollback' if opts.rollback else f'R03.0 Sync {release_path} (commit {commit})'
        word='ROLLBACK' if opts.rollback else 'GO'
    d=connect(opts)
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    workspace=pathlib.Path(tempfile.mkdtemp(prefix='R029-install-',dir=ROOT))
    if old is not None: (workspace/'rollback-R027.bin').write_bytes(old)
    (workspace/'target.bin').write_bytes(data)
    target=workspace/'target.bin'
    if len(data)>LIMIT or BASE+((len(data)+4095)//4096)*4096>0x410000: raise Stop('Application does not fit factory partition.')
    sums=f'{target_digest}  target.bin\n' if old is None else f'{OLD}  rollback-R027.bin\n{target_digest}  target.bin\n'
    (workspace/'SHA256SUMS').write_text(sums)
    if d.verify(target):
        log(f'ALREADY-INSTALLED {target_digest} {label}')
        print(f'The device already holds exactly this application ({target_digest}). Nothing written.',flush=True)
        return
    saved=None
    if not (opts.rollback or opts.restore or opts.no_backup):
        saved=matching_backup(d)
        if not saved: raise Stop('No saved backup matches the application now on this device. Run: bash update-app.sh --backup, then unplug, hold G0, replug, and run this again. No writes.')
        print(f'Installed application is backed up and the device confirms the backup: {saved}',flush=True)
    print(f'\nTarget: {label}\n  application SHA-256: {target_digest} ({len(data)} bytes)')
    if saved: print(f'  exact copy of what is installed now: {saved}\n  to put it back: bash update-app.sh --restore {saved.parent}')
    elif opts.no_backup: print('  NO backup of the installed application (--no-backup).')
    if old is not None:
        print(f'Local R02.7 rollback copy: {workspace}/rollback-R027.bin')
        print('R02.7 rollback is the older known-good build; the backup above is the exact installed application.')
    print('All existing recovery dumps are preserved. Their exact contents are not assumed valid.')
    print('Only 0x10000 factory application is targeted. No full erase, partition or NVS writes. C5 is untouched.')
    print('A different application may need settings reconfigured if it changed the NVS schema.')
    with open('/dev/tty','w') as tty:
        tty.write(f'Type {word} to install {label}: '); tty.flush()
    with open('/dev/tty','r') as tty:
        answer=tty.readline().strip()
    if answer!=word: raise Stop('Cancelled; no writes.')
    if old is not None: checked(workspace/'rollback-R027.bin',OLD,1753152)
    checked(target,target_digest,len(data))
    d.identity()
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    print('Writing application only. Do not unplug USB.',flush=True)
    rc,_=d.run('write-flash','--no-compress','--flash-mode','keep','--flash-freq','keep','--flash-size','8MB',hex(BASE),target,required=False)
    if rc: print(f'Write command returned {rc}; checking actual flash contents without retrying the write.',flush=True)
    if not d.verify(target):
        print('Whole-image verification failed; checking every application byte through smaller digest regions.',flush=True)
        if not verify_chunks(d,target,data,workspace):
            log(f'VERIFY-FAILED {target_digest} {label}')
            raise Stop('Application verification failed. Do not boot as a verified installation. Preserve logs and use --restore or --rollback after reconnecting in G0 mode.')
    print('Application digest verification PASSED.',flush=True)
    d.layout(RELEASE/'bootloader.bin',RELEASE/'partitions.bin')
    log(f'INSTALLED {target_digest} {label} backup={saved or "-"}')
    print(f'{label} verified in flash. Reboot normally with G0 released. Physical boot and feature checks are still required.',flush=True)

if __name__=='__main__':
    try: main()
    except (Stop, OSError, KeyboardInterrupt) as e:
        print(f'\nSTOP: {e}',file=sys.stderr,flush=True); sys.exit(1)
PYCODE
