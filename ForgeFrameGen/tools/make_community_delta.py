import hashlib, gzip, struct, pathlib, sys

def delta(old, new, dest):
    base=old.read_bytes(); target=new.read_bytes(); block=32
    lookup={base[i:i+block]:i for i in range(0,len(base)-block+1,block)}
    out=bytearray(hashlib.sha256(base).digest()+hashlib.sha256(target).digest()); literal=bytearray()
    def flush():
        if literal:
            out.extend(b'\x02'+struct.pack('<i',len(literal))+literal); literal.clear()
    i=0
    while i<len(target):
        off=lookup.get(target[i:i+block]); n=0
        if off is not None:
            n=block
            while i+n<len(target) and off+n<len(base) and target[i+n]==base[off+n]: n+=1
        if n>=block:
            flush(); out.extend(b'\x01'+struct.pack('<ii',n,off)); i+=n
        else: literal.append(target[i]); i+=1
    flush(); out.append(0); dest.write_bytes(gzip.compress(out)); print(dest.name,len(target),dest.stat().st_size)

original=pathlib.Path(sys.argv[1]); built=pathlib.Path(sys.argv[2]); dest=pathlib.Path(sys.argv[3]); dest.mkdir(parents=True,exist_ok=True)
delta(original/'ForgeFrameGen.dll',built/'ForgeFrameGen.Community.Runtime.dll',dest/'managed.delta.gz')
delta(original/'ForgeFrameGen.Native.dll',built/'ForgeFrameGen.Native.dll',dest/'native.delta.gz')
