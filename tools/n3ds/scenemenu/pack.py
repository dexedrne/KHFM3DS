# pack.py MENU.rgba OUT.h: menu.swift's sheet (256 x 128, premultiplied) in the chip's own order (8 x 8 tiles, A B G R), LZ-packed as host/n3ds/title.c unpacks
import re,sys
t=open(sys.argv[0].replace("scenemenu/pack.py","title/pack.py")).read(); exec(t[t.index("def lz(b):"):t.index("im=[png(f)")])
s=open(sys.argv[1],"rb").read(); W,H=256,128; assert len(s)==W*H*4
o=bytearray(W*H*4)
for y in range(H):
    for x in range(W):
        m=sum(((x>>k&1)<<2*k)|((y>>k&1)<<2*k+1) for k in range(3)); i=((y>>3)*(W>>3)+(x>>3))*64+m; r,g,b,a=s[(y*W+x)*4:(y*W+x)*4+4]; o[i*4:i*4+4]=bytes((a,b,g,r))
z=lz(bytes(o)); open(sys.argv[2],"w").write("/* tools/n3ds/scenemenu: drawn by hand for this port, in Kingdom Hearts II's manner */\nstatic const unsigned char sm_pic[%d] = {%s};\n"%(len(z),",".join(map(str,z)))); print(len(z),"bytes")
