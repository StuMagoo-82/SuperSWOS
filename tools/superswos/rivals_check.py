#!/usr/bin/env python3
"""Derby Days' rivals.txt against the worlds' team names: which lines a world has, which no world has.
   rivals_check.py <a python file that makes T = {world: {file: {name: ...}}}>"""
import sys, collections
exec(open(sys.argv[1]).read())
n = collections.Counter(); per = collections.defaultdict(collections.Counter); big = collections.Counter()
for no, l in enumerate(open('bin/mods/derbydays/rivals.txt'), 1):
    if l.startswith('#') or not l.strip(): continue
    files, a, b, size, title = l.rstrip('\n').split('|'); hit = 0
    assert len(title) <= 24 and size in '12', l
    for w in T:
        for f in files.split(','):
            t = T[w].get(f, {})
            x = [s for s in a.split('/') if s in t]; y = [s for s in b.split('/') if s in t]
            if len(x) > 1 or len(y) > 1: print('two spellings in', w, l.strip(), x, y)
            if x and y:
                n[w] += 1; hit = 1; big[w] += size == '2'
                per[w][f, x[0]] += 1; per[w][f, y[0]] += 1
    if not hit: print('in no world:', no, l.strip())
print('derbies', dict(n), 'big', dict(big))
for w in T: print(w, 'most', per[w].most_common(6))
