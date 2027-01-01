"""Reorder pre-profiled pages, keep other pages zlib-compressed. Input is a raw checkpoint."""
import sys,struct,zlib
from pathlib import Path
from pack import BS, META, RAM
def code(raw):
    w=memoryview(raw).cast('I')
    tab=[0]*2048
    i=0
    out=bytearray()
    while i<len(w):
        pos=len(out)
        mask=0
        out+=bytes(4)
        for j in range(32):
            if i>=len(w):break
            if len(out)+4>=BS:return raw
            h=(w[i]*2654435761 & 0xffffffff)>>21
            a=tab[h]
            tab[h]=i
            if i>a and i+1<len(w) and w[a]==w[i] and w[a+1]==w[i+1]:
                n=2
                while n<33 and i+n<len(w) and w[a+n]==w[i+n]:n+=1
                out+=struct.pack('<H',((n-2)<<11)|(i-a))
                mask|=1<<j
                i+=n
            else:
                out+=raw[4*i:4*i+4]
                i+=1
        struct.pack_into('<I',out,pos,mask)
    return out
def build(src,dst,order):
    snap=src.read_bytes()
    assert len(snap)==RAM+META and sys.byteorder=='little'
    ram=snap[META:]
    index=bytearray(RAM//BS*8)
    chunks=[bytearray()]
    hot=dict.fromkeys(map(int,order.read_text().split()))
    for i in dict.fromkeys([*hot,*range(RAM//BS)]):
        assert 0<=i<RAM//BS
        raw=ram[i*BS:(i+1)*BS]
        if raw.count(0)==BS:continue
        if i in hot:
            p=struct.pack('<I',zlib.adler32(raw))+code(raw)
            tag=1<<31
        else:
            p=zlib.compress(raw,6)
            tag=0
        if len(chunks[-1])+len(p)>4*1024*1024:chunks.append(bytearray())
        addr=((len(chunks)-1)<<24)|len(chunks[-1])
        struct.pack_into('<II',index,i*8,addr,len(p)|tag)
        chunks[-1]+=p
    assert len(chunks)<=9
    dst.mkdir(exist_ok=True,parents=True)
    body=snap[:META]+index
    header=struct.pack('<8sIIII',b'CXCEv1\0\0',1,len(chunks),len(body),zlib.crc32(body))
    (dst/'State.tns').write_bytes(header+body)
    for i,c in enumerate(chunks):(dst/f'Data{i}.tns').write_bytes(c)
    print(len(hot),'hot pages',len(chunks),'parts',sum(map(len,chunks))+len(body)+24,'bytes')
if __name__=='__main__':build(*map(Path,sys.argv[1:4]))
