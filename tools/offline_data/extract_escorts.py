# batch G: what vMaNGOS's C++ escort scripts (npc_escortAI) do at their waypoints - lines, ambushes, where the quest
# completes, running - read from the core's src/scripts into escort_scripts.json for export_world_sql.py.
#   extract_escorts.py <vmangos-core>/src/scripts escort_scripts.json
import re, os, sys, json
ROOT=sys.argv[1] if len(sys.argv) > 1 else '/tmp/vmcore/src/scripts'
OUT=sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'escort_scripts.json')
def strip_comments(s):
    s=re.sub(r'//[^\n]*','',s)
    s=re.sub(r'/\*.*?\*/','',s,flags=re.S)
    return s
def block(s, i):
    # s[i] == '{' ; return end index of matching brace
    d=0
    for j in range(i,len(s)):
        if s[j]=='{': d+=1
        elif s[j]=='}':
            d-=1
            if d==0: return j
    return len(s)
NUM=r'-?\d+(?:\.\d+)?f?'
def val(tok, consts):
    tok=tok.strip()
    if re.fullmatch(r'-?\d+',tok): return int(tok)
    if re.fullmatch(r'0x[0-9a-fA-F]+',tok): return int(tok,16)
    return consts.get(tok)
def fl(tok):
    tok=tok.strip().rstrip('f')
    try: return float(tok)
    except: return None
out={}
hooks=[]
for dp,_,fs in os.walk(ROOT):
    for f in fs:
        if not f.endswith('.cpp'): continue
        raw=open(os.path.join(dp,f),errors='ignore').read()
        s=strip_comments(raw)
        consts={}
        for m in re.finditer(r'\b([A-Z][A-Z0-9_]+)\s*=\s*(0x[0-9a-fA-F]+|-?\d+)\s*[,}\n]',s):
            consts[m.group(1)]=int(m.group(2),0)
        for m in re.finditer(r'#define\s+([A-Z][A-Z0-9_]+)\s+(0x[0-9a-fA-F]+|-?\d+)\b',s):
            consts[m.group(1)]=int(m.group(2),0)
        # script name -> AI class
        ai_of={}
        for m in re.finditer(r'CreatureAI\*\s+(GetAI_\w+)\s*\([^)]*\)\s*\{[^}]*?new\s+(\w+)\s*\(',s):
            ai_of[m.group(1)]=m.group(2)
        reg={}
        for m in re.finditer(r'(?:newscript|pNewScript|NewScript|pNewscript|script)->Name\s*=\s*"(\w+)";(.*?)RegisterSelf',s,flags=re.S):
            name=m.group(1); body=m.group(2)
            g=re.search(r'GetAI\s*=\s*&(\w+)',body); qa=re.search(r'pQuestAcceptNPC\s*=\s*&(\w+)',body)
            reg[name]=(ai_of.get(g.group(1)) if g else None, qa.group(1) if qa else None)
        # classes
        classes={}
        for m in re.finditer(r'struct\s+(\w+)\s*:\s*(?:public\s+)?npc_escortAI\s*\{',s):
            i=m.end()-1; e=block(s,i); classes[m.group(1)]=s[i:e]
        for name,(cls,qa) in reg.items() if 'npc_escortAI' in raw else []:
            if not cls or cls not in classes: continue
            body=classes[cls]
            info={'file':f,'points':{},'aggro':[],'start':[],'run':None,'quests':[]}
            wm=re.search(r'void\s+WaypointReached\s*\(\s*uint32\s+\w+\s*\)\s*(?:override\s*)?\{',body)
            if wm:
                wb=body[wm.end()-1:block(body,wm.end()-1)+1]
                # split by case labels at any depth (good enough)
                parts=re.split(r'\bcase\s+(\w+)\s*:',wb)
                labels=[]
                for k in range(1,len(parts),2):
                    lab=val(parts[k],consts); seg=parts[k+1]
                    labels.append(lab)
                    if not seg.strip(): continue   # fallthrough label
                    acts=[]
                    for mm in re.finditer(r'DoScriptText\s*\(\s*(\w+)\s*,\s*(m_creature|pCreature|me)\b',seg):
                        v=val(mm.group(1),consts)
                        if v and v>0: acts.append(('say',v))
                    for mm in re.finditer(r'SummonCreature\s*\(\s*(\w+)\s*,\s*('+NUM+r')\s*,\s*('+NUM+r')\s*,\s*('+NUM+r')\s*,\s*('+NUM+r')',seg):
                        e=val(mm.group(1),consts)
                        if e: acts.append(('summon',e,fl(mm.group(2)),fl(mm.group(3)),fl(mm.group(4)),fl(mm.group(5))))
                    # summons placed from a static spawn array (Willix's boars: aBoarSpawn[i][0..2])
                    for mm in re.finditer(r'SummonCreature\s*\(\s*(\w+)\s*,\s*(\w+)\[(\d+)\]\[0\]\s*,\s*\2\[\3\]\[1\]\s*,\s*\2\[\3\]\[2\]',seg):
                        e=val(mm.group(1),consts)
                        arr=re.search(r'\b'+mm.group(2)+r'\s*\[[^\]]*\]\s*\[[^\]]*\]\s*=\s*\{(.*?)\};',s,flags=re.S)
                        if not e or not arr: continue
                        rows=re.findall(r'\{\s*('+NUM+r')\s*,\s*('+NUM+r')\s*,\s*('+NUM+r')\s*\}',arr.group(1))
                        i=int(mm.group(3))
                        if i < len(rows):
                            acts.append(('summon',e,fl(rows[i][0]),fl(rows[i][1]),fl(rows[i][2]),0))
                    for mm in re.finditer(r'(?:GroupEventHappens|AreaExploredOrEventHappens)\s*\(\s*(\w+)',seg):
                        q=val(mm.group(1),consts)
                        if q: acts.append(('complete',q))
                    for mm in re.finditer(r'SetRun\s*\(\s*(true|false)?\s*\)',seg):
                        acts.append(('run',0 if mm.group(1)=='false' else 1))
                    for mm in re.finditer(r'DoCastSpellIfCan\s*\(\s*m_creature\s*,\s*(\w+)',seg):
                        v=val(mm.group(1),consts)
                        if v: acts.append(('cast',v))
                    if acts:
                        for lab2 in labels:
                            if lab2 is not None: info['points'].setdefault(lab2,[]).extend(acts)
                    labels=[]
            am=re.search(r'void\s+Aggro\s*\(\s*Unit\s*\*\s*\w*\s*\)\s*(?:override\s*)?\{',body)
            if am:
                ab=body[am.end()-1:block(body,am.end()-1)+1]
                for mm in re.finditer(r'DoScriptText\s*\(\s*(\w+)',ab):
                    v=val(mm.group(1),consts)
                    if v and v>0: info['aggro'].append(v)
            if qa:
                qm=re.search(r'bool\s+'+qa+r'\s*\([^)]*\)\s*\{',s)
                if qm:
                    qb=s[qm.end()-1:block(s,qm.end()-1)+1]
                    for mm in re.finditer(r'DoScriptText\s*\(\s*(\w+)\s*,\s*(pCreature|m_creature)',qb):
                        v=val(mm.group(1),consts)
                        if v and v>0: info['start'].append(v)
                    rm=re.search(r'Start\s*\(\s*(true|false)',qb)
                    if rm: info['run']=rm.group(1)=='true'
                    for mm in re.finditer(r'(QUEST_\w+)',qb):
                        v=val(mm.group(1),consts)
                        if v: info['quests'].append(v)
            out[name]=info
        # event quests the other scripts complete: area triggers, a gossip option, an object used
        for m in re.finditer(r'(?:newscript|pNewScript|NewScript|pNewscript|script)->Name\s*=\s*"(\w+)";(.*?)RegisterSelf',s,flags=re.S):
            name=m.group(1); body=m.group(2)
            def fbody(fn):
                fm=re.search(r'\b(?:bool|void|uint32)\s+'+fn+r'\s*\([^)]*\)\s*\{',s)
                return s[fm.end()-1:block(s,fm.end()-1)+1] if fm else ''
            def quests(b):
                qs=[]
                for mm in re.finditer(r'(?:AreaExploredOrEventHappens|GroupEventHappens|CompleteQuest)\s*\(\s*(\w+)',b):
                    v=val(mm.group(1),consts)
                    if v and v not in qs: qs.append(v)
                return qs
            for kind,key in (('at','pAreaTrigger'),('go','pGOHello'),('go','pGOUse'),('gossip','pGossipSelect')):
                mm=re.search(key+r'\s*=\s*&(\w+)',body)
                if not mm: continue
                qs=quests(fbody(mm.group(1)))
                if not qs: continue
                h={'type':kind,'script':name,'quests':qs}
                if kind=='gossip':
                    hm=re.search(r'pGossipHello\s*=\s*&(\w+)',body)
                    hb=fbody(hm.group(1)) if hm else ''
                    im=re.search(r'ADD_GOSSIP_ITEM\s*\(\s*\w+\s*,\s*("(?:[^"\\]|\\.)*"|\w+)',hb)
                    text=None
                    if im:
                        t=im.group(1)
                        if t.startswith('"'): text=t[1:-1]
                        else:
                            dm=re.search(r'#define\s+'+t+r'\s+"((?:[^"\\]|\\.)*)"',raw)
                            if dm: text=dm.group(1)
                            elif val(t,consts): h['broadcast']=val(t,consts)
                    h['text']=text
                hooks.append(h)
res={k: dict(v, points={str(p): a for p, a in v['points'].items()}) for k, v in out.items()}
res['__hooks__']=hooks
json.dump(res, open(OUT, 'w'), indent=1, sort_keys=True)
print(len(hooks), 'event hooks')
print(len(out), sum(1 for v in out.values() if v['points']), sum(1 for v in out.values() for p in v['points'].values() for a in p if a[0]=='summon'), sum(1 for v in out.values() for p in v['points'].values() for a in p if a[0]=='complete'))
