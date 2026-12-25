"""Compare exported names/ordinals and raw 24-bit RGB results from isolated test hosts."""
from pathlib import Path
import json, struct, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
samples=Path(sys.argv[1]).resolve()
dll=ROOT/"bin/x64/Release/SkinH_VC.dll"
probe=ROOT/"obj/probe-x64.exe"
x86=ROOT/"bin/Win32/Release/SkinH_VC.dll"
reference=samples/"SkinH_VC.dll"

def exports(path):
    data=path.read_bytes()
    def unpack(fmt,at):return struct.unpack_from('<'+fmt,data,at)
    pe,=unpack('I',60)
    count,=unpack('H',pe+6)
    optional,=unpack('H',pe+20)
    def offset(rva):
        for i in range(count):
            _,va,n,raw=unpack('4I',pe+24+optional+40*i+8)
            if va<=rva<va+n:return rva-va+raw
        raise ValueError('RVA')
    directory=112 if unpack("H",pe+24)[0]==0x20b else 96
    start=offset(unpack('I',pe+24+directory)[0])
    first,n,num,functions,names,ordinals=unpack('6I',start+16)
    out={}
    for i in range(num):
        sym=data[offset(unpack('I',offset(names)+4*i)[0]):].split(b'\0',1)[0].decode()
        index=unpack('H',offset(ordinals)+2*i)[0]
        out[sym]=first+index
    return out

actual=exports(dll)
expected=exports(reference)
extensions={"SkinH_SetTitleFontW":44, "SkinH_SetSmoothGradient":45, "SkinH_SetDoubleBuffer":46}
assert len(expected)==43 and actual==exports(x86)=={**expected, **extensions}
report={'matched_exports':len(expected),'extensions':extensions,'platforms':['x64','Win32'],'samples':{}}
for j,file in enumerate(sorted(samples.glob("*.she"))):
    folder=samples/"SkinH-Research/out"/file.stem
    if not (folder/'skin.json').is_file():continue
    slices=json.loads((folder/'skin.json').read_bytes())['slices']
    if len(slices)!=302:continue
    buffers=[]
    for lib,suffix in [(reference,'old'),(dll,'new'),(x86,'Win32')]:
        host=probe if lib!=x86 else ROOT/'obj/probe-Win32.exe'
        dest=ROOT/f'obj/{j}-{suffix}.rgb'
        subprocess.run([host,lib,file,folder/'payload.bin',dest],check=True,timeout=60)
        buffers.append(dest.read_bytes())
    assert buffers[1]==buffers[2], 'Win32 and x64 rendering results diverged'
    buffers.pop()
    assert len(buffers[0])==len(buffers[1])>0
    at=0
    stats={}
    for setting in ['original','43,20,10','-120,-40,-25','reset']:
        rows=[dict(matched=0,pixels=0,different_pixels=0,mismatch_slots=[]) for _ in range(2)]
        for slot in slices:
            for expand,row in enumerate(rows):
                n=(max(1,slot['w'])+37*expand)*(max(1,slot['h'])+16*expand)
                a,b=[memoryview(v)[at:at+4*n].cast('I') for v in buffers];at+=n*4
                row['pixels']+=n
                if a==b:row['matched']+=1
                else:
                    row['mismatch_slots'].append(slot['index'])
                    row['different_pixels']+=sum(x!=y for x,y in zip(a,b))
        stats[setting]=rows
        print(file.stem,setting,[(r['matched'],r['different_pixels'],r['mismatch_slots'][:5]) for r in rows])
    assert at==len(buffers[0])
    report['samples'][file.name]=stats
assert len(report['samples'])>=2
(ROOT/'docs/comparison.json').write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf8')
if any(row['different_pixels'] for stats in report['samples'].values() for rows in stats.values() for row in rows):
    sys.exit(1)
