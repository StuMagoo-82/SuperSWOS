#!/usr/bin/env python3
"""bin/data_json/superswos/poland.json: Poland's 1 Liga and 2 Liga for SuperSWOS careers (src/superswos_poland.c).

    python3 -I tools/superswos/poland.py <the installed World 2026-27's data_json/worlds/2627 folder>

Names, positions and nations: poland_squads.txt. Skills are our own estimate: from the club's standing and whether it is one
of its best, a price, and then the skills of players of that price and position elsewhere in the world. Places the lists do not
fill get invented youngsters (written to the log). By Stu Magoo Games, GPL-3.0-or-later."""
import glob, json, os, random, sys, uuid
here = os.path.dirname(os.path.abspath(__file__)); world = sys.argv[1]
rnd = random.Random(2627)
SKILLS = "passing velocity heading tackling control speed finishing".split()
PLACES = [0, 1, 2, 3, 3, 4, 5, 6, 6, 7, 7, 0, 3, 6, 7, 6]
pool = {}; used = set()
for f in sorted(glob.glob(world + "/teams/*.json")):
    for t in json.load(open(f, encoding="utf-8")).get("teams", []):
        for p in t["players"]:
            pool.setdefault((p["position"], p["price"]), []).append([p[k] for k in SKILLS]); used.add(p["player_name"])
nat = {}
names = {80: "EUROPE", 81: "AFRICA", 82: "SOUTH_AMERICA", 83: "NORTH_AMERICA", 84: "ASIA", 85: "OCEANIA"}
files = {k: json.load(open(f"{world}/teams/{v}.json", encoding="utf-8"))["teams"] for k, v in names.items()}
for r in json.load(open(world + "/competitions/national_teams.json"))["records"]:
    nat[files[r["country"]][r["ordinal"]]["team"]["team_name"]] = r["nationality"]
FIRST = "ADAM BARTOSZ DAWID FILIP HUBERT IGOR JAKUB JAN KACPER KAMIL KAROL MACIEJ MATEUSZ MICHAL MIKOLAJ OSKAR PATRYK PIOTR SZYMON WIKTOR".split()
LAST = ("BARAN BIELAK CHMIEL CYGAN DUDA GAJDA GORSKI GRABARZ JANIK JAROSZ KALETA KANIA KOWALIK KOZAK KRUPA KUBIAK LASKA LIPSKI MADEJ MAZUREK "
        "MROZEK OLSZOWY PAJAK PIETRZYK POLAK ROGALSKI RYBAK SIKORSKI SOBCZYK STASIAK SZULC TOMALA TRACZ URBANIAK WALCZAK WILK WOJTAS ZAJAC ZARZYCKI ZIEBA").split()

def player(name, nation, pos, price, n):
    price = max(0, min(30, price))
    d = 0
    while (pos, price + d) not in pool and (pos, price - d) not in pool: d += 1
    got = rnd.choice(pool.get((pos, price + d)) or pool[pos, price - d]); price = price + d if (pos, price + d) in pool else price - d
    dark = nation in ("NIGERIA GAMBIA SENEGAL CONGO CAMEROON".split() + ["IVORY COAST", "BURKINA FASO", "GUINEA-BISSAU"])
    return {"uuid": str(uuid.uuid5(uuid.NAMESPACE_URL, "superswos/poland/%s/%d" % (name, n))), "nationality": nat[nation], "cached_match_value": 0,
            "shirt_number": n + 1, "player_name": name, "position": pos, "face": 2 if dark else rnd.choice((0, 0, 0, 1)) if nation != "JAPAN" else 0, "flags": 0,
            "cards": 0, "injury": 0, "status_bucket": 0, **dict(zip(SKILLS, got)), "price": price, "goal_stats": [0] * 4, "form": 0}

clubs, cur = [], None
for line in open(here + "/poland_squads.txt", encoding="utf-8"):
    line = line.strip()
    if not line or line[0] == "#": continue
    if line[0] == "=":
        cur = [x.strip() for x in line[1:].split("|")] + [[]]; clubs.append(cur); continue
    for x in line.split(";"):
        x, _, nation = x.partition(","); k, name = x.strip().split(" ", 1)
        cur[-1].append((k, name.rstrip("*"), nation.strip() or "POLAND", name.endswith("*")))
clubs.sort(key=lambda c: int(c[1]))                         # (the divisions in order; the clubs as listed)
out, invented, total = [], 0, 0
for o, (name, div, rank, kit, second, coach, squad) in enumerate(clubs):
    div, rank = int(div), int(rank); assert len(name) <= 16, name
    base = 8.5 - (rank - 1) * .2 if div == 1 else 5.5 - (rank - 1) * .2
    left = list(squad)
    def take(kinds):
        for k in kinds:
            for q in left:
                if q[0] == k: left.remove(q); return q
    team = []
    for i, pos in enumerate(PLACES):
        q = take({0: "G", 1: "R", 2: "LD", 3: "DRL", 4: "W", 5: "W", 6: "MW", 7: "F"}[pos]) or (take("W") if pos == 7 else take("M") if pos in (4, 5) else None)
        total += 1
        if not q:
            invented += 1
            while True:
                who = rnd.choice(FIRST) + " " + rnd.choice(LAST)
                if who not in used: break
            q = (0, who, "POLAND", False); extra = -3
        else: extra = 0
        used.add(q[1]); assert len(q[1]) <= 22, q[1]
        price = round(base + extra + (4 if q[3] else 0) + (1 if i < 11 else -1.5) + rnd.uniform(-1.5, 1.5))
        team.append(player(q[1], q[2], pos, price, i))
    s, b = [int(x) for x in kit.split()], int(second)
    T = {"country_number": 28, "team_ordinal": 18 + o, "global_team_number": 0, "team_controls": 0, "team_name": name, "writes_zero_here": 0,
         "and_with_0xfe": 0, "tactics": 0, "league": div, "primary_shirt_type": s[0], "primary_stripes_color": s[1] if s[0] else s[2], "primary_basic_color": s[2],
         "primary_shorts_color": s[3], "primary_socks_color": s[4], "secondary_shirt_type": 0, "secondary_stripes_color": b, "secondary_basic_color": b,
         "secondary_shorts_color": b, "secondary_socks_color": b, "coach_name": coach, "player_values_dirty": 0,
         "player_numbers": [0, 1, 3, 4, 2, 5, 7, 8, 6, 9, 10, 11, 12, 13, 15, 14]}
    out.append({"uuid": str(uuid.uuid5(uuid.NAMESPACE_URL, "superswos/poland/" + name)), "team": T, "players": team})
dst = here + "/../../bin/data_json/superswos"; os.makedirs(dst, exist_ok=True)
json.dump({"type": "superswos_clubs", "country": 28, "teams": out}, open(dst + "/poland.json", "w", encoding="utf-8"), separators=(",", ":"))
for t in out: print(t["team"]["team_ordinal"], t["team"]["team_name"], t["team"]["league"], round(sum(p["price"] for p in t["players"]) / 16, 1))
print(len(out), "clubs,", total, "players,", invented, "invented")
