#!/bin/zsh
# Renders the two films in 4K with 60 pictures a second into film/.   ./film.sh cathedral   2:54 long, 25 minutes of work
#                                                                     ./film.sh fall        0:33 long, 7 minutes of work
#                                                                     ./film.sh title       the first picture as a still, with far more light; 2 minutes
#                                                                     ./film.sh share       the first film again, in 1080p and H.264, for places that take no 4K
# More options go to the tool: OUT=out/try ./film.sh fall --from 9 --to 10
set -e
cd "${0:A:h}"
OUT=${OUT:-film}; T=$(mktemp -d); trap 'rm -rf $T' EXIT; mkdir -p $OUT
cp -c build/keystone build/keystone.metallib $T/   # a copy, so that a new build does not disturb the work
# One quality for all scenes, up to 160 Mbit/s: the thousands of lines of the visible sound need ten times as much as a calm scene
hevc=(--w 3840 --h 2160 --up 2 --spp 4 --lights 2 --bounces 2 --fps 60 --codec "-c:v libx265 -preset medium -pix_fmt yuv420p10le -tag:v hvc1 -x265-params log-level=error:crf=18:vbv-maxrate=160000:vbv-bufsize=160000:keyint=120:colorprim=bt709:transfer=iec61966-2-1:colormatrix=bt709:range=limited")
case $1 in
  cathedral) $T/keystone --song $T/song.wav; $T/keystone --film $OUT/keystone-4k60.mp4 --sound $T/song.wav $hevc ${@:2} ;;
  fall) $T/keystone --program fall --noise $T/fall.wav; $T/keystone --program fall --film $OUT/the-fall-4k60.mp4 --sound $T/fall.wav $hevc ${@:2} ;;
  title) rm -f out/title.png; $T/keystone --shots "title|-138,32,44|-57,44,-39|fov=60 day=172 haze=.2 candles=4 title=1 hour=19.2 ev=.25 open=20 cloud=.27 ctime=3400" --w 3840 --h 2160 --spp ${SPP:-1024}; mv out/title.png $OUT/keystone-title.png ;;
  share) nice -n 5 ffmpeg -v error -y -hwaccel videotoolbox -i film/keystone-4k60.mp4 -vf "scale=1920:1080:flags=lanczos" -c:v libx264 -preset slow -crf 18 -maxrate 24M -bufsize 48M -profile:v high -level 4.2 -pix_fmt yuv420p -g 120 -threads ${THREADS:-9} -color_primaries bt709 -color_trc iec61966-2-1 -colorspace bt709 -c:a aac_at -b:a 256k -movflags +faststart $T/share.mp4; mv $T/share.mp4 $OUT/keystone-1080p60.mp4 ;;
  *) echo "./film.sh cathedral | fall | title | share"; exit 1 ;;
esac
