#!/bin/bash
# README media (plan J2): stills and a 10 s GIF in docs/media. Needs ffmpeg and a built capture_screenshots.
# The captures run against a throwaway settings and profile folder, so your own save is never touched.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
BUILD_DIR="${BUILD_DIR:-build}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

XDG_CONFIG_HOME="$work/config" APEX_DB_PATH="$work/accounts.db" APEX_AUDIO=null QT_QPA_PLATFORM=offscreen \
    "$BUILD_DIR/capture_screenshots" --media "$work/media"

mkdir -p docs/media
cp "$work"/media/{cockpit,chase,night}.png docs/media/
ffmpeg -loglevel error -y -framerate 12 -i "$work/media/frames/f%04d.png" \
    -vf "scale=480:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=128:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle" \
    docs/media/drive.gif
ls -l docs/media
