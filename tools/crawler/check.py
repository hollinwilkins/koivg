# The crawler example's shots against UI.png: the bottom bar's parts no
# element covers (its slots row, the portrait, the arrow pad at rest) its
# art's pixels, each a scale-by-scale block (scale: the shot's width / 320).
#   check.py UI.png shot.png...
import sys,zlib,struct
def load(path):
    d=open(path,'rb').read(); i=8; idat=b''
    while i<len(d):
        n,=struct.unpack('>I',d[i:i+4]); t=d[i+4:i+8]; c=d[i+8:i+8+n]
        if t==b'IHDR': w,h,bd,ct=struct.unpack('>IIBB',c[:10])
        if t==b'IDAT': idat+=c
        i+=12+n
    bpp={6:4,2:3}[ct]; raw=zlib.decompress(idat); st=w*bpp; out=bytearray(h*st); prev=bytearray(st)
    for y in range(h):
        f=raw[y*(st+1)]; line=bytearray(raw[y*(st+1)+1:(y+1)*(st+1)])
        for x in range(st):
            a=line[x-bpp] if x>=bpp else 0; b=prev[x]; c=prev[x-bpp] if x>=bpp else 0
            if f==1: line[x]=(line[x]+a)&255
            elif f==2: line[x]=(line[x]+b)&255
            elif f==3: line[x]=(line[x]+(a+b)//2)&255
            elif f==4:
                p=a+b-c; pa=abs(p-a); pb=abs(p-b); pc=abs(p-c)
                line[x]=(line[x]+(a if pa<=pb and pa<=pc else b if pb<=pc else c))&255
        out[y*st:(y+1)*st]=line; prev=line
    return w,h,bpp,out
uw,uh,ubpp,ui=load(sys.argv[1])
assert (uw,ubpp)==(1024,4)
bad=0
for path in sys.argv[2:]:
    w,h,bpp,px=load(path)
    s=w//320
    # the panel's parts no element covers: the slots row, the portrait, the arrow pad
    regions=[(185,133,317,152),(186,165,215,199),(251,158,317,198)]
    off=0; total=0; worst=0
    for (x0,y0,x1,y1) in regions:
        for by in range(y0,y1):
            for bx in range(x0,x1):
                ai=((by-128+288)*1024+bx)*4
                for j in range(s):
                    for i in range(s):
                        pi=((by*s+j)*w+(bx*s+i))*bpp
                        d=max(abs(px[pi+c]-ui[ai+c]) for c in range(3))
                        worst=max(worst,d); total+=1
                        if d>2: off+=1
    print(path.split('/')[-1], 'scale', s, 'pixels', total, 'off', off, 'worst', worst)
    bad+=off
sys.exit(1 if bad else 0)
