#!/bin/sh
# Builds the committed tree and runs tests/trust on Linux: Debian with gcc, Debian with clang, and Alpine, whose C
# library is musl. Defaults to Linack (zero background VM), falling back to Docker if Linack is unavailable.
# The packages go into an image (clack-test-linux-*) that is built once and reused: see scripts/test-linux.md.
#   scripts/test-linux.sh [gcc] [clang] [musl]      TESTS="tests/trust/test_json.sh ..." for some of the scripts
set -eu
cd "$(dirname "$0")/.."
RUNTIME="${CLACK_LINUX_RUNTIME:-}"
if [ -z "$RUNTIME" ]; then
  if command -v linack >/dev/null 2>&1; then
    RUNTIME=linack
  elif command -v docker >/dev/null 2>&1; then
    RUNTIME=docker
  else
    echo "test-linux: install linack (https://github.com/michael-berardi/linack) or docker" >&2
    exit 2
  fi
fi
if [ "$RUNTIME" = docker ]; then
  docker info >/dev/null 2>&1 || { echo "test-linux: Docker is not running" >&2; exit 2; }
fi
[ $# -gt 0 ] || set -- gcc clang musl
cpus="${CLACK_LINUX_CPUS:-6}" memory="${CLACK_LINUX_MEMORY:-8g}"
case "${CLACK_LINUX_PLATFORM:-}" in
  "") platform= arch=native ;;
  linux/arm64 | linux/amd64) platform="--platform $CLACK_LINUX_PLATFORM" arch=${CLACK_LINUX_PLATFORM#linux/} ;;
  *) echo "test-linux: CLACK_LINUX_PLATFORM is linux/arm64 or linux/amd64, not $CLACK_LINUX_PLATFORM" >&2; exit 2 ;;
esac
context=$(mktemp -d "${TMPDIR:-/tmp}/clack-test-linux.XXXXXX")
trap 'rm -rf "$context"' EXIT
trap 'exit 130' INT TERM HUP
debian="gcc g++ clang make python3 git curl ca-certificates libcurl4-openssl-dev libsecret-1-dev libsqlite3-dev libsodium-dev procps openssl binutils time libc6-dev"
alpine="gcc g++ clang perl make musl-dev linux-headers bash python3 git curl curl-dev libsecret-dev sqlite-dev libsodium-dev procps openssl binutils coreutils"
# Not on musl: Clack's own linker, the parts of a long program and the count of allocations are for glibc, and the
# other three compare with glibc's types, error texts and order of descriptors.
not_musl="test_linker test_long test_bench test_libc test_simulated test_like_rust"
answer=0
image_build() { "$RUNTIME" build "$@" $platform -t "$tag" "$context" >"$context/image.log" 2>&1; }
image_has_user() { "$RUNTIME" run --rm $platform "$tag" sh -ec 'id t && test -d /home/t && command -v gcc && command -v clang && command -v make' >/dev/null 2>>"$context/image.log"; }
for kind in "$@"; do
  case "$kind" in
    gcc | clang) image=debian:13 setup="export DEBIAN_FRONTEND=noninteractive && apt-get update && apt-get install -y --no-install-recommends $debian && useradd -m t" ;;
    musl) image=alpine:3.20 setup="apk add --no-cache $alpine && adduser -D t" ;;
    *) echo "test-linux: gcc, clang or musl, not $kind" >&2; exit 2 ;;
  esac
  cc=$kind skip=; [ "$kind" != musl ] || { cc=gcc; skip=$not_musl; }
  echo "== $kind ($RUNTIME, $arch)"
  # Downloading the packages takes minutes, so they are installed in an image, and again only when this line changes.
  printf 'FROM %s\nRUN %s\n' "$image" "$setup" >"$context/Dockerfile"
  # Debian has both compilers. Verify the cached toolchain before using it.
  family=$kind; [ "$kind" != clang ] || family=gcc
  tag=clack-test-linux-$family-$arch
  if ! image_has_user && ! { image_build && image_has_user; }; then
    tail -20 "$context/image.log" >&2
    echo "test-linux: could not build the $kind image" >&2; answer=1; continue
  fi
  # The sources go in through stdin, so this works whatever folders the VM shares. The tests do not run as root.
  git archive HEAD | "$RUNTIME" run --rm -i $platform --cpus "$cpus" --memory "$memory" -e CC="$cc" -e TESTS="${TESTS:-}" -e SKIP="$skip" "$tag" sh -euc '
    mkdir /home/t/w && tar xf - -C /home/t/w && chown -R t /home/t
    cat > /home/t/run <<"RUN"
cd ~/w && git init -q . && git add -A . && git -c user.name=t -c user.email=t@t commit -qm x
./build.sh >/tmp/build.log 2>&1 || { grep -A3 "error" /tmp/build.log | head -40; echo "FAILED build.sh"; exit 1; }
one() { timeout 1500 bash "$1" >"/tmp/o.$$" 2>&1 && echo "ok $(basename "$1")" || { echo "FAILED $1"; grep -aE "FAIL|rror" "/tmp/o.$$" | head -8 | cut -c1-260; tail -3 "/tmp/o.$$" | cut -c1-260; }; }
export -f one
left() { while read -r t; do case " $SKIP " in *" $(basename "$t" .sh) "*) echo "not on musl: $(basename "$t")" >&2 ;; *) echo "$t" ;; esac; done; }
set -o pipefail
ls ${TESTS:-tests/trust/test_*.sh} | left > /tmp/list || exit 1
[ -s /tmp/list ] || { echo "no Linux tests selected" >&2; exit 1; }
xargs -n1 -P4 bash -c "one \$0" < /tmp/list | tee /tmp/all || exit 1
echo "$(grep -c ^ok /tmp/all) passed, $(grep -c ^FAILED /tmp/all) failed"
! grep -q ^FAILED /tmp/all
RUN
    exec su t -s /bin/bash -c "bash /home/t/run"' || answer=1
done
exit $answer
