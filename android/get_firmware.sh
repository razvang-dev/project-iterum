#!/bin/bash
# get_firmware.sh FOLDER       copies your own firmware files into assets/
# get_firmware.sh ITERUM.apk   takes them, and the ready-made phones, out of an APK you built earlier
# Nokia's firmware is not distributed with ITERUM. Do not commit or share what this puts in assets/.
set -e
H=$(cd "$(dirname "$0")" && pwd); A="$H/assets"; FROM=${1:?usage: get_firmware.sh FOLDER or ITERUM.apk}
if [ -d "$FROM" ]; then
    missing=0
    for n in RH2941.0C1 RH2941.026 nem440.3c1 nem440.ppm E403A400H450.USB; do
        f=$(find "$FROM" -type f -iname "$n" -print -quit)
        if [ -n "$f" ]; then cp "$f" "$A/$n"; else echo "Not found: $n"; missing=1; fi
    done
    [ $missing = 0 ] || { echo "Some firmware files are missing. The phones that need them will not start."; exit 1; }
else
    unzip -q -o "$FROM" 'assets/*' -d "$H"
fi
ls "$A"
