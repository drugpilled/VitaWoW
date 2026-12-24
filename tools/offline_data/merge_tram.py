"""Append map 369 records without replacing unrelated world data."""
import shutil
import struct
import sys
from export_offline_data import read_pack, MAGIC
import zlib

def u(b,p=0): return struct.unpack_from("<I",b,p)[0]
def count(n): return struct.pack("<I",n)
def fixed(b,w):
    n=u(b)
    assert len(b)==4+n*w
    return [b[4+i*w:4+(i+1)*w] for i in range(n)]
def pack(rows): return count(len(rows))+b"".join(rows)
def string_end(b,p): return p+2+struct.unpack_from("<H",b,p)[0]
def templates(b,go):
    p=4; rows=[]
    for _ in range(u(b)):
        start=p
        if go: p=string_end(b,p+24)+96+9
        else:
            p=string_end(b,p+4); p=string_end(b,p)
            p+=67
            n=b[p]; p+=1+4*n
        rows.append(b[start:p])
    return rows,p
def objects(b):
    ts,p=templates(b,True)
    n=u(b,p); end=p+4+n*45
    return ts,fixed(b[p:end],45),b[end:]
def maps(b):
    p=4+2*u(b)
    return fixed(b[:p],2),fixed(b[p:],2)
def hooks(b):
    p=4+u(b)*28
    return b[:p],fixed(b[p:],4)
def add_templates(old,new,needed):
    have={u(x) for x in old}
    extra=[x for x in new if u(x) in needed-have]
    assert needed <= have|{u(x) for x in extra}
    return old+extra

version,a=read_pack(sys.argv[1]); _,b=read_pack(sys.argv[2])
am,ag=maps(a["MAP2"]); bm,bg=maps(b["MAP2"])
tram=struct.pack("<H",369)
if tram in am+ag:
    # One-shot append already integrated (map 369 is in the shipped pack);
    # rerunning must be a no-op, not an assertion failure. Refreshing tram
    # records from a newer database needs a replace-mode merge, not this.
    shutil.copyfile(sys.argv[1], sys.argv[3])
    print("Map 369 already in baseline pack; nothing to append")
    sys.exit(0)
ci=[i for i,m in enumerate(bm) if m==tram]
gi=[i for i,m in enumerate(bg) if m==tram]
assert ci and gi
ac=fixed(a["SPWN"],25); bc=fixed(b["SPWN"],25)
assert len(ac)==len(am) and len(bc)==len(bm)
newc=[bc[i] for i in ci]
at,ap=templates(a["CREA"],False); bt,bp=templates(b["CREA"],False)
assert ap==len(a["CREA"]) and bp==len(b["CREA"])
merged=add_templates(at,bt,{u(x) for x in newc})
a["CREA"]=pack(merged)
def variable(b,end):
    p=4; rows=[]
    for _ in range(u(b)):
        q=end(b,p); rows.append(b[p:q]); p=q
    assert p==len(b)
    return rows
def loot_end(b,p): return p+14+10*struct.unpack_from("<H",b,p+12)[0]
def item_end(b,p): return string_end(b,string_end(b,p+4))+56
def group_end(b,p): return p+7+struct.unpack_from("<H",b,p+5)[0]
needed={u(x,len(x)-5) for x in merged[len(at):]}-{0}
al=variable(a["LOOT"],loot_end); bl=variable(b["LOOT"],loot_end)
ml=add_templates(al,bl,needed)
a["LOOT"]=pack(ml)
items={u(x,p) for x in ml[len(al):] for p in range(14,len(x),10)}
a["ITEM"]=pack(add_templates(variable(a["ITEM"],item_end),variable(b["ITEM"],item_end),items))
newids={u(x) for x in ml[len(al):]}
a["LGRP"]=pack(variable(a["LGRP"],group_end)+[x for x in variable(b["LGRP"],group_end) if x[0]==0 and u(x,1) in newids])
a["SPWN"]=pack(ac+newc)
a["SPWX"]=pack(fixed(a["SPWX"],9)+[fixed(b["SPWX"],9)[i] for i in ci])
hidden={u(x) for x in fixed(b["SPWH"],4)}
a["SPWH"]=pack(fixed(a["SPWH"],4)+[count(len(ac)+j) for j,i in enumerate(ci) if i in hidden])
at,ao,tail=objects(a["GOBJ"]); bt,bo,_=objects(b["GOBJ"])
assert len(ao)==len(ag) and len(bo)==len(bg)
newo=[bo[i] for i in gi]
assert all(u(x,40)==0 for x in newo), "tram object pools need explicit merge"
a["GOBJ"]=pack(add_templates(at,bt,{u(x) for x in newo}))+pack(ao+newo)+tail
ah,ar=hooks(a["SHOK"]); _,br=hooks(b["SHOK"])
assert len(ar)==len(ao) and len(br)==len(bo)
a["SHOK"]=ah+pack(ar+[br[i] for i in gi])
a["MAP2"]=pack(am+[tram]*len(ci))+pack(ag+[tram]*len(gi))
# Preserve even sections unknown to the older exporter's TAGS whitelist.
offset=12+16*len(a)
table=bytearray()
payload=bytearray()
for tag,raw in a.items():
    stored=zlib.compress(raw,9)
    table+=struct.pack("<4sIII",tag.encode("ascii"),offset,len(stored),1)
    payload+=stored
    offset+=len(stored)
with open(sys.argv[3],"wb") as f:
    f.write(MAGIC+struct.pack("<HHI",version,0,len(a))+table+payload)
_,check=read_pack(sys.argv[3])
assert check==a
print("Appended",len(ci),"creatures and",len(gi),"objects")
