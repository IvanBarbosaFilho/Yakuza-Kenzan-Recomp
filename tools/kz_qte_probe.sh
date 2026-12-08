#!/usr/bin/env bash
# (Kenzan) QTE probe session: the game with the probe module (tools/cheats/build_lift.sh en 60 qp, lifted with
# PPU_HOOK_FILE=work/qte_probe_hooks.txt) and KZ_QTE_PROBE (port/cheats.cpp): the hooked functions' calls and
# the player's presses go to the log; F7 marks a moment. When the game closes, the log is kept in
# work/probe/qte-<time>/.
#
#     tools/kz_qte_probe.sh
set -u
D=$(cd "$(dirname "$0")/.." && pwd)
cd "$D"
# KZ_PROBE=qp2 (default): the module lifted with work/qte_probe2_addrs.txt, hooks/options in work/qte_probe2_hooks.txt
# KZ_PROBE=qp: the first one (the UI unit, + the instrumented module when built)
V=${KZ_PROBE:-qp2}
M=$D/work/build/module_en60$V/libInfamous2Game.so
H=$D/work/qte_probe_hooks.txt; [ "$V" = qp2 ] && H=$D/work/qte_probe2_hooks.txt
[ -f "$M" ] || { echo "no probe module ($M): build it first"; exit 1; }
out=$D/work/probe/qte-$(date +%Y%m%d-%H%M%S)
mkdir -p "$out"
# the instrumented module (build_module.py --pgo gen, work/build/m60pgo): F7 also writes the call counters
# at the mark and 3 s later (tools/kz_probe_counts.py)
P=$D/work/build/m60pgo/libInfamous2Game.so
if [ "$V" = qp ] && [ -f "$P" ]; then M=$P; export LLVM_PROFILE_FILE=$out/cur.profraw; echo "instrumented module: call counters at each F7"; fi
KZ_FPS=60 PS3_GAME_MODULE=$M KZ_QTE_PROBE=$H ./run.sh "$@"
cp work/logs/last_run_err.txt "$out/game_err.txt"; cp work/logs/last_run_out.txt "$out/game_out.txt"
echo "counters: $(ls "$out"/mark*_?.profraw 2>/dev/null | wc -l) files"
echo "probe session saved in $out ($(grep -c '\[qp\]' "$out/game_err.txt") probe lines, $(grep -c '\[qp\] [0-9]* mark' "$out/game_err.txt") marks)"
