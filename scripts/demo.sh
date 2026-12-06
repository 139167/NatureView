#!/bin/sh
# One-command demo: builds, renders the hero frame, a time-of-day sheet and a
# short motion clip into build/demo/.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

BUILD=${BUILD:-build-rel}
if [ ! -x "$BUILD/natureview_metal" ]; then
  cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$BUILD" --parallel
fi

mkdir -p build/demo
echo "== hero frame (16:00, 1920x1080) =="
./"$BUILD"/natureview_metal --frames 2 --seconds 90 --time 16.0 \
  --width 960 --height 540 --mute --capture build/demo/hero.ppm
ffmpeg -loglevel error -y -i build/demo/hero.ppm build/demo/hero.png

echo "== time of day sheet =="
for t in 06.5 10.0 16.0 18.5; do
  ./"$BUILD"/natureview_metal --frames 2 --seconds 90 --time "$t" \
    --width 960 --height 540 --mute --capture "build/demo/tod-$t.ppm"
  ffmpeg -loglevel error -y -i "build/demo/tod-$t.ppm" "build/demo/tod-$t.png"
done
ffmpeg -loglevel error -y -i build/demo/tod-06.5.png -i build/demo/tod-10.0.png \
  -i build/demo/tod-16.0.png -i build/demo/tod-18.5.png \
  -filter_complex "[0][1]hstack[a];[2][3]hstack[b];[a][b]vstack" \
  build/demo/times-of-day.png

echo "== night / aurora =="
./"$BUILD"/natureview_metal --frames 2 --seconds 60 --seed 22 --time 23.0 \
  --width 960 --height 540 --mute --capture build/demo/night.ppm
ffmpeg -loglevel error -y -i build/demo/night.ppm build/demo/night.png

echo "== motion clip (4 s) =="
rm -rf build/demo/sequence && mkdir -p build/demo/sequence
./"$BUILD"/natureview_metal --capture-sequence 96 --seconds 90 --time 16.0 \
  --width 480 --height 270 --mute --sequence-prefix build/demo/sequence/frame-
ffmpeg -loglevel error -y -framerate 24 -i build/demo/sequence/frame-%04d.ppm \
  -c:v libx264 -pix_fmt yuv420p -crf 20 build/demo/motion.mp4

echo "== headless checks =="
./"$BUILD"/naturecore_sim --seed 139167 --seconds 10 --fps 60 > build/demo/sim.json
./"$BUILD"/soundscape_render --seed 139167 --seconds 30 --duration 3 \
  --output build/demo/soundscape.wav

echo "done: build/demo/"
