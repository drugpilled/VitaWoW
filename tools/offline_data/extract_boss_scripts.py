# batch H: what vMaNGOS's C++ creature scripts (ScriptDev bosses and named NPCs) cast and say, read from the core's
# src/scripts into boss_scripts.json for export_world_sql.py - the common pattern only:
#   - timed casts: "m_uiXTimer = N" in Reset() and "if (m_uiXTimer < diff) { DoCastSpellIfCan(target, SPELL); m_uiXTimer = M; }"
#     in UpdateAI(), or an EventMap's ScheduleEvent(EVENT, N) and "case EVENT: cast ...; Repeat(M)"
#   - casts once under a health share: "if (!m_bDone && m_creature->GetHealthPercent() < N) { DoCastSpellIfCan(...) }"
#   - lines: DoScriptText(...) in Aggro / JustDied / KilledUnit
# The targets: the creature itself, its victim, a random enemy (not the tank), the second / last on the threat list.
# Phases, summons, movement and anything else bespoke are not read (each script's own logic).
#   extract_boss_scripts.py <vmangos-core>/src/scripts boss_scripts.json
import json, os, re, sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '/tmp/vmcore/src/scripts'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'boss_scripts.json')

def strip_comments(s):
    s = re.sub(r'//[^\n]*', '', s)
    return re.sub(r'/\*.*?\*/', '', s, flags=re.S)

def block(s, i):   # s[i] == '{': the index of its closing brace
    d = 0
    for j in range(i, len(s)):
        if s[j] == '{': d += 1
        elif s[j] == '}':
            d -= 1
            if d == 0: return j
    return len(s) - 1

def method(body, name):
    m = re.search(r'\b' + name + r'\s*\([^)]*\)\s*(?:override\s*)?\{', body)
    if not m: return ''
    i = m.end() - 1
    return body[i:block(body, i) + 1]

def consts_of(text):
    c = {}
    for m in re.finditer(r'\b([A-Za-z_]\w*)\s*=\s*(0x[0-9a-fA-F]+|-?\d+)\s*[,}\n;]', text):
        c[m.group(1)] = int(m.group(2), 0)
    for m in re.finditer(r'#define\s+([A-Za-z_]\w*)\s+(0x[0-9a-fA-F]+|-?\d+)\b', text):
        c[m.group(1)] = int(m.group(2), 0)
    return c

def ident(tok, consts):
    tok = tok.strip()
    tok = re.sub(r'^\w+::', '', tok)          # eSpells::SpellCurse
    tok = re.sub(r'^\(\w+\)\s*', '', tok)
    if re.fullmatch(r'\d+', tok): return int(tok)
    return consts.get(tok)

def split_args(t):
    out, d, cur = [], 0, ''
    for ch in t:
        if ch == '(': d += 1
        elif ch == ')': d -= 1
        if ch == ',' and d == 0: out.append(cur); cur = ''
        else: cur += ch
    out.append(cur)
    return out

def arith(e, consts):   # "6 * IN_MILLISECONDS", "2 * MINUTE * IN_MILLISECONDS", "TIMER_X + 500"
    t = re.sub(r'\bIN_MILLISECONDS\b', '1000', e)
    t = re.sub(r'\bMINUTE\b', '60', t)
    t = re.sub(r'\bHOUR\b', '3600', t)
    t = re.sub(r'(\d+(?:\.\d+)?)f\b', r'\1', t)
    t = re.sub(r'\b[A-Za-z_]\w*\b', lambda m: str(consts[m.group(0)]) if m.group(0) in consts else m.group(0), t)
    if not re.fullmatch(r'[\d\s\*\+\-\(\)/\.]+', t): return None
    try: v = int(eval(t))
    except Exception: return None
    return v if v >= 0 else None

def ms(expr, consts):
    """A time expression -> (min, max) in ms, or None."""
    e = expr.strip().rstrip(';').strip()
    e = re.sub(r'\buint32\s*\(|\bstd::chrono::\w+\s*\(', '(', e)
    m = re.fullmatch(r'randtime\s*\((.*),(.*)\)', e)
    if m:
        a, b = ms(m.group(1), consts), ms(m.group(2), consts)
        return (a[0], b[1]) if a and b else None
    for unit, f in (('Milliseconds', 1), ('Seconds', 1000), ('Minutes', 60000)):
        m = re.fullmatch(unit + r'\s*\((.*)\)', e)
        if m:
            r = ms(m.group(1), consts)
            return (r[0] * f, r[1] * f) if r else None
    m = re.fullmatch(r'urand\s*\((.*)\)', e)
    if m:
        args = split_args(m.group(1))
        if len(args) == 2:
            a, b = ms(args[0], consts), ms(args[1], consts)
            if a and b: return (a[0], b[1])
        return None
    num = arith(e, consts)
    if num is not None: return (num, num)
    v = ident(e, consts)
    return (v, v) if isinstance(v, int) and v >= 0 else None

# script target (creature_spells castTarget / TARGET_T_*): 0 self, 1 victim, 2 second on threat, 3 last, 4 random, 5 random not the top
def target_of(arg, ctx):
    a = arg.strip()
    if a in ('m_creature', 'me', 'this', 'm_creature->ToUnit()'): return 0
    if 'GetVictim' in a: return 1
    m = re.search(r'SelectAttackingTarget\s*\(\s*(\w+)\s*,\s*(\d+)', a) or re.search(r'SelectUnit\s*\(\s*(\w+)\s*,\s*(\d+)', a)
    if m:
        k, i = m.group(1), int(m.group(2))
        if 'RANDOM' in k: return 5 if i >= 1 else 4
        if 'TOPAGGRO' in k: return 2 if i == 1 else 1
        if 'BOTTOMAGGRO' in k: return 3
        return 1
    v = re.match(r'(\w+)$', a)
    if v:   # a variable: what it was set to
        ms_ = list(re.finditer(r'\b' + re.escape(v.group(1)) + r'\s*=\s*(.*?(?:SelectAttackingTarget|SelectUnit|GetVictim)\s*\([^)]*\)|[^;\n]+)', ctx))
        if ms_: return target_of(ms_[-1].group(1), '')
    return 1

CAST = re.compile(r'(?:DoCastSpellIfCan|DoCastSpell|DoCast)\s*\(\s*((?:[^(),]|\([^()]*(?:\([^()]*\))*[^()]*\))+)\s*,\s*([\w:]+)')
CAST2 = re.compile(r'(?:m_creature|me)\s*->\s*CastSpell\s*\(\s*((?:[^(),]|\([^()]*\))+)\s*,\s*([\w:]+)')

def casts_in(seg, consts):
    out = []
    for m in list(CAST.finditer(seg)) + list(CAST2.finditer(seg)):
        sp = ident(m.group(2), consts)
        if sp and sp > 0: out.append((m.start(), sp, target_of(m.group(1), seg[:m.start()])))
    out.sort()
    return [(sp, t) for _, sp, t in out]

def texts_in(seg, consts):
    r = []
    for m in re.finditer(r'DoScriptText\s*\(\s*([\w:]+)', seg):
        v = ident(m.group(1), consts)
        if v and v > 0: r.append(v)
    return r

def parse_ai(body, consts):
    res = {'spells': [], 'hp': [], 'aggro': [], 'death': [], 'kill': []}
    reset = method(body, 'Reset')
    upd = method(body, 'UpdateAI')
    aggro = method(body, 'Aggro') + method(body, 'EnterCombat')
    res['aggro'] = texts_in(aggro, consts)
    res['death'] = texts_in(method(body, 'JustDied'), consts)
    res['kill'] = texts_in(method(body, 'KilledUnit'), consts)
    seen = set()
    # ---- timers
    init = {}
    for m in re.finditer(r'\b(m_\w*[Tt]imer\w*|\w+_[Tt]imer|\w+Timer)\s*=\s*([^;]+);', reset + aggro):
        t = ms(m.group(2), consts)
        if t: init[m.group(1)] = t
    for var, t0 in init.items():
        for m in re.finditer(r'if\s*\(\s*' + re.escape(var) + r'\s*<=?\s*\w+\s*\)\s*\{', upd):
            i = m.end() - 1
            seg = upd[i:block(upd, i) + 1]
            cs = casts_in(seg, consts)
            if not cs: continue
            rep = None
            for r in re.finditer(re.escape(var) + r'\s*=\s*([^;]+);', seg):
                rep = ms(r.group(1), consts) or rep
            if not rep: rep = t0
            sp, tg = cs[0]
            if sp in seen: continue
            seen.add(sp)
            res['spells'].append([sp, tg, t0[0], t0[1], rep[0], rep[1]])
    # ---- EventMap
    sched = {}
    for m in re.finditer(r'(?:Re)?[Ss]cheduleEvent\s*\(\s*([\w:]+)\s*,\s*((?:[^()]|\((?:[^()]|\([^()]*\))*\))+?)\s*(?:,[^;]*)?\)\s*;', body):
        ev = re.sub(r'^\w+::', '', m.group(1))
        t = ms(m.group(2), consts)
        if t and ev not in sched: sched[ev] = t
    for m in re.finditer(r'case\s+([\w:]+)\s*:', body):
        ev = re.sub(r'^\w+::', '', m.group(1))
        if ev not in sched: continue
        rest = body[m.end():]
        nxt = re.search(r'\bcase\s+[\w:]+\s*:|\bdefault\s*:', rest)
        seg = rest[:nxt.start()] if nxt else rest[:2000]
        cs = casts_in(seg, consts)
        if not cs: continue
        rep = None
        for r in re.finditer(r'Repeat\s*\(((?:[^()]|\((?:[^()]|\([^()]*\))*\))+)\)', seg):
            v = ms(r.group(1), consts)
            if v and v[1] > 1000: rep = v; break
        if not rep:
            for r in re.finditer(r'(?:Re)?[Ss]cheduleEvent\s*\(\s*' + re.escape(m.group(1)) + r'\s*,\s*((?:[^()]|\((?:[^()]|\([^()]*\))*\))+?)\s*(?:,[^;]*)?\)\s*;', seg):
                rep = ms(r.group(1), consts) or rep
        sp, tg = cs[0]
        if sp in seen: continue
        seen.add(sp)
        t0 = sched[ev]
        res['spells'].append([sp, tg, t0[0], t0[1], (rep or t0)[0], (rep or t0)[1] if rep else 0])
    # ---- once under a health share
    for m in re.finditer(r'if\s*\(([^{;]*GetHealthPercent\s*\(\s*\)\s*<=?\s*(\d+(?:\.\d+)?)f?[^{;]*)\)\s*\{', upd):
        i = m.end() - 1
        seg = upd[i:block(upd, i) + 1]
        if re.search(r'[Tt]imer\s*<', seg): continue
        cs = casts_in(seg, consts)
        if cs and cs[0][0] not in seen:
            seen.add(cs[0][0])
            res['hp'].append([int(float(m.group(2))), cs[0][0], cs[0][1], texts_in(seg, consts)[:1]])
    return res

out = {}
for dp, _, fs in os.walk(ROOT):
    headers = ''.join(strip_comments(open(os.path.join(dp, h), errors='ignore').read()) for h in fs if h.endswith('.h'))
    for f in fs:
        if not f.endswith('.cpp'): continue
        s = strip_comments(open(os.path.join(dp, f), errors='ignore').read())
        consts = consts_of(headers)
        consts.update(consts_of(s))
        structs = {}
        for m in re.finditer(r'struct\s+(\w+)\s*:\s*(?:public\s+)?([\w:]+)[^{;]*\{', s):
            i = m.end() - 1
            structs[m.group(1)] = (m.group(2), s[i:block(s, i) + 1])
        getai = {}
        for m in re.finditer(r'CreatureAI\s*\*\s*(\w+)\s*\([^)]*\)\s*\{[^}]*?new\s+(\w+)', s):
            getai[m.group(1)] = m.group(2)
        for m in re.finditer(r'->\s*Name\s*=\s*"(\w+)"\s*;((?:(?!RegisterSelf)[^}])*?)GetAI\s*=\s*&?(\w+)', s, flags=re.S):
            name, fn = m.group(1), m.group(3)
            st = getai.get(fn)
            if not st or st not in structs: continue
            base, body = structs[st]
            if 'escort' in base.lower() or 'Escort' in base: continue   # (escorts: extract_escorts.py)
            r = parse_ai(body, consts)
            if r['spells'] or r['hp'] or r['aggro'] or r['death']:
                out[name] = r
# ---- doors (instance scripts): what a boss's death opens - ScriptedInstance's DoUseDoorOrButton on DONE
def segments(body, label_re):
    """case LABEL: ... up to the next case / default at the same switch (consecutive labels share one segment)."""
    out = []
    ms_ = list(re.finditer(r'case\s+([\w:]+)\s*:', body))
    for k, m in enumerate(ms_):
        if not re.fullmatch(label_re, re.sub(r'^\w+::', '', m.group(1))): continue
        j = k + 1
        while j < len(ms_) and body[ms_[j - 1].end():ms_[j].start()].strip() == '': j += 1
        end = ms_[j].start() if j < len(ms_) else len(body)
        d = re.search(r'\bdefault\s*:', body[m.end():end])
        out.append((re.sub(r'^\w+::', '', m.group(1)), body[m.end():m.end() + d.start()] if d else body[m.end():end]))
    return out

doors_npc, doors_script, type_doors_all = {}, {}, {}
death_types = {}   # script name -> TYPE_ set DONE in JustDied
for dp, _, fs in os.walk(ROOT):
    headers = ''.join(strip_comments(open(os.path.join(dp, h), errors='ignore').read()) for h in fs if h.endswith('.h'))
    for f in fs:
        if not f.endswith('.cpp'): continue
        s = strip_comments(open(os.path.join(dp, f), errors='ignore').read())
        consts = consts_of(headers); consts.update(consts_of(s))
        # boss scripts: which encounter their death finishes
        structs = {}
        for m in re.finditer(r'struct\s+(\w+)\s*:\s*(?:public\s+)?([\w:]+)[^{;]*\{', s):
            i = m.end() - 1
            structs[m.group(1)] = s[i:block(s, i) + 1]
        getai = {m.group(1): m.group(2) for m in re.finditer(r'CreatureAI\s*\*\s*(\w+)\s*\([^)]*\)\s*\{[^}]*?new\s+(\w+)', s)}
        for m in re.finditer(r'->\s*Name\s*=\s*"(\w+)"\s*;((?:(?!RegisterSelf)[^}])*?)GetAI\s*=\s*&?(\w+)', s, flags=re.S):
            st = getai.get(m.group(3))
            if st in structs:
                jd = method(structs[st], 'JustDied')
                for t in re.finditer(r'SetData\s*\(\s*(\w+)\s*,\s*DONE\s*\)', jd):
                    death_types.setdefault(m.group(1), set()).add(t.group(1))
        if 'DoUseDoorOrButton' not in s and 'DoOpenDoor' not in s: continue
        var_go = {}
        oc = method(s, 'OnObjectCreate') + method(s, 'OnGameObjectCreate')
        for lab, seg in segments(oc, r'GO_\w+|\d+'):
            v = re.search(r'(m_\w+(?:\[[\w:]+\])?)\s*=\s*\w+->Get(?:Object)?G[Uu][Ii][Dd]\s*\(', seg)
            g = ident(lab, consts)
            if v and g: var_go.setdefault(v.group(1), set()).add(g)
        def opened(seg):
            r = set()
            for m in re.finditer(r'(?:DoUseDoorOrButton|DoOpenDoor)\s*\(\s*(m_\w+(?:\[[\w:]+\])?|GO_\w+)', seg):
                cond = seg[:m.start()]
                k = cond.rfind('if')
                c = cond[k:] if k >= 0 else ''
                if 'IN_PROGRESS' in c or 'NOT_STARTED' in c: continue
                if m.group(1).startswith('GO_') and ident(m.group(1), consts): r.add(ident(m.group(1), consts))
                r |= var_go.get(m.group(1), set())
            return r
        type_doors = {}
        sd = method(s, 'SetData')
        for lab, seg in segments(sd, r'TYPE_\w+|DATA_\w+'):
            o = opened(seg) if 'DONE' in seg else set()
            if o: type_doors.setdefault(lab, set()).update(o)
        type_doors_all.update(type_doors)
        cd = method(s, 'OnCreatureDeath')
        for lab, seg in segments(cd, r'NPC_\w+|\d+'):
            e = ident(lab, consts)
            if not e: continue
            o = opened(seg)
            for t in re.finditer(r'SetData\s*\(\s*(\w+)\s*,\s*DONE', seg):
                o |= type_doors.get(t.group(1), set())
            if o: doors_npc.setdefault(e, set()).update(o)
for name, types in death_types.items():
    o = set()
    for t in types: o |= type_doors_all.get(t, set())
    if o: doors_script[name] = o
out['__doors__'] = {'npc': {str(k): sorted(v) for k, v in doors_npc.items()}, 'script': {k: sorted(v) for k, v in doors_script.items()}}
print('doors: %d creatures by entry, %d by script open %d objects' % (len(doors_npc), len(doors_script),
      len(set().union(*doors_npc.values(), *doors_script.values())) if (doors_npc or doors_script) else 0))
json.dump(out, open(OUT, 'w'), indent=0, sort_keys=True)
n = sum(len(v['spells']) for k, v in out.items() if k != '__doors__')
vals = [v for k, v in out.items() if k != '__doors__']
print('%d scripts, %d timed casts, %d health casts, %d with lines -> %s' % (len(vals), n, sum(len(v['hp']) for v in vals),
      sum(1 for v in vals if v['aggro'] or v['death']), OUT))
