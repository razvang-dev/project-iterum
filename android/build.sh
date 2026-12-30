#!/bin/bash
# build.sh OUT.apk LIBDIR   (LIBDIR/<abi>/libiterum.so; firmware and phone state in $ASSETS)
set -e -o pipefail
[ -z "$ITERUM_KEYSTORE" ] || ITERUM_KEYSTORE=$(realpath "$ITERUM_KEYSTORE")
unset _JAVA_OPTIONS JAVA_TOOL_OPTIONS
H=$(cd "$(dirname "$0")" && pwd); SDK=${ANDROID_HOME:?set ANDROID_HOME to your Android SDK}; B=${BUILD_TOOLS:-$SDK/build-tools/34.0.0}; J=$SDK/platforms/${ANDROID_PLATFORM:-android-34}/android.jar
OUT=$(realpath -m "$1"); LIB=$(realpath "$2"); A=${ASSETS:-$H/assets}; W=$(mktemp -d); cd $H/app
$B/aapt2 compile --dir res -o $W/res.zip
$B/aapt2 link -o $W/base.apk -I $J --manifest ${MANIFEST:-AndroidManifest.xml} -A $A $W/res.zip --auto-add-overlay
mkdir $W/c
if command -v javac >/dev/null; then
    javac -parameters -nowarn --release 11 -cp "$J" -d "$W/c" src/org/iterum/ngage/*.java
else
    # Some runtime images have the compiler module but no javac launcher or ct.sym.
    java -m jdk.compiler/com.sun.tools.javac.Main -parameters -nowarn -source 11 -target 11 -cp "$J" -d "$W/c" src/org/iterum/ngage/*.java
fi
$B/d8 --release --min-api 26 --lib $J --output $W $(find $W/c -name '*.class')
mkdir $W/lib; cp -r $LIB/* $W/lib/; cd $W; zip -q -r -9 base.apk classes.dex lib
$B/zipalign -f -p 4 base.apk out.apk
KS=${ITERUM_KEYSTORE:?set ITERUM_KEYSTORE to your signing key, see BUILDING.md}; : "${ITERUM_KEYSTORE_PASS:?set ITERUM_KEYSTORE_PASS to its password}"; export ITERUM_KEYSTORE_PASS
[ -f "$KS" ] || { echo "No signing key at $KS"; exit 1; }
$B/apksigner sign --ks "$KS" --ks-pass env:ITERUM_KEYSTORE_PASS --out $OUT out.apk
$B/apksigner verify --verbose $OUT 2>&1 | grep -E "Verifies|v2|ERROR" ; rm -rf $W; ls -la $OUT
