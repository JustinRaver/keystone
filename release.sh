#!/bin/zsh
# Packs a release into build/release: the app, the web page, the films and the title picture. It needs the results of data.sh, film.sh and web/make.sh.
set -e
cd "${0:A:h}"
./build.sh
R=build/release; rm -rf $R; mkdir -p $R
for f in fall.rec church.net song.m4a stones.m4a Keystone.icns; do [[ -f build/Keystone.app/Contents/Resources/$f ]] || { echo "$f is missing in the app: run ./data.sh"; exit 1; }; done
# an app that runs on this Mac only would not be noticed here
[[ $(strings -n 12 build/Keystone.app/Contents/Resources/keystone.metallib | grep -o 'macosx[0-9.]*' | sort -u) == macosx26.0.0 ]] || { echo "the shaders are not made for macOS 26"; exit 1; }
ditto -c -k --norsrc --noextattr --noqtn --noacl --keepParent build/Keystone.app $R/Keystone.app.zip
cp web/index.html build/page/
(cd build/page && zip -q -r -X -0 ../release/keystone-page.zip . -x '*.DS_Store')
cp -c film/{keystone-4k60,the-fall-4k60,keystone-1080p60}.mp4 film/keystone-title.png $R/
T=$(mktemp -d); trap 'rm -rf $T' EXIT
ditto -x -k $R/Keystone.app.zip $T
codesign --verify --strict --deep $T/Keystone.app
diff -r build/Keystone.app $T/Keystone.app
ls -la $R
echo "Now: gh release create v1.0 $R/*"
