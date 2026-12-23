#!/bin/bash
# start_test.sh <SuperSWOS.app> -- it starts, opens its window and gets as far as it can with no copy of the original
# game here: to "no game data".
set -uo pipefail
APP=$1; export HOME=$(mktemp -d)
"$APP/Contents/MacOS/SWOS" > "$HOME/out.txt" 2>&1 & PID=$!
OK=0
for _ in $(seq 60); do
    sleep 1
    grep -rqs "no game data" "$HOME" && { OK=1; break; }
    kill -0 $PID 2>/dev/null || break
done
kill $PID 2>/dev/null
find "$HOME" -type f \( -name "*.log" -o -name out.txt \) -exec cat {} \;
echo "--- $(uname -m): $([ $OK = 1 ] && echo STARTED || echo "DID NOT START")"
[ $OK = 1 ]
