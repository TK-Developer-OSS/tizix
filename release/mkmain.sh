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
ARCHS="z80-z80pack z80-tkboard esp32-wroom-32e"

[ "$DIR" != "$TOP" ] || { echo "the release tree is this tree"; exit 1; }
[ "$(git -C "$DIR" symbolic-ref --short HEAD)" = main ] || { echo "$DIR is not on the branch main"; exit 1; }
LIST=$(mktemp); trap 'rm -f "$LIST"' EXIT

cd "$TOP"
A=$(echo $ARCHS | tr ' ' '|')
{
    git ls-files -co --exclude-standard | while read -r f; do [ -f "$f" ] && echo "$f"; done |
    grep -E "^(\.gitignore|LICENSE|Makefile|config\.mk\.in|configure\.ac|src/|user/|tzcc/|python/[^/]*$|docs/(packages|commands)\.md$|(arch|docs)/($A)/|arch/common-z80/|arch/[^/]*\.mk$)" |
    grep -vE '^python/(test_z80_|test_rv32_|_esp_)'
    echo arch/esp32-s3/cmd/esp32io.h         # arch/esp32-wroom-32e/cmd/esp32io.h includes it for the S3 build
} | sort -u > "$LIST"
tar cf - -T "$LIST" | tar xf - -C "$DIR"
cp release/README.main.md "$DIR/README.md"
cp release/docs-index.main.md "$DIR/docs/README.md"

echo "$(wc -l < "$LIST") files -> $DIR"
printf 'README.md\ndocs/README.md\n' >> "$LIST"; sort -u -o "$LIST" "$LIST"
git -C "$DIR" ls-files -co --exclude-standard | sort | comm -13 "$LIST" - | sed 's/^/only in the release tree: /'
