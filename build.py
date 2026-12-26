"""usage: build.py original.hex esr.bin out.hex
Replaces the factory 1-Wire station calibration (0x08011B2C..0x0801240B) with the ESR module.
Image end stays as in the stock file; the HEX uses 32-byte records (~135 KB), the layout known to be written by the DFU."""
import sys,hashlib
src=open(sys.argv[1],'rb').read(); code=open(sys.argv[2],'rb').read(); BASE,END=0x1B30,0x240C
assert hashlib.sha256(src).hexdigest()==open(__import__('os').path.join(sys.path[0],'original.sha256')).read().split()[0],'unexpected source HEX'
assert len(code)<=END-BASE
new={}
def bl(at,to):
    o=to-(at+4); s=o>>24&1; i1=o>>23&1; i2=o>>22&1
    h=0xF000|s<<10|(o>>12&0x3ff); l=0xD000|(1^i1^s)<<13|(1^i2^s)<<11|(o>>1&0x7ff)
    return h.to_bytes(2,'little')+l.to_bytes(2,'little')
def put(a,b):
    for i,x in enumerate(b): new[a+i]=x
old={0xD198:b'DT71 V1.15',0x5440:b'\x06\x28',0x5588:b'\xb8\xf8\x00\x00',0xD152:bl(0xD152,0x21BC)}
put(0x5440,b'\x08\x28')                    # Measure submodes: 6 -> 8
put(0x5588,bl(0x5588,BASE))                # ldrh.w r0,[r8] -> bl esr_hook
put(0xD152,b'\x00\xbf\x00\xbf')            # bl factory_calibration -> nop; nop (falls into the stock idle loop)
put(0xD198,b'DT71 ESR-4')                 # start-up banner, stock: 'DT71 V1.15'
put(BASE,code)
seen={}
for l in src.split():
    r=bytes.fromhex(l[1:].decode()); assert sum(r)&255==0
    if r[3]==0:
        for i in range(r[0]): seen[(r[1]<<8|r[2])+i]=r[4+i]
for a,b in old.items(): assert bytes(seen[a+i] for i in range(len(b)))==b,hex(a)
assert set(new)<=set(seen) and sorted(seen)==list(range(len(seen)))
img=bytes(new.get(a,seen[a]) for a in range(len(seen)))
def rec(a,t,d):
    b=bytes([len(d),a>>8,a&255,t])+d; return b':'+(b+bytes([-sum(b)&255])).hex().upper().encode()+b'\r\n'
res=rec(0,4,b'\x08\x01')+b''.join(rec(a,0,img[a:a+32]) for a in range(0,len(img),32))+rec(0,5,b'\x08\x01\xD6\xA9')+rec(0,1,b'')
open(sys.argv[3],'wb').write(res)
print('module',len(code),'| image end',hex(0x8010000+len(img)),'| HEX size',len(res),'| records',res.count(b':'))
