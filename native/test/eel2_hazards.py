#!/usr/bin/env python3
# NULL JSFX - list the JSFX groups written in C order on purpose, "(a * b) / c" or "(a + b) - c"
# (a bracket group, not a call), whose C++ copies must keep that order (native/test/eel2_group.py).
# usage: python3 native/test/eel2_hazards.py FILE.jsfx...
import re, sys
def top_ops(g):
    d=0;ops=set();prev=''
    for i,ch in enumerate(g):
        if ch=='(':d+=1
        elif ch==')':d-=1
        elif d==0 and ch in '+-*/' :
            j=i-1
            while j>=0 and g[j]==' ': j-=1
            if j>=0 and (g[j].isalnum() or g[j] in ')]_.'): ops.add(ch)
    return ops
for f in sys.argv[1:]:
    for n,l in enumerate(open(f),1):
        c=l.split('//')[0]
        for m in re.finditer(r'\(',c):
            s=m.start()
            if s>0 and (c[s-1].isalnum() or c[s-1]=='_'): continue
            d=0;e=None
            for i in range(s,len(c)):
                if c[i]=='(':d+=1
                elif c[i]==')':
                    d-=1
                    if d==0:e=i;break
            if e is None: continue
            g=c[s+1:e];after=c[e+1:].lstrip()
            ops=top_ops(g)
            if (after.startswith('/') and '*' in ops and not ops&{'+','-'}) or (after.startswith('-') and not after.startswith('->') and '+' in ops and '-' not in ops):
                # only a hazard when the group is the left operand of the run (nothing binds tighter before it)
                before=c[:s].rstrip()
                if before.endswith(('*','/')) : continue
                print(f"{f.split('/')[-1]}:{n}: {l.strip()[:140]}")
