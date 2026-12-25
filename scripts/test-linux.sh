#!/bin/sh
# Builds the committed tree and runs tests/trust on Linux: Debian with gcc, Debian with clang, and Alpine, whose C
# library is musl. 0.8.0 did not build on Alpine, and nobody had tried. Needs a running Docker; publishes nothing.
#   scripts/test-linux.sh [gcc] [clang] [musl]      TESTS="tests/trust/test_json.sh ..." for some of the scripts
set -eu
cd "$(dirname "$0")/.."
docker info >/dev/null 2>&1 || { echo "test-linux: Docker is not running" >&2; exit 2; }
[ $# -gt 0 ] || set -- gcc clang musl
debian="gcc g++ clang make python3 git curl ca-certificates libcurl4-openssl-dev libsecret-1-dev libsqlite3-dev libsodium-dev procps openssl binutils time libc6-dev"
alpine="gcc g++ clang perl make musl-dev linux-headers bash python3 git curl curl-dev libsecret-dev sqlite-dev libsodium-dev procps openssl binutils coreutils"
# Not on musl: Clack's own linker, the parts of a long program and the count of allocations are for glibc, and the
# other three compare with glibc's types, error texts and order of descriptors.
not_musl="test_linker test_long test_bench test_libc test_simulated test_like_rust"
answer=0
for kind in "$@"; do
  case "$kind" in
    gcc | clang) image=debian:13 setup="apt-get -qq update && apt-get -qq install -y --no-install-recommends $debian >/dev/null && useradd -m t" ;;
    musl) image=alpine:3.20 setup="apk add -q --no-cache $alpine && adduser -D t" ;;
    *) echo "test-linux: gcc, clang or musl, not $kind" >&2; exit 2 ;;
  esac
  cc=$kind skip=; [ "$kind" != musl ] || { cc=gcc; skip=$not_musl; }
  echo "== $kind"
  # The sources go in through stdin, so this works whatever folders the Docker VM shares. The tests do not run as root.
  git archive HEAD | docker run --rm -i -e CC="$cc" -e TESTS="${TESTS:-}" -e SKIP="$skip" "$image" sh -euc "($setup) 2>/dev/null"'
    mkdir /home/t/w && tar xf - -C /home/t/w && chown -R t /home/t
    cat > /home/t/run <<"RUN"
cd ~/w && git init -q . && git add -A . && git -c user.name=t -c user.email=t@t commit -qm x
./build.sh >/tmp/build.log 2>&1 || { grep -A3 "error" /tmp/build.log | head -40; echo "FAILED build.sh"; exit 1; }
one() { timeout 1500 bash "$1" >"/tmp/o.$$" 2>&1 && echo "ok $(basename "$1")" || { echo "FAILED $1"; grep -aE "FAIL|rror" "/tmp/o.$$" | head -8 | cut -c1-260; tail -3 "/tmp/o.$$" | cut -c1-260; }; }
export -f one
left() { while read -r t; do case " $SKIP " in *" $(basename "$t" .sh) "*) echo "not on musl: $(basename "$t")" >&2 ;; *) echo "$t" ;; esac; done; }
ls ${TESTS:-tests/trust/test_*.sh} | left | xargs -n1 -P4 bash -c "one \$0" | tee /tmp/all
echo "$(grep -c ^ok /tmp/all) passed, $(grep -c ^FAILED /tmp/all) failed"
! grep -q ^FAILED /tmp/all
RUN
    exec su t -s /bin/bash -c "bash /home/t/run"' || answer=1
done
exit $answer
