#!/bin/zsh
# Builds the shaders, the tools and the app into build/. Only changed files are compiled again; all of them, when this script changed.
set -e
cd "${0:A:h}"
mkdir -p build/o
CXX=(clang++ -std=c++20 -O3 -ffast-math -Wall -Wno-c99-designator -Wno-unused-function -MMD -fobjc-arc -mmacosx-version-min=26.0)
if [[ ! -f build/keystone.metallib || build.sh -nt build/keystone.metallib || -n $(find src/render -newer build/keystone.metallib \( -name '*.metal' -o -name shared.h \)) ]]; then
  for f in sky trace post sound lines ripples dust; do xcrun -sdk macosx metal -std=metal3.2 -mmacosx-version-min=26.0 -O2 -ffast-math -I src/render -c src/render/$f.metal -o build/o/$f.air; done
  xcrun -sdk macosx metallib build/o/{sky,trace,post,sound,lines,ripples,dust}.air -o build/keystone.metallib
fi
jobs=()
for f in src/core/*.cpp src/audio/*.cpp src/physics/*.cpp src/render/*.mm src/app/{cli,check,lab,film,fall,sound,live,panel,cards,main}.mm src/app/{weigh,known}.cpp; do
  o=build/o/${${f:t}//./_}.o; d=${o%.o}.d; need=0
  [[ -f $o && ! build.sh -nt $o ]] || need=1
  if (( ! need )) && [[ -f $d ]]; then for p in $(sed -e 's/^[^:]*://' -e 's/\\$//' $d); do [[ $p -nt $o ]] && need=1 && break; done; fi
  (( need )) && { $CXX -c $f -o $o & jobs+=($!) }
done
for j in $jobs; do wait $j; done
core=(${(f)"$(ls src/core/*.cpp src/physics/*.cpp)"}); core=(build/o/${^${core:t}//./_}.o)
$CXX $core build/o/{weigh,known}_cpp.o -o build/weigh -framework Accelerate
all=(build/o/*.o); tool=(${all:#build/o/(weigh|known|main|panel|live)_(cpp|mm).o}); app=(${all:#build/o/(weigh|known|cli|check|lab)_(cpp|mm).o})
libs=(-framework AppKit -framework Metal -framework MetalFX -framework QuartzCore -framework ImageIO -framework UniformTypeIdentifiers -framework Accelerate -framework AVFoundation)
$CXX $tool -o build/keystone $libs

# The app. Its large files are calculated once by data.sh
A=build/Keystone.app/Contents; mkdir -p $A/MacOS $A/Resources
$CXX $app -o $A/MacOS/Keystone $libs
cp src/app/Info.plist $A/; cp build/keystone.metallib $A/Resources/
for f in build/data/*(N); do g=$A/Resources/${f:t}; if [[ ! -f $g || $f -nt $g ]]; then cp -c $f $g; fi; done
codesign --force --sign - --timestamp=none build/Keystone.app 2>/dev/null
if [[ ! -f $A/Resources/fall.rec && -z $DATA_FOLLOWS ]]; then print "build/Keystone.app is ready, but it has no forces, no fall and no music yet.
  ./data.sh fetch   takes them from the released app, a download of 270 MB
  ./data.sh         calculates them, about 13 minutes on an M5 Max"; fi
