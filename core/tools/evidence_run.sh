#!/bin/sh
# Reproduce the evidence: cold boot, setup, contact, menu, switch off, then
# a warm boot that finds the contact. Usage, from ITERUM_INTERNAL:
#   tools/evidence_run.sh nem4|rh29 MCU PPM OUTDIR      (about 4 minutes)
# Key times are for measured timing, the default.
set -eu
board=$1; mcu=$2; ppm=$3; out=$4
mkdir -p "$out"; out=$(cd "$out" && pwd); state="$out/profiles"
[ ! -e "$state" ] || { echo "refusing to reuse $state for a cold boot" >&2; exit 1; }
name="19000000000:4:12000000,19030000000:4:12000000,19060000000:4:12000000,19110000000:8:12000000,19160000000:3:12000000,19190000000:3:12000000,19240000000:7:12000000,19270000000:7:12000000,19300000000:7:12000000,19350000000:8:12000000,19380000000:8:12000000,19430000000:6:12000000"
cold="12600000000:1,12650000000:0,12700000000:2,12750000000:4,13000000000:lsk,13600000000:0,13650000000:2,13700000000:0,13750000000:3,13800000000:2,13850000000:0,13900000000:0,13950000000:5,14000000000:lsk,15000000000:lsk,16000000000:rsk,17000000000:lsk,17800000000:lsk,$name,20200000000:rsk,21000000000:end,21600000000:menu,22300000000:end,22900000000:power:400000000"
warm="7500000000:lsk" # open Contacts only, never dismiss startup dialogs
ITERUM_KEYS="$cold" ITERUM_SHOT_EVERY=500000000 ITERUM_STATE_DIR="$state" ITERUM_TRACE_RTC=1 ITERUM_TRACE_FLASH=1 build/iterum "$board" "$mcu" "$ppm" "$out/$board.dec" 25500000000 bringup "$out/${board}_cold.ppm" lcd 1 0 0 > "$out/${board}_cold.log" 2>&1
sleep 5
ITERUM_KEYS="$warm" ITERUM_SHOT_EVERY=500000000 ITERUM_STATE_DIR="$state" ITERUM_TRACE_RTC=1 ITERUM_TRACE_FLASH=1 build/iterum "$board" "$mcu" "$ppm" "$out/$board.dec" 9000000000 bringup "$out/${board}_warm.ppm" lcd 1 0 0 > "$out/${board}_warm.log" 2>&1
grep -h "POWER OFF\|STATE DIGEST\|STRICT" "$out/${board}"_*.log
