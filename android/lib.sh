#!/bin/bash
# lib.sh ABI OUT.so [flags]: the core as a library for the app
N=${ANDROID_NDK:?set ANDROID_NDK to Android NDK r26d}/toolchains/llvm/prebuilt/linux-x86_64/bin
H=$(cd "$(dirname "$0")" && pwd); S=${SRC:-$H/../core/src}; abi=$1; out=$2; shift 2; O=$(mktemp -d)
F="-O3 -flto -DNDEBUG -fno-math-errno -fPIC -fvisibility=hidden -fno-semantic-interposition $*"; [ $abi = aarch64 ] && F="$F -march=armv8-a+crc -mtune=cortex-x3"
I=0
for f in $S/synth.c $S/dsp_cpu.c $S/dsp_cpu_idle.c $S/dsp_chip.c $S/audio_dsp_core.c $S/radio_dsp_core.c $S/gsm_burst.c $S/dsp_log.c $S/display_filters/DisplayFilters.c $S/companion/*.c; do echo "$N/$abi-linux-android24-clang -std=c99 -D_GNU_SOURCE $F -c $f -o $O/$((I++)).o"; done > $O/j
for f in $S/*.cpp $H/jni.cpp; do D=""; [ ${f##*/} = main.cpp ] && D="-Dmain=iterumMain"; echo "$N/$abi-linux-android24-clang++ -std=c++17 $D $F -c $f -o $O/$((I++)).o"; done >> $O/j
xargs -P2 -I{} sh -c '{} || echo FAILED {}' < $O/j 2>&1 | grep -E "error|FAILED|profile" | head
$N/$abi-linux-android24-clang++ $F -shared -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--exclude-libs,ALL $O/*.o -lm -o $out && $N/llvm-strip $out; rm -rf $O; ls -la $out; $N/llvm-readelf --dyn-syms $out | grep -c "Java_"
