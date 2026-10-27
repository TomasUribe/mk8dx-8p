#!/usr/bin/env python3
"""Per-frame step timings from frametrace log lines: tools/frametrace_table.py <log.txt>"""
import re,sys
lines=open(sys.argv[1]).read().splitlines()
wins={}
for l in lines:
    m=re.search(r'\] +ft(\d+) (.*)',l)
    if not m: continue
    for tok in m.group(2).split():
        us,ev,th,f,d,v=re.match(r'(\d+)([A-Za-z])(\d+):(-?\d+)/(-?\d+)/(\d+)',tok).groups()
        wins.setdefault(int(m.group(1)),[]).append((int(us),ev,int(f),int(v)))
for w,evs in wins.items():
    rows=[];cur=None
    for us,ev,f,v in evs:
        if ev=='R':
            if cur: rows.append(cur)
            cur={'t':{'R':us},'v':{},'f':f}
        elif cur:
            cur['t'].setdefault(ev,us); cur['v'][ev]=v
    print('window',w)
    out=[]
    for r in rows:
        t=r['t']
        def g(a,b): return t[b]-t[a] if a in t and b in t else -1
        out.append('%3d R-C%5d C-F%4d F-G%5d G-f%5d f-B%5d B-E%4d h%s' % (r['f'],g('R','C'),g('C','F'),g('F','G'),g('G','f'),g('f','B'),g('B','E'),r['v'].get('B','?')))
    for i in range(0,min(len(out),40),2): print('  '+' || '.join(out[i:i+2]))
