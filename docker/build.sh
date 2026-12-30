#!/bin/sh
# docker/build.sh - tizix ビルド・回帰用イメージを作る(#74)
#
#   使い方(tizix のルートで): sh docker/build.sh
#     docker が無ければ podman を使う。
#
#   ビルドコンテキストは docker/ctx/ に組む。cpmsim は本家 z80pack 1.37 を Dockerfile が取ってくる。
#   z80boardsim は arch/z80-tkboard/sim を渡して中で作る。rocket68 は
#   arch/m68k-mega/rocket68 の手元コピーをそのまま入れる(リポジトリには含まれない)。
set -e
TIZIX=$(cd "$(dirname "$0")/.." && pwd)
CTX=$TIZIX/docker/ctx
DOCKER=$(command -v docker || command -v podman)

[ -d "$TIZIX/arch/m68k-mega/rocket68/src" ] || { echo "arch/m68k-mega/rocket68 が無い(m68ksim の CPU コア)"; exit 1; }

rm -rf "$CTX"; mkdir -p "$CTX"
tar cf "$CTX/sim.tar" -C "$TIZIX/arch/z80-tkboard/sim" .
tar cf "$CTX/rocket68.tar" -C "$TIZIX/arch/m68k-mega/rocket68" \
    --exclude=./obj --exclude=./lib --exclude=./.zig-cache --exclude=./zig-out .
cp "$TIZIX/docker/Dockerfile" "$TIZIX/docker/entrypoint.sh" "$CTX/"

echo "=== $DOCKER build ==="
"$DOCKER" build -t tizix "$CTX"
