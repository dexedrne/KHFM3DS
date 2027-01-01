# key.py ELF OUT: the key of KH2's own minimap, from the program on the owner's KH2 Final Mix disc (SLPM_666.75): the TIM2 of 64 x 16 at 0x34AC00, of which
# dk::Radar (0x15bc80) shows 8,0 to 24,16, blade up, turned about its middle.  For 3ds/kh1/kh2key.bin on the owner's own card; the picture is Disney's and Square
# Enix's: never part of a build, never shared.  "K2KY", width, height, the middle, then rows of RGBA (alpha 0 to 255)
import struct,sys
b=open(sys.argv[1],'rb').read(); phoff,=struct.unpack_from('<I',b,28); phn,=struct.unpack_from('<H',b,44); at=None
for i in range(phn):
    t,off,va,_,fs=struct.unpack_from('<5I',b,phoff+32*i)
    if t==1 and va<=0x34ac00<va+fs: at=off+0x34ac00-va
assert at is not None and b[at:at+4]==b'TIM2','not the program this was made for'
d=b[at+16:]; hs,=struct.unpack_from('<H',d,12); im,=struct.unpack_from('<I',d,8); w,h=struct.unpack_from('<2H',d,20); assert (w,h)==(64,16)
px=d[hs:hs+im]; pal=[d[hs+im+4*i:hs+im+4*i+4] for i in range(16)]; o=b''
for y in range(16):
    for x in range(8,24):
        c=pal[px[(y*w+x)//2]>>(4*(x&1))&15]; o+=c[:3]+bytes([min(255,c[3]*2)])
open(sys.argv[2],'wb').write(b'K2KY'+struct.pack('<4h',16,16,8,8)+o)
