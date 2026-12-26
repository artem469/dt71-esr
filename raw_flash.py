"""sudo python3 raw_flash.py FILE.HEX - writes one HEX to the DT71 DFU disk without mounting it.
Touches only a NEW disk that is <2 MB, FAT12, contains CAL.INI and holds no earlier firmware file."""
import os, plistlib, struct, subprocess, sys, time
here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1]; name = os.path.splitext(os.path.basename(src))[0].upper()[:8].ljust(8).encode()
data = open(src, 'rb').read()
for l in data.split():
    assert l[:1] == b':' and sum(bytes.fromhex(l[1:].decode())) & 255 == 0, 'bad HEX'
def du(*a): return plistlib.loads(subprocess.run(['diskutil', *a], capture_output=True).stdout or plistlib.dumps({}))
def disks(): return set(du('list', '-plist').get('WholeDisks', []))
class Fat:
    def __init__(s, fd):
        s.fd = fd; b = os.pread(fd, 512, 0)
        s.bps, s.spc, s.res, s.nf, s.nroot, s.tot = struct.unpack_from('<HBHBHH', b, 11); s.spf = struct.unpack_from('<H', b, 22)[0]
        if not (b[510:512] == b'\x55\xaa' and s.bps == 512 and s.spc and s.nf in (1, 2) and s.nroot and s.tot and s.spf): raise ValueError('not a small FAT disk')
        s.root = s.res + s.nf * s.spf; s.rs = (s.nroot * 32 + 511) // 512; s.first = s.root + s.rs
        s.ncl = (s.tot - s.first) // s.spc
        if s.ncl >= 4085: raise ValueError('not FAT12')
        s.fat = bytearray(os.pread(fd, s.spf * 512, s.res * 512)); s.dir = bytearray(os.pread(fd, s.rs * 512, s.root * 512))
    def names(s): return [(i, bytes(s.dir[i:i+11])) for i in range(0, len(s.dir), 32) if s.dir[i] not in (0, 0xE5) and s.dir[i+11] & 0x0F != 0x0F]
    def get(s, c): o = c * 3 // 2; v = s.fat[o] | s.fat[o+1] << 8; return v >> 4 if c & 1 else v & 0xFFF
    def put(s, c, v):
        o = c * 3 // 2; w = s.fat[o] | s.fat[o+1] << 8; w = (w & 0xF | v << 4) if c & 1 else (w & 0xF000 | v); s.fat[o] = w & 255; s.fat[o+1] = w >> 8
def write(fd, sec, b):
    assert len(b) % 512 == 0
    for i in range(0, len(b), 512): assert os.pwrite(fd, b[i:i+512], sec * 512 + i) == 512
def flash(fd):
    f = Fat(fd); nm = [n for _, n in f.names()]
    if b'CAL     INI' not in nm: raise ValueError('no CAL.INI - not a DT71')
    if any(n[8:] in (b'HEX', b'RDY', b'ERR') for n in nm): raise SystemExit('A firmware file is already on the disk. Unplug the device completely and start again.')
    csz = f.spc * 512; need = (len(data) + csz - 1) // csz
    run = next((c for c in range(2, f.ncl + 2 - need + 1) if all(f.get(c + k) == 0 for k in range(need))), None)
    slot = next(i for i in range(0, len(f.dir), 32) if f.dir[i] in (0, 0xE5))
    if run is None: raise SystemExit('No space on the disk')
    lt = time.localtime(); d = (min(lt.tm_year, 2099) - 1980) << 9 | lt.tm_mon << 5 | lt.tm_mday; t = lt.tm_hour << 11 | lt.tm_min << 5 | lt.tm_sec // 2
    def entry(cl, size):
        f.dir[slot:slot+32] = name + b'HEX' + struct.pack('<BBBHHHHHHHI', 0x20, 0, 0, t, d, d, 0, t, d, cl, size)
        s = slot // 512; write(fd, f.root + s, bytes(f.dir[s*512:s*512+512]))
    for k in range(need): f.put(run + k, run + k + 1 if k < need - 1 else 0xFFF)
    for n in range(f.nf): write(fd, f.res + n * f.spf, bytes(f.fat))
    entry(run, len(data))                                  # start cluster and size are known before the data arrives
    write(fd, f.first + (run - 2) * f.spc, data.ljust(need * csz, b'\0')); return f
def answer(dev):
    """Bootloader renames the file; it may also drop off USB and come back, possibly as another disk."""
    res = None; gone = False; end = time.time() + 30
    while time.time() < end:
        time.sleep(1)
        for x in ([dev] if not gone else sorted(disks() - before)):
            try:
                fd = os.open('/dev/r' + x, os.O_RDONLY)
                try: r = [n[8:].decode() for _, n in Fat(fd).names() if n[:8] == name]
                finally: os.close(fd)
                res = r[0] if r else 'file is gone'
            except (OSError, ValueError):
                if not gone: print('Device is reconnecting...', flush=True)
                gone = True
        if res in ('RDY', 'ERR'): break
    return res or 'disk did not come back'
if __name__ == '__main__':
    before = disks()
    p = subprocess.Popen([os.path.join(here, 'nomount')], stdout=subprocess.PIPE, text=True); assert p.stdout.readline().strip() == 'ready'
    try:
        print('Ready. Now connect the controller in DFU mode (waiting 2 minutes)...', flush=True)
        dev = None; end = time.time() + 120; tried = set()
        while not dev and time.time() < end:
            for x in disks() - before - tried:
                i = du('info', '-plist', x)
                if not i: continue
                tried.add(x)
                if i.get('TotalSize', i.get('Size', 1 << 60)) < 2_000_000: dev = x; mounted = i.get('MountPoint')
            time.sleep(0.3)
        if not dev: sys.exit('The DFU disk did not appear, nothing was written.')
        if mounted: sys.exit('macOS mounted the disk first, nothing was written. Unplug the device and retry.')
        fd = os.open('/dev/r' + dev, os.O_RDWR)
        print('Found', dev, '- writing', len(data), 'bytes', flush=True); flash(fd)
        os.close(fd); print('Bootloader answer:', answer(dev), flush=True); time.sleep(5)
        if sys.stdin.isatty(): input('Unplug the controller, then press Enter. ')
    finally: p.kill()
