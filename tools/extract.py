import sys, zlib, hashlib
def jpegs(d):
    out=[]; i=0
    while True:
        s=d.find(b'\xff\xd8\xff',i)
        if s<0: break
        e=d.find(b'\xff\xd9',s)
        # extend to last EOI before next SOI
        nxt=d.find(b'\xff\xd8\xff',s+3)
        lim=len(d) if nxt<0 else nxt
        e=d.rfind(b'\xff\xd9',s,lim)
        if e>0: out.append(d[s:e+2])
        i=lim if nxt>0 else len(d)
    return out
src,tag,outdir=sys.argv[1],sys.argv[2],sys.argv[3]
d=open(src,'rb').read()
if tag.endswith('gz'):
    p=d.find(b'\x1f\x8b\x08'); d=zlib.decompressobj(31).decompress(d[p:]) if p>=0 else b''
    print('gzip at',p,'-> decompressed',len(d))
for n,j in enumerate(jpegs(d)):
    if len(j)<5000: continue
    fn=f'{outdir}/{tag}_{n}.jpg'; open(fn,'wb').write(j)
    print(fn,len(j),hashlib.md5(j).hexdigest())
