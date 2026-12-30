#!/bin/bash
# make_apk.sh OUT.apk   the emulator core for ARM phones, then the signed app
set -e
H=$(cd "$(dirname "$0")" && pwd); OUT=$(realpath -m "${1:-ITERUM.apk}")
[ -f "$H/assets/RH2941.0C1" ] || { echo "No firmware in assets/. Nokia firmware is not included: run ./get_firmware.sh FOLDER_WITH_YOUR_FIRMWARE"; exit 1; }
mkdir -p "$H/libs/arm64-v8a"
"$H/lib.sh" aarch64 "$H/libs/arm64-v8a/libiterum.so" "-fprofile-use=$H/iterum.profdata -Wno-profile-instr-out-of-date"
"$H/build.sh" "$OUT" "$H/libs"
