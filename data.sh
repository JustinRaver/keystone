#!/bin/zsh
# Makes the large files of the app in build/data, and puts them into build/Keystone.app.
#   ./data.sh         calculates them: the balance of the whole church (2 minutes), the fall (9 minutes), the music and its separate voices (1 minute), the icon
#   ./data.sh fetch   takes them from the released app
# A file that exists is kept; delete it to have it made again.
set -e
cd "${0:A:h}"
export DATA_FOLLOWS=1; ./build.sh
mkdir -p build/data build/tmp
if [[ $1 == fetch ]]; then
  # from the release whose data fits this source: a new plan of the church needs new data
  curl -fL --progress-bar https://github.com/JustinRaver/keystone/releases/download/v1.0/Keystone.app.zip -o build/tmp/app.zip
  ditto -xk build/tmp/app.zip build/tmp
  for f in build/tmp/Keystone.app/Contents/Resources/*.(rec|net|m4a|icns); do [[ -f build/data/${f:t} ]] || mv $f build/data/; done
fi
D=build/data
T=build/tmp; whole() { mv $T/${1:t} $1; }   # a file gets its place only when it is complete
[[ -f $D/church.net ]] || { ./build/weigh --whole 1 --rounds 600 --list 0 --network $T/church.net; whole $D/church.net; }
[[ -f $D/fall.rec ]] || { ./build/weigh --bays 1.5 --rounds 600 --list 0 --take allflyers --secs 15 --around 1 --save $T/fall.rec; whole $D/fall.rec; }
pack() { ffmpeg -v error -y -i $1 ${@:3} -c:a aac_at -b:a ${RATE:-128k} $T/${2:t}; whole $2; }
if [[ ! -f $D/song.m4a ]]; then ./build/keystone --song build/tmp/song.wav; RATE=256k pack build/tmp/song.wav $D/song.m4a; fi
voices=(organ choir-north choir-south work air-left air-right)
if (( ${#voices} > $(ls $D/${^voices}.m4a 2>/dev/null | wc -l) )); then
  ./build/keystone --stems build/tmp; jobs=()
  for f in $voices; do pack build/tmp/$f.wav $D/$f.m4a -ac 1 & jobs+=($!); done; for j in $jobs; do wait $j; done
fi
if [[ ! -f $D/stones.m4a ]]; then ./build/keystone --knocks build/tmp/stones.wav; RATE=192k pack build/tmp/stones.wav $D/stones.m4a -ac 1; fi
if [[ ! -f $D/Keystone.icns ]]; then  # the icon: the great rose at night, with the candles behind it
  ./build/keystone --o build/tmp/rose.png --w 1024 --h 1024 --eye -96,28.4,0 --at -62,28.4,0 --fov 24.6 --hour 22.5 --cloud .1 --candles 1 --haze .1 --dust 0 --spp 400 --neutral .3 --ev .75 --contrast 1.5 --saturation 1.4
  I=build/tmp/Keystone.iconset; mkdir -p $I  # a square of 824 with round corners in a picture of 1024
  ffmpeg -v error -y -i build/tmp/rose.png -vf "scale=824:824:flags=lanczos,format=rgba,geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='255*clip(412.5-pow(pow(abs(X-411.5),5)+pow(abs(Y-411.5),5),0.2),0,1)',pad=1024:1024:100:100:color=black@0" $I/icon_512x512@2x.png
  for n in 16 32 128 256 512; do sips -z $n $n $I/icon_512x512@2x.png --out $I/icon_${n}x$n.png >/dev/null; (( n > 16 )) && cp $I/icon_${n}x$n.png $I/icon_$(( n / 2 ))x$(( n / 2 ))@2x.png; done
  iconutil -c icns $I -o $T/Keystone.icns; whole $D/Keystone.icns
fi
rm -rf build/tmp
./build.sh
ls -la $D
