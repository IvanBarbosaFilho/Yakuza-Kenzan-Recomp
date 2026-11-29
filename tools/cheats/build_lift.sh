#!/usr/bin/env bash
# Lift and build one game module with the cheats (tools/cheats/patches_<lang>.txt as PPU_PATCH_FILE).
#   tools/cheats/build_lift.sh <en|jp> <30|60|120> [out suffix]
# The executables, functions lists and imports are the ones the release modules were lifted from
# (/mnt/SSD/PS3/kenzan-lle/lift: en60/, en120/, jp60/, jp120/, out_en/, out_jp/). Output:
#   lift/recompiled_<lang><fps><suffix>/   the lifted C++
#   work/build/module_<lang><fps><suffix>/libInfamous2Game.so
# Nothing is installed: copy the module over work/[jp/]build/libInfamous2Game[_<fps>].so yourself.
set -euo pipefail
lang=$1; fps=$2; sfx=${3:-ch}
K=$(cd "$(dirname "$0")/../.." && pwd)
L=${KZ_LIFT_DIR:-/mnt/SSD/PS3/kenzan-lle/lift}
PY=${PY:-python3}   # with PyYAML
FLAGS="PPU_NV_LOCALS=1 PPU_MM=1 PPU_DRAIN_ELIDE=1 PPU_SO_ZERO=1 PPU_VMX_SSE=1 PPU_FP_ONE_NAN=1 PPU_VMX_FAST=1 PPU_ST_LEAN=1 PPU_XTAIL=1 PPU_XINLINE=1 PPU_TLS_CONSTINIT=1 PPU_VMX_CLEAN=1 PPU_VMX_INT=1 PPU_FP_SINGLE=1 PPU_FP_CVT=1 PPU_ST_PMAP=1 PPU_MOVBE=1 PPU_TOC_FOLD=1 PPU_LEAN_MEM=1 PPU_DRAIN_NONE=1 PPU_ICALL_INLINE=1"
case $lang in
  en) base=$K/work/EBOOT.elf; out=$L/out_en ;;
  jp) base=$K/work/EBOOT_jp.elf; out=$L/out_jp ;;
  *) echo "lang: en or jp"; exit 1 ;;
esac
if [ "$fps" = 30 ]; then E=$base; F=$out/EBOOT.functions.json; CE=b2f730
else E=$L/$lang$fps/EBOOT.elf; F=$L/$lang$fps/EBOOT.functions.json; CE=c10000; fi
R=$L/recompiled_$lang$fps$sfx
log=$K/work/logs/ppu_lifter_$lang$fps$sfx.log
rm -rf "$R"
s=$(date +%s)
env PPU_PATCH_FILE=$K/tools/cheats/patches_$lang.txt PPU_DETOUR_CAVES=0xbf0000-0xc10000 $FLAGS \
  nice -n 19 $PY $K/engine/tools/ppu_lifter.py "$E" --functions "$F" --hle-stubs $out/EBOOT.imports.json \
  --code-end 0xc10000 --max-chunk-lines 150000 --jobs ${JOBS:-10} --output "$R/" > "$log" 2>&1 \
  || { tail -20 "$log"; exit 1; }
$PY -I $K/tools/fix_r1_return.py "$R" | tail -1
echo "lift $lang$fps$sfx: $(( $(date +%s)-s ))s, $(grep -o '[0-9]* functions lifted' $log), $(grep -m1 'jump tables:' $log)"
a=$($PY -I $K/tools/check_jumptables.py "$E" "$R" "$F" $CE | tail -1); echo "audit: $a"
case "$a" in *"; 0 with uncovered"*) ;; *) echo "AUDIT FAILED"; exit 1;; esac
n=$(grep -c "g_ppu_patch\[" "$R"/ppu_recomp_*.cpp | awk -F: '{s+=$2} END {print s}')
echo "lines with a cheat switch: $n"
P=$K/work/port_$lang$fps$sfx; mkdir -p "$P"
for f in "$K"/work/port60/*; do ln -sfn "$(readlink -f "$f")" "$P/$(basename "$f")"; done
ln -sfn "$R" "$P/recompiled"; ln -sfn "$out" "$P/out"
s=$(date +%s)
cd "$K"
nix-shell ../shell.nix --run "nice -n 19 python3 -I tools/build_module.py --port $P --engine engine --out work/build/modbuild_$lang$fps$sfx --dll-dir work/build/module_$lang$fps$sfx --llvm work/llvm --host linux --jobs ${JOBS:-10}" \
  > work/logs/build_module_$lang$fps$sfx.log 2>&1 || { tail -30 work/logs/build_module_$lang$fps$sfx.log; exit 1; }
echo "module $lang$fps$sfx: $(( $(date +%s)-s ))s -> work/build/module_$lang$fps$sfx/libInfamous2Game.so"
