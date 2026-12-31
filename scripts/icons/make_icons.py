#!/usr/bin/env python3
"""ICONS: the database (master.pkl: our own list of players) into bin/mods/superswos/icons/icons.bin and the
Living Career's ages (bin/mods/livingcareer/agesicons.bin). Of SWOS's own data it reads the clubs' numbers, names,
divisions and tactics, to put each squad at its club; none of it goes into the files but the names of clubs.
usage: make_icons.py <folder of master.pkl, est.pkl, sheet.xlsx> <data_json/teams>"""
import collections, glob, json, os, pickle, struct, sys, unicodedata
import openpyxl
SRC, TEAMS = sys.argv[1], sys.argv[2]
HERE = os.path.dirname(os.path.abspath(__file__)); BIN = os.path.join(HERE, '..', '..', 'bin', 'mods')
M, CODE, HOME = pickle.load(open(SRC + '/m5.pkl', 'rb'))
est = pickle.load(open(SRC + '/est.pkl', 'rb'))
POS = {'G': 0, 'RB': 1, 'LB': 2, 'D': 3, 'RW': 4, 'LW': 5, 'M': 6, 'A': 7}
ALIAS = {(8,'Crewe'):'CREWE ALEXANDRA',(8,'Man United'):'MANCHESTER UTD',(33,'St Johnstone'):'ST. JOHNSTONE',(8,'Tottenham'):'TOTTENHAM H.',(8,'Man City'):'MANCHESTER CITY',(8,'Leeds'):'LEEDS UNITED',(8,'Newcastle'):'NEWCASTLE UNITED',(8,'Nottingham Forest'):"NOTT'M FOREST",(8,'West Ham'):'WEST HAM UNITED',(8,'Wolves'):'WOLVERHAMPTON W.',(8,'Blackburn'):'BLACKBURN ROVERS',(8,'Derby'):'DERBY COUNTY',(8,'Leicester'):'LEICESTER CITY',(8,'Sheffield Wednesday'):'SHEFFIELD WED.',(8,'Ipswich'):'IPSWICH TOWN',(8,'Stoke'):'STOKE CITY',(8,'West Brom'):'WEST BROMWICH',(8,'Birmingham'):'BIRMINGHAM CITY',(8,'Bolton'):'BOLTON WANDERERS',(8,'Coventry'):'COVENTRY CITY',(8,'Norwich'):'NORWICH CITY',(8,'QPR'):'Q.P.R.',(8,'Preston'):'PRESTON N. END',(8,'Luton'):'LUTON TOWN',(8,'Charlton'):'CHARLTON ATH.',(8,'Hull'):'HULL CITY',(35,'Real Betis'):'BETIS',(35,'Deportivo La Coruna'):'DEP. LA CORUNA',(20,'Inter'):'INTER MILAN',(14,'Borussia Dortmund'):'BOR. DORTMUND',(14,'Stuttgart'):'VFB STUTTGART',(14,'Eintracht Frankfurt'):'EINTR. FRANKFURT',(13,'Paris SG'):'PARIS ST-GERMAIN',(29,'Porto'):'FC PORTO',(29,'Vitoria Guimaraes'):'VIT. GUIMARAES',(43,'Argentinos Juniors'):'ARGENTINOS JNRS.',(71,'Nacional Uruguay'):'NACIONAL',(49,'Atletico Nacional'):'ATL. NACIONAL',(48,'Universidad de Chile'):'UNIV. DE CHILE',(41,'Red Star Belgrade'):"RED STAR B'GRADE",(41,'Partizan'):"PARTIZAN B'GRADE",(16,'MTK Budapest'):'MTK',(16,'Ujpest'):'UJPESTI TE',(30,'Universitatea Craiova'):'UNIV. CRAIOVA',(39,'Shakhtar Donetsk'):'SHAKHTYOR',(78,'Slovan Bratislava'):"SLOVAN BR'SLAVA",(1,'Salzburg'):'SV SALZBURG',(27,'Valerenga'):'VIF FOTBALL',(4,'Dinamo Zagreb'):'CROATIA ZAGREB',(18,'St Patricks Athletic'):"ST. PATRICK'S",(73,'DC United'):'WASHINGTON DC',(73,'New York MetroStars'):'NY-NJ METROSTARS',(73,'Columbus Crew'):'COLOMBUS CREW',(55,'Kashima Antlers'):'KOSHAMA INTLERS',(55,'Urawa Reds'):'URAWA RODS',(55,'Verdy Kawasaki'):'VIRDY KEWISAKI',(55,'Yokohama Marinos'):'YAKUHEMA MERUNOS',(55,'Jubilo Iwata'):'JOBALO OWATA',(55,'Nagoya Grampus'):'NEGUYA GREMPAS',(69,'Mamelodi Sundowns'):'MAMELODI SUNDOWN',(50,'Barcelona Ecuador'):'BARCELONA',(50,'Emelec'):'CS EMELEC',(44,'Marconi Fairfield'):'MARCONI FAIRFIED',(60,'Club America'):'AMERICA',(60,'Guadalajara'):'CLUB GUADALAJARA',(60,'Pumas UNAM'):'UNAM',(17,'KR Reykjavik'):'KR',(17,'IA Akranes'):'IA',(60,'Monterrey'):'CLUB MONTERREY',(60,'Tigres'):'UN LEON',(55,'Gamba Osaka'):'GIMBA OSOKA',(48,'Universidad Catolica'):'UNIV. CATOLICA',(34,'Olimpija Ljubljana'):"OLIMPIJA L'JANA",(2,'KAA Gent'):'GENT',(14,'Karlsruher SC'):'KARLSRUHE',(60,'Santos Laguna'):'CLUB SANTOS',(60,'Necaxa'):'CLUB NECAXA',(60,'Atlas'):'CLUB ATLAS',(55,'Shimizu S-Pulse'):'SHUMUZA S-PALSE',(55,'Sanfrecce Hiroshima'):'SON HIROSHIMA',(60,'Morelia'):'ATLETICO MORELIA',(60,'Puebla'):'CLUB PUEBLA',(60,'Tecos UAG'):'UA GUADALAJARA',(60,'Veracruz'):'VERA CRUZ',(73,'New England Revolution'):'NEW ENGLAND REV.',(55,'Kashiwa Reysol'):'KOSHIMA ROYSIL',(55,'Cerezo Osaka'):'CARAZO OSIKA',(55,'Yokohama Flugels'):'YUKUHEMA FLAGILS',(55,'FC Tokyo'):'TOKYO GUS',(50,'El Nacional'):'DEP. EL NACIONAL'}
def norm(s): return unicodedata.normalize('NFKD', s.replace('ø', 'o')).encode('ascii', 'ignore').decode().upper().strip()

# ---- names: one of each
seen = {}
for m in sorted(M, key=lambda m: -m['rat']):
    n = norm(m['name'])
    while n in seen: n += '.'
    assert len(n) <= 22, n
    seen[n] = m; m['N'] = n

# ---- skin and hair: the databases' where they have him, else his country's and faces.txt's (0 dark hair, 1 fair, 2 black)
hand = {}
for l in open(HERE + '/faces.txt'):
    if '|' in l:
        k, names = l.strip().split('|')
        for x in names.split(','): hand[norm(x)] = int(k)
used = set()
AFRICA = set('NIG CON CMR CIV GHA SEN JAM ZAI MLI GUI ZIM ZAM ANG LIB GAM SIE BFS TOG BEN GAB CHD CTA RWA BUR UGA KEN TAN MOZ NAM BOT LES SWA MLW ETH SUD SSD TRI HAI BAR GRN SUR CUW GLP MTQ GUF CPV GNB EQG NER MTN MAD SKN LCA SVC ATG BER BHM SOM ERI DJI STP COM'.split())
for m in M:
    if m['N'] in hand: m['face'] = hand[m['N']]; used.add(m['N'])
    elif m['rec']: m['face'] = collections.Counter(r[6] for r in m['rec']).most_common(1)[0][0]
    else:
        c = CODE[m['n']]
        m['face'] = 2 if c in AFRICA else 0
        fair = {'ISL': 6, 'SWE': 3, 'NOR': 3, 'DEN': 3, 'FIN': 3, 'HOL': 3, 'GER': 3, 'BEL': 2, 'ENG': 2, 'AUS': 2, 'POL': 2, 'AUT': 2, 'WAL': 1, 'SCO': 1, 'IRL': 1, 'TCH': 1, 'SUI': 2}.get(c, 0)
        if m['face'] == 0 and sum(map(ord, m['N'])) * 7 % 10 < fair: m['face'] = 1
print('faces.txt names not in the list:', sorted(set(hand) - used))

# ---- the clubs
C, order = {}, {}
for f in glob.glob(TEAMS + '/*.json'):
    if os.path.basename(f) in ('EUROCUP.json', 'EUROCWC.json', 'UEFACUP.json', 'CUSTOM.json'): continue
    for t in json.load(open(f)).get('teams', []):
        C[(t['team']['country_number'], t['team']['team_ordinal'])] = t
at = {(k[0], t['team']['team_name'].strip()): k for k, t in C.items()}
game = {(e[0 + 1] if isinstance(e[0], str) else e[0], e[3]): e[2] for e in est}
clubs = collections.OrderedDict()
for m in M: clubs.setdefault((m['f'], m['club']), []).append(m)
def key(c): return at[(c[0], (ALIAS.get(c) or game.get(c) or c[1].upper()).strip())]
rows = list(openpyxl.load_workbook(SRC + '/sheet170.xlsx', read_only=True)['Leagues'].iter_rows(values_only=True))[1:]
place = {}
nameAt = collections.defaultdict(list)
for c in clubs: nameAt[c[1]].append(c)
import re
leagues = collections.OrderedDict()
for r in rows: leagues.setdefault(r[0], []).append(r[3])
new = {}
for country, names in leagues.items():
    f = collections.Counter(c[0] for n in names for c in nameAt[n]).most_common(1)[0][0]
    ks = [key((f, n)) for n in names]
    assert len(set(ks)) == len(ks) == sum(1 for k in C if k[0] == f), (country, len(ks), sum(1 for k in C if k[0] == f))
    old = sorted(C[k]['team']['league'] for k in ks)
    for k, l in zip(ks, old): new[k] = l
print('clubs', len(clubs), 'up or down', sum(1 for k in new if new[k] != C[k]['team']['league']))

NEAR = {0: [0], 1: [1, 3, 2, 4, 6], 2: [2, 3, 1, 5, 6], 3: [3, 1, 2, 6], 4: [4, 6, 5, 7, 1], 5: [5, 6, 4, 7, 2], 6: [6, 4, 5, 3, 7], 7: [7, 5, 4, 6]}
def line(men, want):
    """the sixteen into the places the club's tactics have (`want`: a position each)"""
    left, out = sorted(men, key=lambda m: -m['rat']), [None] * 16
    for rnd in range(5):
        for i, w in enumerate(want):
            if out[i] is None and rnd < len(NEAR[w]):
                for m in left:
                    if POS[m['pos']] == NEAR[w][rnd]:
                        out[i] = m; left.remove(m); break
    for i in range(16):
        if out[i] is None: out[i] = left.pop(0)
    return out
def man(m, starter):
    s = [v | 8 if i in m['st'][:3] and v else v for i, v in enumerate(m['sk'])]
    if POS[m['pos']] == 0: s = [0] * 7
    return struct.pack('<23sBB4BBBB', m['N'].encode(), m['n'] & 255, POS[m['pos']] << 5 | m['face'] << 3,
                       s[0], s[1] << 4 | s[2], s[3] << 4 | s[4], s[5] << 4 | s[6], m['rat'],
                       max(m['pot'], m['rat']), m['age'] if starter else 16 if m.get('wk') else 0)
def template(t):
    ps = t['players']
    return [ps[i]['position'] for i in t['team']['player_numbers']]
out, n = [], 0
for c, men in clubs.items():
    k = key(c); t = C[k]
    st = line([m for m in men if m['sq'] == 'Starts'], template(t))
    yo = [m for m in men if m['sq'] != 'Starts']
    out.append((k, t['team']['team_name'], new.get(k, t['team']['league']), [man(m, 1) for m in st] + [man(m, 0) for m in yo]))
# ---- the national teams: the best of each country, place by place
bynat = collections.defaultdict(list)
for m in M: bynat[m['n']].append(m)
full = part = 0
nats = []
OTHER = {'IRAN': 'IRN', 'IRAQ': 'IRA', 'HONG KONG': 'HKG', 'INDONESIA': 'IDN', 'INDIA': 'IND', 'CHINA': 'CHI', 'BAHRAIN': 'BHR', 'SAUDI ARABIA': 'SAU', 'TAIWAN': 'TAI'}     # (96/97 has two countries under one code)
for k, t in sorted(C.items()):
    if not 80 <= k[0] <= 85: continue
    nat = collections.Counter(p['nationality'] for p in t['players']).most_common(1)[0][0] & 255
    if t['team']['team_name'].strip() in OTHER: nat = CODE.index(OTHER[t['team']['team_name'].strip()])
    want, men = template(t), sorted(bynat[nat], key=lambda m: (-m['rat'], m['sq'] != 'Starts'))
    sq = []
    for w in want:                                  # (a country without a man for a place keeps 96/97's there)
        m = next((m for m in men if POS[m['pos']] == w and m not in sq), None)
        sq.append(m)
    have = sum(m is not None for m in sq); full += have == 16; part += 0 < have < 16
    nats.append((t['team']['team_name'], CODE[nat], have))
    # the eleven's better men start
    for i in range(11):
        for j in range(11, 16):
            if want[i] == want[j] and sq[i] and sq[j] and sq[j]['rat'] > sq[i]['rat']: sq[i], sq[j] = sq[j], sq[i]
    if have: out.append((k, t['team']['team_name'], t['team']['league'], [man(m, 1 if m['sq'] == 'Starts' else 0) if m else b'\0' * 32 for m in sq]))
print('national teams', len(nats), 'whole', full, 'in part', part)
print([x for x in nats if x[2] < 16])
out.sort(key=lambda x: x[0])
b = b'ICN1' + struct.pack('<I', len(out))
for k, name, league, men in out:
    b += struct.pack('<BB17sBH', k[0], k[1], name.encode('latin1')[:16], league, len(men)) + b''.join(men)
os.makedirs(BIN + '/superswos/icons', exist_ok=True)
open(BIN + '/superswos/icons/icons.bin', 'wb').write(b)
# ---- ages: 96/97's for the clubs that keep their men, ours over them
def fnv(h, d):
    for x in d: h = ((h ^ x) * 16777619) & 0xffffffff
    return h
A = {}
raw = open(BIN + '/livingcareer/ages9697.bin', 'rb').read()
for i in range(struct.unpack('<I', raw[4:8])[0]):
    h, a, p = struct.unpack('<IBB', raw[8 + i * 6:14 + i * 6]); A[h] = (a, p)
for m in M:
    if m['sq'] == 'Starts': age = m['age']
    else: age = m['age'] or 24                      # (a list's man in a national team: in his best years)
    h = fnv(fnv(2166136261, m['N'].encode()[:23]), bytes([0, m['n'] & 255, POS[m['pos']], m['rat']]))
    A[h] = (age, max(m['pot'], m['rat']))
open(BIN + '/livingcareer/agesicons.bin', 'wb').write(b'LCA2' + struct.pack('<I', len(A)) + b''.join(struct.pack('<IBB', h, *A[h]) for h in sorted(A)))
print(len(b), 'bytes,', len(A), 'ages')

# ---- hair and light brown skin: the other worlds' lists where the man is in ours, and looks.txt's
looks, count, missing = {}, collections.Counter(), []
for w in ('9697', '8485', '2627'):
    for l in open(BIN + '/livingcareer/looks%s.txt' % w):
        k = l.strip().split('|')
        if len(k) >= 4 and not l.startswith('#') and k[0] in seen and seen[k[0]]['n'] & 255 == int(k[1]) & 255: looks[k[0]] = [k[2], k[3]]
for l in open(HERE + '/looks.txt'):
    if '|' not in l: continue
    what, names = l.strip().split('|')
    for x in names.split(','):
        n = norm(x)
        if n not in seen: missing.append(n); continue
        v = looks.setdefault(n, ['-', '-'])
        if what == 'brown': v[0] = 'brown'
        else: v[1] = what
print('looks', len(looks), 'not in the list:', missing)
open(BIN + '/livingcareer/looksicons.txt', 'w').write(''.join('%s|%d|%s|%s\n' % (n, seen[n]['n'], *v) for n, v in sorted(looks.items())))
