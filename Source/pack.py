"""Convert the specified CE BIN or CXCE raw checkpoint into independently compressed blocks."""
from pathlib import Path
import sys, hashlib, struct, zlib
RAM = 64 * 1024 * 1024
META = 64*4 + 32*256*4
BS = 8192
HASH = 'f45818280324ca10a58e22dff1e6098dcd9cea4d20d639ac3e75235c8c3be263'

def decode(src):
    data = src.read_bytes()
    if hashlib.sha256(data).hexdigest()!=HASH or data[:7]!=b'B000FF\n':
        raise ValueError("This board definition is specific to CE60_ARM_CHS.bin from wince6.0moniqi60.rar")
    start, length=struct.unpack_from('<II',data,7)
    ram=bytearray(RAM)
    pos=15
    count=0
    while pos+12<=len(data):
        a,n,c=struct.unpack_from('<III',data,pos)
        pos+=12
        if not a:
            if n!=0x80075b60 or pos!=len(data): raise ValueError('Unexpected entry or trailing data')
            print('Entry %08x, %d records'%(n,count))
            break
        if a<start or a+n>start+length or pos+n>len(data): raise ValueError("Record out of range")
        b=data[pos:pos+n]
        if sum(b)&0xffffffff!=c:
            print('Original BIN checksum mismatch at %08x. Bytes preserved.'%a)
        ram[a-0x80000000:a-0x80000000+n]=b
        pos+=n
        count+=1
    else:
        raise ValueError('No entry')
    struct.pack_into('<IHHH',ram,0x20044,0xde12de34,320,240,16)
    return ram

def pack(ram,meta,target,restore):
    target.mkdir(parents=True,exist_ok=True)
    if len(meta)!=META or len(ram)!=RAM: raise ValueError('Bad checkpoint size')
    # Each page address is a file number and a 24-bit offset. No page crosses files.
    chunks=[bytearray()]
    index=bytearray()
    for off in range(0,RAM,BS):
        raw=ram[off:off+BS]
        payload=zlib.compress(raw,6) if raw.count(0)!=BS else b''
        if len(chunks[-1])+len(payload)>4*1024*1024: chunks.append(bytearray())
        address=((len(chunks)-1)<<24)|len(chunks[-1])
        index+=struct.pack('<II',address,len(payload))
        chunks[-1]+=payload
    if len(chunks)>9: raise ValueError("Image too large")
    body=meta+index
    header=struct.pack('<8sIIII',b'CXCEv1\0\0',restore,len(chunks),len(body),zlib.crc32(body))
    (target/'State.tns').write_bytes(header+body)
    for i,c in enumerate(chunks):
        (target/('Data%d.tns'%i)).write_bytes(c)
    print(target, len(chunks), 'parts,',sum(map(len,chunks))+len(header)+len(body),'bytes')

if __name__=='__main__':
    if len(sys.argv)!=4 or sys.argv[1] not in ['raw','cold','resume']:
        raise SystemExit('pack.py raw BIN RAM | cold BIN DIR | resume SNAPSHOT DIR')
    mode=sys.argv[1]
    src,dest=map(Path,sys.argv[2:])
    if mode=='resume':
        state=src.read_bytes()
        pack(state[META:],state[:META],dest,1)
    elif mode=='cold':
        pack(decode(src),bytes(META),dest,0)
    else:
        dest.write_bytes(decode(src))
