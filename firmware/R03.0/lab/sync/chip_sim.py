"""A stand-in for the Cardputer on a serial port: its ESP32-S3 ROM loader, the esptool stub, 8 MB of flash that can
only be erased and written in the ways the real one can, the USB reset lines, and the Night Heron prompt when it runs.
test_flasher.py drives it from the Lab and, to keep it honest, from Espressif's own esptool."""
import hashlib
import struct
import zlib

FLASH = 8 << 20


def image(seed, size=300_000, chip=9):
    """A valid ESP32-S3 application image with random contents."""
    import random
    r = random.Random(seed)
    parts = [size // 3 // 4 * 4, size // 2 // 4 * 4, 4096]
    d = struct.pack('<BBBBIBBBBHBHHBBBBB', 0xE9, len(parts), 2, 0x3F, 0x40377000, 0xEE, 0, 0, 0, chip, 0, 0, 0xFFFF, 0, 0, 0, 0, 1)
    assert len(d) == 24
    check = 0xEF
    for i, n in enumerate(parts):
        # Half noise, half repeats, like real code: it must compress, but not to nothing.
        body = b''.join(r.randbytes(32) + bytes(32) for _ in range(n // 64 + 1))[:n]
        for b in body:
            check ^= b
        d += struct.pack('<II', 0x3C000020 + 0x10000 * i, n) + body
    d += bytes(15 - len(d) % 16) + bytes([check])
    return d + hashlib.sha256(d).digest()


class Chip:
    def __init__(self, flash, chip_id=9, held_g0=False, flags=0, crypt=0):
        assert len(flash) == FLASH
        self.flash = bytearray(flash)
        self.chip_id, self.flags, self.crypt = chip_id, flags, crypt
        self.held_g0 = held_g0          # G0 was down at power-on: a plain reset stays in the loader
        self.mode = 'rom' if held_g0 else 'app'
        self.stub = False
        self.buf = b''
        self.line = b''
        self.dtr = self.rts = self.download = False
        self.regs = {0x60004038: 0 if held_g0 else 8, 0x6000812C: 0}
        self.touched = []               # every flash range erased or written
        self.resets = 0
        self.job = None
        self.reading = None
        self.spoil_write = self.garble_read = 0   # how many times to fail
        self.unplug_after = None        # flash data blocks until the cable comes out
        self.battery = 4012
        self.log = []

    # ---- reset lines, as the USB serial/JTAG block treats them ----
    def signals(self, dtr=None, rts=None):
        old = self.dtr, self.rts
        self.dtr = self.dtr if dtr is None else dtr
        self.rts = self.rts if rts is None else rts
        if old == (self.dtr, self.rts):
            return
        if self.dtr and not self.rts:
            self.download = True
        if self.rts and not self.dtr:
            self.reset('rom' if self.download or self.held_g0 else 'app')
            self.download = False

    def reset(self, mode):
        self.mode, self.stub, self.buf, self.line, self.job, self.reading = mode, False, b'', b'', None, None
        self.resets += 1

    # ---- serial ----
    def feed(self, data):
        if self.mode == 'app':
            return self.prompt(data)
        out = b''
        self.buf += data
        while True:
            a = self.buf.find(b'\xc0')
            b = self.buf.find(b'\xc0', a + 1)
            if a < 0 or b < 0:
                return out
            packet, self.buf = self.buf[a + 1:b], self.buf[b + 1:]
            if packet:
                out += self.packet(packet.replace(b'\xdb\xdc', b'\xc0').replace(b'\xdb\xdd', b'\xdb'))

    @staticmethod
    def slip(d):
        return b'\xc0' + d.replace(b'\xdb', b'\xdb\xdd').replace(b'\xc0', b'\xdb\xdc') + b'\xc0'

    def reply(self, op, value=0, data=b'', error=0):
        status = bytes([1, error]) if error else b'\0\0'
        body = data + status + (b'' if self.stub else b'\0\0')
        return self.slip(struct.pack('<BBHI', 1, op, len(body), value) + body)

    def prompt(self, data):
        out = b''
        for c in data:
            if c == 10:
                cmd = self.line.decode(errors='replace').strip().replace('LOCAL ', '', 1)
                self.line = b''
                self.log.append(cmd)
                body = {'VERSION': 'Night Heron ADV R03.2-EDGE-WEXP / CLI4', 'LAB CONTRACT': 'CONTRACT=none',
                        'POWER': f'BATTERY_PCT=80 (estimate)\nADC estimate: {self.battery} mV; USB/switch affects reading'}.get(cmd, 'PONG')
                out += body.replace('\n', '\r\n').encode() + b'\r\nNH> '
            else:
                self.line += bytes([c])
        return out

    def region(self, offset, size):
        self.touched.append((offset, size))
        assert offset % 4096 == 0
        end = offset + (size + 4095) // 4096 * 4096
        self.flash[offset:end] = b'\xff' * (end - offset)

    def program(self, offset, data):
        old = self.flash[offset:offset + len(data)]
        assert old == b'\xff' * len(data), 'written without erasing'
        if self.spoil_write:
            self.spoil_write -= 1
            data = bytes([data[0] ^ 0x10]) + data[1:]
        self.flash[offset:offset + len(data)] = data

    def packet(self, p):
        if self.reading:                # the host counts bytes back while it reads flash
            return self.send_flash(struct.unpack('<I', p[:4])[0])
        _, op, n, check = struct.unpack('<BBHI', p[:8])
        d = p[8:8 + n]
        word = lambda i: struct.unpack_from('<I', d, i * 4)[0]
        if op == 0x08:
            return self.reply(op, 0 if self.stub else 0x20120707) * 8
        if op == 0x0A:
            # SPI registers: any command is done at once, and the flash chip says it holds 8 MB
            return self.reply(op, {0x60002000: 0, 0x60002058: 0x001740C8}.get(word(0), self.regs.get(word(0), 0)))
        if op == 0x09:
            for i in range(0, len(d) // 16 * 4, 4):
                addr, value, mask = word(i), word(i + 1), word(i + 2)
                self.regs[addr] = self.regs.get(addr, 0) & ~mask | value & mask
                if addr == 0x60008098 and value >> 31 and self.regs.get(0x600080B0) == 0x50D83AA1 and not self.regs[0x6000812C] & 1:
                    self.held_g0 = False
                    self.reset('app')
                    return b''
            return self.reply(op)
        if op == 0x14:
            return self.reply(op, 0, struct.pack('<IB7xII', self.flags, self.crypt, self.chip_id, 0))
        if op in (0x05, 0x0B, 0x0D, 0x0F):
            return self.reply(op)
        if op == 0x07:
            return self.reply(op) if self.sum(d[16:]) == check else self.reply(op, error=7)
        if op == 0x06:
            out = self.reply(op)
            self.stub = True
            return out + self.slip(b'OHAI')
        if op in (0x02, 0x10):          # begin: size, blocks, block size, offset
            self.region(word(3), word(0))
            self.job = {'at': word(3), 'end': word(3) + word(0), 'inflate': zlib.decompressobj() if op == 0x10 else None, 'seq': 0}
            return self.reply(op)
        if op in (0x03, 0x11):
            if self.unplug_after is not None:
                self.unplug_after -= 1
                if self.unplug_after < 0:
                    raise ConnectionError('unplugged')
            body = d[16:]
            if self.sum(body) != check or word(1) != self.job['seq']:
                return self.reply(op, error=7)
            self.job['seq'] += 1
            data = self.job['inflate'].decompress(body) if self.job['inflate'] else body
            data = data[:self.job['end'] - self.job['at']]
            self.program(self.job['at'], data)
            self.job['at'] += len(data)
            return self.reply(op)
        if op in (0x04, 0x12):
            return self.reply(op)
        if op == 0x13:
            m = hashlib.md5(self.flash[word(0):word(0) + word(1)])
            return self.reply(op, 0, m.digest() if self.stub else m.hexdigest().encode())
        if op == 0xD2 and self.stub:
            self.reading = {'at': word(0), 'size': word(1), 'block': word(2), 'window': word(3), 'sent': 0}
            return self.reply(op) + self.send_flash(0)
        if op in (0xD0, 0xD1):
            self.touched.append((0, FLASH) if op == 0xD0 else (word(0), word(1)))
        return self.reply(op, error=5)

    def send_flash(self, acked):
        r, out = self.reading, b''
        if acked >= r['size']:
            self.reading = None
            return self.slip(hashlib.md5(self.flash[r['at']:r['at'] + r['size']]).digest())
        while r['sent'] < r['size'] and r['sent'] - acked < r['window'] * r['block'] and len(out) < 60_000:
            n = min(r['block'], r['size'] - r['sent'])
            data = bytearray(self.flash[r['at'] + r['sent']:r['at'] + r['sent'] + n])
            if self.garble_read and n == r['block']:
                self.garble_read -= 1
                data[7] ^= 1
            out += self.slip(bytes(data))
            r['sent'] += n
        return out

    @staticmethod
    def sum(d):
        c = 0xEF
        for b in d:
            c ^= b
        return c
