#!/usr/bin/env python3
"""move_ages.py -- ages2627.bin brought up to newer world data.

  move_ages.py <old ages2627.bin> <the teams folder it was made for> <the new teams folder> <out>

A player keeps his age by his uuid, else by name and club, else by name and nation where that says one age, else by
name and position at the nation's. HAND: the known names that is not enough for (their ages at 1 July 2026).
Writes the rows of the new data, the old data's beside them (a player whose copy has not been updated), and the
by-name rows of both (position and price 255: src/living_career.c age_known)."""
import collections, glob, json, struct, sys
old, oldT, newT, out = sys.argv[1:5]
HAND = {'JOAO PEDRO|CHELSEA': 24, 'RAPHINHA|BARCELONA': 29, 'LUIS DIAZ|BAYERN MUNICH': 29, 'LUIS DIAZ|COLOMBIA': 29, 'RODRI|BARCELONA': 30,
        'GABRIEL MAGALHAES|*': 28, 'GABRIEL|ARSENAL': 28, 'SON HEUNG-MIN|*': 33, 'ESTEVAO|CHELSEA': 19, 'ESTEVAO|BRAZIL': 19,
        'RAYAN|BOURNEMOUTH': 19, 'RAYAN|BRAZIL': 19, 'JOSE MANUEL LOPEZ|*': 25, 'ROMULO|LEIPZIG': 24, 'BARIS YILMAZ|TURKIYE': 26,
        'LEE KANG-IN|*': 25, 'ELI JUNIOR KROUPI|*': 20, 'PEDRO|FLAMENGO': 29, 'ANTONY|BETIS': 26, 'OUMAR SOLET|*': 26,
        'MARQUINHOS|PARIS-SG': 32, 'MARQUINHOS|BRAZIL': 32, 'KOSTAS TSIMIKAS|*': 30, 'HAKON HARALDSSON|*': 23, 'ANDY ROBERTSON|*': 32,
        'KIM MIN-JAE|*': 29, 'KENDRY PAEZ|*': 19, 'JAN PAUL VAN HECKE|*': 26, 'LADISLAV KREJCI|*': 27, 'YEHOR YARMOLYUK|*': 22,
        'REECE JAMES|CHELSEA': 26, 'REECE JAMES|ENGLAND': 26, "IGOR JESUS|NOTT'M FOREST": 25}

def fnv(b, h=2166136261):
    for c in b: h = ((h ^ c) * 16777619) & 0xffffffff
    return h
def players(folder):
    for f in sorted(glob.glob(folder + '/*.json')):
        for t in json.load(open(f))['teams']:
            for q in t['players'] + t.get('extra_players', []):
                n = q['player_name'].strip()
                if n: yield n, q['nationality'] & 255, q['position'], q['price'] & 255, q.get('uuid'), t['team']['team_name'], t['team']['country_number']
key = lambda n, nat, pos, price: fnv(n.encode('latin1') + bytes((0, nat, pos, price)))
b = open(old, 'rb').read(); count, = struct.unpack('<I', b[4:8]); A = dict(struct.iter_unpack('<IB', b[8:8 + 5 * count]))
byId, byClub, byNat, byPos = {}, collections.defaultdict(set), collections.defaultdict(set), collections.defaultdict(set)
rows = {}
for n, nat, pos, price, u, club, c in players(oldT):
    a = A.get(key(n, nat, pos, price))
    if a:
        rows[key(n, nat, pos, price)] = a
        byId[u] = a; byClub[n, club, c].add(a); byNat[n, nat].add(a); byPos[n, nat, pos].add(a)
how = collections.Counter(); one = collections.defaultdict(set); left = []
for n, nat, pos, price, u, club, c in players(newT):
    a = HAND.get(n + '|' + club) or HAND.get(n + '|*'); k = 'hand'
    if not a and u in byId: a, k = byId[u], 'uuid'
    for kind, s in (('club', byClub.get((n, club, c), ())), ('nation', byNat.get((n, nat), ())), ('position', byPos.get((n, nat, pos), ()))):
        if not a and len(s) == 1: a, k = next(iter(s)), kind
    if a: rows[key(n, nat, pos, price)] = a; one[n, nat].add(a)
    else: k = 'none'; left.append((price, n, club))
    how[k] += 1
for (n, nat), s in list(byNat.items()) + list(one.items()):
    if len(s) == 1: rows.setdefault(key(n, nat, 255, 255), next(iter(s)))
open(out, 'wb').write(b'LCA1' + struct.pack('<I', len(rows)) + b''.join(struct.pack('<IB', h, a) for h, a in sorted(rows.items())))
print(dict(how), 'rows', len(rows)); print(sorted(left, reverse=True)[:25])
print(collections.Counter(x[2] for x in left).most_common(8))
