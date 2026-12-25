#!/bin/zsh
# Calculates every picture, film and sound of the web page into build/page.   ./web/make.sh        everything
#                                                                           ./web/make.sh day    only one part
cd "$(dirname "$0")/.."; set -e; setopt null_glob pipefail   # a tool that fails stops everything, also inside a pipe
K=./build/keystone; P=build/page; W=build/page-work; mkdir -p $P/film $P/sound $P/pictures $W
clean=(--spp 2 --live 1 --frames 48)   # the noise filter of the app, given time to settle
x264=(-c:v libx264 -preset slow -profile:v high -pix_fmt yuv420p -color_primaries bt709 -color_trc iec61966-2-1 -colorspace bt709)
jpeg() { ffmpeg -v error -y -i $1 -vf "scale=$3:-2:flags=lanczos,format=yuvj444p" -q:v 3 $2 }

top() {   # the moving picture at the top: forwards and backwards, so that it has no end
  rm -f $W/dusk.mp4
  $K --program dusk --film $W/dusk.mp4 --w 1600 --h 900 --spp 2 --fps 30 --codec "-c:v libx264 -crf 10 -preset fast -pix_fmt yuv420p" 2>&1 | tail -1
  ffmpeg -v error -y -i $W/dusk.mp4 -filter_complex "[0]split[a][b];[b]reverse,trim=start_frame=1:end_frame=299,setpts=PTS-STARTPTS[c];[a][c]concat,format=yuv420p" $x264 -crf 26 -movflags +faststart $P/top.mp4
  ffmpeg -v error -y -i $W/dusk.mp4 -frames:v 1 -q:v 3 $P/pictures/top.jpg
}
slider() {   # $1 work or day, $2 number of pictures: a film with a key picture every six, so that a slider can jump anywhere
  rm -rf out/page-$1; mkdir -p out/page-$1; $K --shots "$(python3 web/frames.py $1 $2 page-$1)" --w 1600 --h 900 $clean 2>&1 | grep -c best
  ffmpeg -v error -y -framerate 30 -i out/page-$1/%03d.png -vf "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p" $x264 -crf 22 -g 6 -bf 0 -movflags +faststart $P/$1.mp4
  ffmpeg -v error -y -i out/page-$1/$(printf %03d $3).png -q:v 3 $P/pictures/$1.jpg; rm -rf out/page-$1
}
work() { slider work 150 96; $K --laid 149 2>/dev/null > $P/laid.json }
day() { slider day 145 88 }
pair() {   # the same view as stone and as weight
  V="-55,1.75,1.3|-20,11,-.2|fov=74"
  $K --shots "page-stone|$V hour=11.6 day=140 cloud=0 neutral=.62 dust=1; page-weight|$V xray=1" --w 2400 --h 1350 $clean 2>&1 | grep -c best
  for i in stone weight; do jpeg out/page-$i.png $P/pictures/$i.jpg 2000; rm out/page-$i.png; done
}
places() {   # five places to listen from: picture, music, and the echo of the organ
  $K --shots "page-dry|-50,1.7,1.6|-20,9,-.6|fov=74 hour=20.2 day=172 cloud=.4 ctime=900 t=.012; page-nave|-50,1.7,1.6|-20,9,-.6|fov=74 hour=22.5 day=300 candles=1 neutral=.14 dust=.8; page-choir|9,1.7,1.6|30,7.5,-.2|fov=74 hour=22.5 day=300 candles=1.1 neutral=.16 dust=.9; page-vault|-14,29,2.4|-50,24,-.8|fov=78 hour=22.5 day=300 candles=1.1 neutral=.16 dust=.6; page-street|-11.5,1.8,62|-16,24,8|fov=74 hour=21.9 day=300 candles=24 cloud=.3 haze=.3 ev=-.7" --w 1600 --h 900 $clean 2>&1 | grep -c best
  $K --samples $W 2>&1 | grep -c echo
  for i in dry nave choir vault street; do
    ffmpeg -v error -y -i out/page-$i.png -q:v 3 $P/pictures/$i.jpg; rm out/page-$i.png; ffmpeg -v error -y -i $W/$i.wav -c:a libmp3lame -b:a 192k $P/sound/$i.mp3
    [[ $i == dry ]] || ffmpeg -v error -y -i $W/$i-room.wav -af "afade=out:st=4.5:d=2.5" -t 7 -c:a pcm_s16le $P/sound/$i-room.wav
  done; cp $W/rooms.json $P/sound/
}
stills() {
  $K --shots "page-crossing|-2,2,1.2|.5,36,.2|fov=88 hour=10.4 day=160 cloud=0 neutral=.66; page-rose|2,7,-9.5|-.5,24,23|fov=62 hour=12 day=80 cloud=0 neutral=.55 dust=.6; page-organ|-37,9,3.6|-60,18,-.4|fov=58 hour=17.35 day=262 cloud=0 neutral=.66 dust=1.2; page-roof|-24,44.5,17|-52,42,3|fov=50 hour=8.2 day=172 cloud=.3 ctime=2500; page-apse|40,20,-46|8,24,0|fov=52 hour=6.6 day=172 cloud=.3 ctime=1200; page-west|-116,4,40|-56,33,2|fov=60 hour=17.2 day=172 cloud=.3 ctime=5200" --w 2400 --h 1350 $clean 2>&1 | grep -c best
  for i in crossing rose organ roof apse west; do jpeg out/page-$i.png $P/pictures/$i.jpg 2000; rm out/page-$i.png; done
}
CUTS=$(python3 -c "print(','.join('%.6f' % ((b - 1) * 10 / 3) for b in (5, 9, 13, 16, 19, 23, 25, 28, 30, 32, 34, 36, 38, 40, 42, 44, 47)))")
film() {   # in shots, because one file of the page may have 32 MB only; each keeps its place on the time line
  KEYS=$(python3 -c "print(','.join('%.6f' % (float(x) - .002) for x in '$CUTS'.split(',')))")
  ffmpeg -v error -y -hwaccel videotoolbox -i film/keystone-4k60.mp4 -vf "scale=1920:1080:flags=lanczos,fps=30" $x264 -level 4.1 -crf 24 -maxrate 14M -bufsize 20M -g 120 -threads 9 -force_key_frames $KEYS -c:a aac_at -b:a 160k -movflags +frag_keyframe+empty_moov+default_base_moof $W/film.mp4
  python3 web/split.py $W/film.mp4 $P/film $CUTS
  ffmpeg -v error -y -i film/keystone-4k60.mp4 -frames:v 1 -vf "scale=1200:-2:flags=lanczos,format=yuvj420p" -q:v 2 $P/pictures/title.jpg   # for links to the page
}
small() {   # one small file for phones that cannot join the shots
  for i in 1 2; do ffmpeg -v error -y -hwaccel videotoolbox -i film/keystone-4k60.mp4 -vf "scale=1280:720:flags=lanczos,fps=30" $x264 -b:v 1240k -maxrate 4M -bufsize 8M -threads 9 -pass $i -passlogfile $W/two $([[ $i == 1 ]] && echo -an -f null /dev/null || echo -c:a aac_at -b:a 128k -movflags +faststart $P/film/small.mp4); done
}
fall() { ffmpeg -v error -y -hwaccel videotoolbox -i film/the-fall-4k60.mp4 -vf "scale=1920:1080:flags=lanczos,fps=30" $x264 -level 4.1 -crf 23 -maxrate 7M -bufsize 12M -threads 9 -c:a aac_at -b:a 160k -movflags +faststart $P/the-fall.mp4; ffmpeg -v error -y -ss 18.9 -i $P/the-fall.mp4 -frames:v 1 -q:v 3 $P/pictures/fall.jpg }

app() { python3 web/photos.py $W; for i in sound build light weight; do jpeg $W/$i.png $P/pictures/app-$i.jpg 1600; done }   # photographs of the app itself

(( $# )) || set -- top work day pair places stills film small fall app
for step; do echo "$step:"; $step; done
sips -s format png -Z 64 build/data/Keystone.icns --out $P/pictures/icon.png >/dev/null
cp web/index.html $P/
du -sh $P | cut -f1
