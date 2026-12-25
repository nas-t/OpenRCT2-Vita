"""Shows the stacks of all threads of a psp2dmp against an ELF: stacks.py DUMP ELF [THREAD-NAME]"""
import gzip,os,struct,subprocess,sys
from pathlib import Path
d=open(sys.argv[1],"rb").read(); d=gzip.decompress(d) if d[:2]==b"\x1f\x8b" else d
ph,=struct.unpack_from("<I",d,28); n,=struct.unpack_from("<H",d,44)
notes,segs={},[]
for i in range(n):
    t,o,va,pa,fs,ms,fl,al=struct.unpack_from("<8I",d,ph+32*i)
    if t==1: segs.append((va,d[o:o+fs]))
    elif t==4:
        p=o
        while p+12<=o+fs:
            nl,dl,ty=struct.unpack_from("<3I",d,p); nm=d[p+12:p+12+nl].rstrip(b"\0").decode("latin1"); q=p+12+((nl+3)&~3)
            notes[nm]=d[q:q+dl]; p=q+((dl+3)&~3)
def rd(a,s): return next((b[a-va:a-va+s] for va,b in segs if va<=a and a+s<=va+len(b)),None)
m=notes["MODULE_INFO"]; cnt,=struct.unpack_from("<I",m,4); p=8; mods=[]
for _ in range(cnt):
    name=m[p+0x24:p+0x44].split(b"\0")[0].decode("latin1"); ns,=struct.unpack_from("<I",m,p+0x4c); p+=0x50; ss=[]
    for _ in range(ns): 
        ss.append((struct.unpack_from("<I",m,p+8)[0],struct.unpack_from("<I",m,p+0xc)[0])); p+=0x14
    p+=0x10; mods.append((name,ss))
base=mods and next((s for nm,s in mods if s and s[0][0]<0xE0000000 and not nm.startswith("Sce")),None)
def where(a):
    for nm,ss in mods:
        for i,(b,s) in enumerate(ss):
            if b<=a<b+s: return nm,i,a-b
T=notes["THREAD_INFO"]; cnt,=struct.unpack_from("<I",T,4); p=8; ths=[]
for _ in range(cnt):
    sz,=struct.unpack_from("<I",T,p); ths.append((struct.unpack_from("<I",T,p+4)[0],T[p+8:p+0x28].split(b"\0")[0].decode("latin1"),struct.unpack_from("<I",T,p+0x74)[0],struct.unpack_from("<I",T,p+0x9c)[0])); p+=sz
R=notes["THREAD_REG_INFO"]; cnt,=struct.unpack_from("<I",R,4); p=8; regs={}
for _ in range(cnt):
    sz,tid=struct.unpack_from("<2I",R,p); regs[tid]=struct.unpack_from("<17I",R,p+8); p+=sz

SDK = Path(os.environ.get("VITASDK") or Path(__file__).resolve().parents[3] / "toolchain/vitasdk")
TOOL = str(SDK / "bin/arm-vita-eabi-addr2line")
base = base[0]


def symbols(addresses):
    """addr2line for many addresses at once, addresses are relative to the code"""
    text = "\n".join(hex(0x81000000 + a) for a in addresses)
    out = subprocess.run([TOOL, "-Cfpe", sys.argv[2]], input=text, capture_output=True, text=True).stdout.splitlines()
    return dict(zip(addresses, out))


for tid, nm, stop, pc in ths:
    if tid not in regs or len(sys.argv) > 3 and sys.argv[3] != nm:
        continue
    r = regs[tid]
    found = [("pc", r[15]), ("lr", (r[14] & ~1) - 2)]
    stack = b""
    for size in range(0x4000, 0, -0x100):
        stack = rd(r[13], size)
        if stack:
            break
    for i in range(0, len(stack or b"") // 4 * 4, 4):
        x, = struct.unpack_from("<I", stack, i)
        if x & 1 and base[0] <= x < base[0] + base[1]:
            found.append((f"sp+{i:x}", (x & ~1) - 2))
    inside = {a: w[2] for _, a in found if (w := where(a)) and w[1] == 0 and base[0] <= a < base[0] + base[1]}
    names = symbols(sorted(set(inside.values())))
    print(f"== thread {tid:x} {nm} stop reason {stop:x}")
    if stop:
        print("  " + " ".join(f"r{i}={x:x}" for i, x in enumerate(r[:13])))
    for label, a in found[:70]:
        print(f"  {label:8} {names[inside[a]][:200] if a in inside else where(a)}")
