#!/usr/bin/env python3
"""The menu symbols are looked up by bisection (src/menu_symbols.c): a name out of order is a button that does nothing."""
import re, sys
n = re.findall(r'^    \{ "([^"]+)", \(void ?\*\)', open('src/menu_symbols.c').read(), re.M)
bad = [(a, b) for a, b in zip(n, n[1:]) if a.encode() >= b.encode()]
print(len(n), 'menu symbols,', 'out of order: %s' % bad if bad else 'in order')
sys.exit(1 if bad or len(n) < 500 else 0)
