#!/usr/bin/env python3
"""The national teams' ranking a World 2026-27 career starts from, into src/internationals_data.c.

    python3 tools/livingcareer/nations.py

nations.csv: FIFA's men's ranking (name, confederation 0-5, points), a line per team. The table keeps each team's file and
name in the world, line by line in the same order; this puts the csv's confederations and points beside them. By Stu Magoo
Games, GPL-3.0-or-later."""
import csv, os, re

here = os.path.dirname(os.path.abspath(__file__))
path = os.path.join(here, "..", "..", "src", "internationals_data.c")
rows = list(csv.reader(open(os.path.join(here, "nations.csv"), encoding="utf-8")))
out, i = [], 0
for line in open(path, encoding="utf-8"):
    m = re.match(r'    \{ ("[^"]*"), (\d+), \d, \d+ \},$', line.rstrip("\n"))
    if m:
        _, conf, points = rows[i]
        line = "    { %s, %s, %s, %d },\n" % (m[1], m[2], conf, round(float(points) * 100))
        i += 1
    out.append(line)
assert i == len(rows), (i, len(rows))
open(path, "w", encoding="utf-8").writelines(out)
