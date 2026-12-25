"""Build a synthetic one-pixel SHE with a known test password for interoperability checks."""
from pathlib import Path
import hashlib, lzma, struct

header=bytearray(320)
header[:16]=hashlib.md5(b"fixture-01").digest()
struct.pack_into("<6I",header,272,25,64,15,1,302,13)
body=header+bytearray(25*4+64*4+15*8+16+302*72+13*76)
body+=struct.pack("<IiiHH28x",40,1,1,1,24)+bytes([0,0,0,0])
data=lzma.compress(body,format=lzma.FORMAT_RAW,
                   filters=[dict(id=lzma.FILTER_LZMA1,lc=3,lp=0,pb=2,dict_size=1<<23)])
test=struct.pack("<6sIBI",b".SHE\x00\x03",len(body),93,1<<23)+data
Path("obj/known.she").write_bytes(test)
