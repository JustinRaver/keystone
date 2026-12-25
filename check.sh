#!/bin/zsh
# All checks with known answers, a few seconds: statics and moving blocks, geometry, sun, echo, the recorded fall, music.
cd "${0:A:h}"
./build/weigh known > build/known.txt & a=$!
./build/keystone --check 1 --rec build/data/fall.rec 2>&1 | grep -v "MetalFX\|^stones \|^the fall is"; b=$pipestatus[1]
wait $a; c=$?; cat build/known.txt; rm -f build/known.txt; exit $(( b || c ))
