#!/bin/sh
# Builds the files of a release from the committed tree into <folder>; publishes nothing.
#   CLACK_SIGN_IDENTITY="Developer ID Application: ..." scripts/build-release.sh <folder>
# CLACK_LAST_RELEASE is the compiler of the last release, if that is not the installed `clack`; nothing may be slower than with it.
# 0.5.3 was built by hand without the target below, and started on macOS 27 only.
set -eu
MIN_MACOS=14.0
fail() { echo "build-release: $*" >&2; exit 1; }

[ $# -eq 1 ] || fail "usage: build-release.sh <folder>"
[ -n "${CLACK_SIGN_IDENTITY:-}" ] || fail "set CLACK_SIGN_IDENTITY to the signing identity"
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || fail "run this on a Mac with Apple silicon"
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
[ -z "$(git status --porcelain)" ] || fail "commit your changes first"
VERSION=$(sed -n 's/^#define CLACK_VERSION "\(.*\)"$/\1/p' compiler/clack.h)
grep -qF "## v$VERSION " CHANGELOG.md || fail "CHANGELOG.md has no entry for $VERSION"

# A folder without a user name in its path: the compiler keeps the path it was built in.
WORK=$(mktemp -d /tmp/clack-release.XXXXXX)
trap 'rm -rf "$WORK"' EXIT
NAME="clack-$VERSION"
git archive --format=tar --prefix=source/ HEAD | tar -xf - -C "$WORK"
MACOSX_DEPLOYMENT_TARGET=$MIN_MACOS "$WORK/source/build.sh"
make -s -C "$WORK/source" -o all install PREFIX="$WORK/$NAME"
BIN="$WORK/$NAME/bin/clack"
strip -x "$BIN"
codesign --force --options runtime --timestamp --identifier clack --sign "$CLACK_SIGN_IDENTITY" "$BIN"
codesign --verify --strict "$BIN"
# No release is slower than the one before: the programs of bench/suite, built by both and run in turns.
python3 bench/suite/compare_release.py --old "${CLACK_LAST_RELEASE:-clack}" --new "$BIN" || fail "slower than the last release (${CLACK_LAST_RELEASE:-the installed clack})"
min=$(vtool -show-build "$BIN" | awk '$1 == "minos" { print $2; exit }')
[ "$min" = "$MIN_MACOS" ] || fail "the compiler needs macOS ${min:-unknown}, a release must start on $MIN_MACOS"
# /home/linuxbrew is where Homebrew lives on every Linux computer: the compiler looks for clang there.
if LC_ALL=C grep -aoE '/(Users|home)/[A-Za-z0-9._-]+/' "$BIN" | grep -qvx '/home/linuxbrew/'; then fail "the compiler holds a path of the home folder it was built in"; fi
[ "$("$BIN" --version)" = "clack $VERSION" ] || fail "the compiler is not $VERSION"

# What was packed has to build and run a program by itself.
rm -rf "$WORK/source"
printf 'fn main() {\n    println!("packed");\n}\n' > "$WORK/packed.clack"
CLACK_CACHE_DIR="$WORK/cache" "$BIN" build --release -o "$WORK/packed" "$WORK/packed.clack" >/dev/null
[ "$("$WORK/packed")" = packed ] || fail "the packed compiler does not build a working program"
# 0.7.0 was packed without the C files of the standard library: a program that takes something of every one of them.
cp tests/trust/installed.cl "$WORK/installed.cl"
(cd "$WORK" && env -i HOME="$HOME" PATH="$PATH" CLACK_CACHE_DIR="$WORK/cache2" "$BIN" run installed.cl > "$WORK/installed.out") || fail "the packed compiler does not build a program that uses the standard library"
[ "$(cat "$WORK/installed.out")" = "all of it" ] || fail "the packed compiler builds a wrong program"

cp README.md CHANGELOG.md LICENSE NOTICE PRIVACY.md "$WORK/$NAME/"
COPYFILE_DISABLE=1 tar --uid 0 --gid 0 --uname root --gname root -C "$WORK" -czf "$OUT/$NAME-macos-arm64.tar.gz" "$NAME"
(cd "$OUT" && shasum -a 256 "$NAME-macos-arm64.tar.gz" > SHA256SUMS && cp SHA256SUMS clack-SHA256SUMS)
echo "$NAME from $(git rev-parse --short HEAD) is in $OUT"
