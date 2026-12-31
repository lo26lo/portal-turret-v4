#!/bin/bash
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../OeilTourelle/src"
g++ -std=c++17 -O2 -I"$here/substituts" "$here/test.cpp" "$src/masque.S" "$src/images.S" -Wl,-z,noexecstack -o verifier
./verifier
ffmpeg -v error -xerror -f mjpeg -i photos.mjpg -f null -
ffprobe -v error -f mjpeg -count_frames -select_streams v:0 -show_entries stream=width,height,nb_read_frames photos.mjpg
ffmpeg -v error -y -f rawvideo -pix_fmt rgb565le -s 466x466 -i essai.rgb565 -vf 'scale=254:254,tile=4x1' -frames:v 1 test.png
