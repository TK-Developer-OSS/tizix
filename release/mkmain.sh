#!/bin/sh
# release/mkmain.sh - copy the files of a release from this tree into the release tree (branch main).
#
#   sh release/mkmain.sh [DIR]      DIR defaults to ../main, a clone with the branch main checked out
#
# It copies what git tracks here, and new files that are not ignored, for the machines in ARCHS and what they share.
# It writes files only.  Nothing is committed, and a file that is in DIR and no longer here is listed, not deleted.
set -eu
TOP=$(cd "$(dirname "$0")/.." && pwd)
DIR=$(cd "${1:-$TOP/../main}" && pwd)
ARCHS="z80-z80pack z80-tkboard esp32-wroom-32e esp32-s3 rpi-pico m68k-mega rv32-fpga-papiliolx6 x86-ia16 x86-i386-unreal avr-uno"

[ "$DIR" != "$TOP" ] || { echo "the release tree is this tree"; exit 1; }
[ "$(git -C "$DIR" symbolic-ref --short HEAD)" = main ] || { echo "$DIR is not on the branch main"; exit 1; }
LIST=$(mktemp); trap 'rm -f "$LIST"' EXIT

cd "$TOP"
A=$(echo $ARCHS | tr ' ' '|')
{
    git ls-files -co --exclude-standard | while read -r f; do [ -f "$f" ] && echo "$f"; done |
    grep -E "^(\.gitignore|LICENSE|Makefile|config\.mk\.in|configure\.ac|src/|user/|tzcc/|python/[^/]*$|docs/((packages|commands|tzemu)\.md|building\.html)$|(arch|docs)/($A)/|arch/common-z80/|mcu/|arch/[^/]*\.mk$)" |
    grep -vE '^python/(test_z80_|test_rv32_qemu|_esp_)|\.log$'
} | sort -u > "$LIST"
tar cf - -T "$LIST" | tar xf - -C "$DIR"
cp release/README.main.md "$DIR/README.md"
cp release/docs-index.main.md "$DIR/docs/README.md"

echo "$(wc -l < "$LIST") files -> $DIR"
# tzemu is a submodule: a commit number in the index, not files, so it cannot be copied here
WANT=$(git rev-parse :tzemu); HAVE=$(git -C "$DIR" rev-parse -q --verify :tzemu || true)
[ "$WANT" = "$HAVE" ] || echo "the submodule tzemu in the release tree: ${HAVE:-none}, here $WANT (git submodule add, or check that commit out)"
printf 'README.md\ndocs/README.md\n' >> "$LIST"; sort -u -o "$LIST" "$LIST"
git -C "$DIR" ls-files -co --exclude-standard | sort | comm -13 "$LIST" - | sed 's/^/only in the release tree: /'
