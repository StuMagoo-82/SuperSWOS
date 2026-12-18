#!/usr/bin/env python3
"""make_ages.py -- bin/mods/livingcareer/ages2627.bin from Career+'s roster ages.

  make_ages.py <Career+ modern_rosters.r02> <world 2627 teams folder> <out>

Ages: OpenSWOS Career+ (benefactorr, GPL-3.0-or-later), matched by player uuid, else club and
name, else name and nationality. Career+ gives 25 where it does not know: a club with far more
25s than football has gets most of them redrawn from the known ages (the same draw every run).
Out: "LCA1", u32 count, then {u32 hash, u8 age} sorted by hash -- fnv1a of name, nationality,
position and price (src/living_career.c age_key). An age is the player's at 1 July 2026.
"""
import collections, glob, json, os, struct, sys
roster, teams, out = sys.argv[1:4]

def fnv(b):
    h = 2166136261
    for c in b: h = ((h ^ c) * 16777619) & 0xffffffff
    return h

b = open(roster, 'rb').read(); assert b[:7] == b'SW27R07'; p = 12
rows = []
for i in range(struct.unpack('<I', b[8:12])[0]):
    p += 37; hdr = b[p:p+76]; p += 76; n, = struct.unpack('<I', b[p:p+4]); p += 4
    club = []
    for k in range(n):
        uid = b[p:p+37].split(b'\0')[0].decode(); pl = b[p+37:p+75]; age = b[p+75]; p += 77
        club.append([hdr[0], hdr[1], uid, pl[3:26].split(b'\0')[0].decode('latin1').strip(), pl[0], age])
    p += 1 + 16*37
    rows.append(club)
known = [r[5] for c in rows for r in c if r[5] != 25]
rate25 = (sum(a in (24, 26) for a in known) / 2) / len(known)
known += [25] * round(rate25 * len(known))
known = sorted(known); redrawn = 0
for c in rows:
    n25 = sum(r[5] == 25 for r in c)
    if not n25: continue
    filler = max(0.0, (n25 - max(1.5, rate25 * len(c) * 1.5)) / n25)
    for r in c:
        if r[5] != 25: continue
        h = fnv((r[3] + '|%d|%d|%d' % (r[0], r[1], r[4])).encode('latin1'))
        if (h & 0xffff) / 65536 < filler:
            r[5] = known[(h >> 16) * len(known) >> 16]; redrawn += 1
by_id = {r[2]: r[5] for c in rows for r in c}
by_club = collections.defaultdict(set); by_nat = collections.defaultdict(set)
for c in rows:
    for r in c: by_club[r[0], r[1], r[3]].add(r[5]); by_nat[r[3], r[4]].add(r[5])
ages, how = {}, collections.Counter()
for f in sorted(glob.glob(teams + '/*.json')):
    for t in json.load(open(f))['teams']:
        T = t['team']
        for q in t['players'] + t.get('extra_players', []):
            name = q['player_name'].strip()
            if not name: continue
            a = None
            if q.get('born'): a = 2026 - q['born']; how['born'] += 1
            elif q.get('uuid') in by_id: a = by_id[q['uuid']]; how['uuid'] += 1
            else:
                for kind, s in (('club', by_club.get((T['country_number'], T['team_ordinal'], name), ())),
                                ('nation', by_nat.get((name, q['nationality']), ()))):
                    if len(s) == 1: a = next(iter(s)); how[kind] += 1; break
            if a is None: how['none'] += 1; continue
            nat = q['nationality'] & 0xff
            ages[fnv(name.encode('latin1') + bytes((0, nat, q['position'], q['price'] & 0xff)))] = max(15, min(45, a))
# ... and by name and nation alone (position and price 255), where that says one age: newer data
some = collections.defaultdict(set)
for f in glob.glob(teams + '/*.json'):
    for t in json.load(open(f))['teams']:
        for q in t['team'].get('players', []) + t.get('players', []) + t.get('extra_players', []):
            n = q['player_name'].strip().encode('latin1'); nat = q['nationality'] & 0xff
            a = ages.get(fnv(n + bytes((0, nat, q['position'], q['price'] & 0xff))))
            if n and a: some[n, nat].add(a)
for (n, nat), s in some.items():
    if len(s) == 1: ages[fnv(n + bytes((0, nat, 255, 255)))] = next(iter(s))
open(out, 'wb').write(b'LCA1' + struct.pack('<I', len(ages)) + b''.join(struct.pack('<IB', h, a) for h, a in sorted(ages.items())))
print('redrawn', redrawn, dict(how), 'written', len(ages)); c = collections.Counter(ages.values()); print(sorted(c.items()))
