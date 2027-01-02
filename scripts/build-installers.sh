#!/usr/bin/env bash
# Builds tiny native cross-platform Clack installers into <output-dir>. Publishes nothing.
#
# Usage:
#   CLACK_SIGN_IDENTITY="Developer ID Application: ..." \
#   CLACK_INSTALLER_SIGN_IDENTITY="Developer ID Installer: ..." \
#   scripts/build-installers.sh <output-dir>
#
# Optional env:
#   TARGETS="macos-arm64 macos-x86_64 linux-x86_64 linux-arm64 windows-x64"
#   CLACK_LINUX_RUNTIME=linack
set -euo pipefail

fail() { echo "build-installers: $*" >&2; exit 1; }
log()  { echo "[clack-installers] $*"; }

[ $# -eq 1 ] || fail "usage: build-installers.sh <output-dir>"
mkdir -p "$1"
OUT="$(cd "$1" && pwd)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

VERSION="$(sed -n 's/^#define CLACK_VERSION "\(.*\)"$/\1/p' compiler/clack.h)"
[ -n "$VERSION" ] || fail "could not read CLACK_VERSION from compiler/clack.h"

MIN_MACOS="14.0"
TARGETS="${TARGETS:-macos-arm64 macos-x86_64 linux-x86_64 linux-arm64 windows-x64}"
LINUX_RUNTIME="${CLACK_LINUX_RUNTIME:-linack}"

WORK="$(mktemp -d /tmp/clack-inst-build.XXXXXX)"
trap 'rm -rf "$WORK"' EXIT

# Copy source cleanly into /tmp so zero personal/home paths ever get compiled into binaries.
SRC="$WORK/source"
mkdir -p "$SRC"
tar -cf - \
    --exclude='./.git' \
    --exclude='./build' \
    --exclude='./tests/tmp' \
    --exclude='./bench/tmp' \
    . | tar -xf - -C "$SRC"

check_no_home_paths() {
    local bin="$1"
    # /home/linuxbrew/ is the standard Homebrew prefix on Linux that driver.c checks for clang.
    if LC_ALL=C grep -aoE '/(Users|home)/[A-Za-z0-9._-]+/' "$bin" 2>/dev/null | grep -qvx '/home/linuxbrew/'; then
        LC_ALL=C grep -aoE '/(Users|home)/[A-Za-z0-9._-]+/' "$bin" | grep -vx '/home/linuxbrew/' | head -n 5 >&2
        fail "personal home path leaked into $bin"
    fi
}

check_macos_naming() {
    local file="$1"
    if LC_ALL=C grep -aiE "dar""win" "$file" >/dev/null 2>&1; then
        fail "found disallowed legacy macOS OS label in $file"
    fi
}

# Build host clack_packer once.
PACKER="$WORK/clack_packer"
cc -O2 -std=c11 -Wall -Wextra -Werror -I"$SRC/installer" "$SRC/installer/clack_packer.c" -o "$PACKER"

collect_runtime_specs() {
    local stage="$1"
    local -a specs=()
    for f in "$SRC"/runtime/clack_*; do
        local base
        base="$(basename "$f")"
        cp "$f" "$stage/share/clack/runtime/$base"
        specs+=("share/clack/runtime/$base")
    done
    for doc in LICENSE NOTICE PRIVACY.md; do
        if [ -f "$SRC/$doc" ]; then
            cp "$SRC/$doc" "$stage/share/clack/$doc"
            specs+=("share/clack/$doc")
        fi
    done
    printf '%s\n' "${specs[@]}"
}

build_macos_pkg() {
    local arch="$1"
    local arch_label="$2"
    local pkg_id="dev.clack.pkg.$arch"
    local pkg_name="Clack-$VERSION-macos-$arch.pkg"
    local comp_pkg="clack-component-$arch.pkg"
    local bdir="$WORK/macos-$arch"
    local bsrc="$bdir/source"
    local stage="$bdir/root"
    local res="$bdir/resources"

    [ -n "${CLACK_SIGN_IDENTITY:-}" ] || fail "set CLACK_SIGN_IDENTITY for macOS builds"
    [ -n "${CLACK_INSTALLER_SIGN_IDENTITY:-}" ] || fail "set CLACK_INSTALLER_SIGN_IDENTITY for macOS .pkg builds"

    log "Building macOS ($arch_label) -> $pkg_name"
    mkdir -p "$bsrc" "$stage/usr/local/bin" "$stage/usr/local/share/clack/runtime" "$res"
    cp -R "$SRC"/. "$bsrc/"

    cat > "$bdir/cc-wrapper" <<WRAP
#!/bin/sh
exec clang -arch $arch -mmacosx-version-min=$MIN_MACOS "\$@"
WRAP
    chmod +x "$bdir/cc-wrapper"

    MACOSX_DEPLOYMENT_TARGET="$MIN_MACOS" CC="$bdir/cc-wrapper" "$bsrc/build.sh" >/dev/null
    local bin="$stage/usr/local/bin/clack"
    cp "$bsrc/build/clack" "$bin"
    chmod 0755 "$bin"
    strip -x "$bin"

    check_no_home_paths "$bin"

    local min
    min="$(vtool -show-build "$bin" | awk '$1 == "minos" { print $2; exit }')"
    [ "$min" = "$MIN_MACOS" ] || fail "macOS $arch minos is ${min:-unknown}, expected $MIN_MACOS"

    codesign --force --options runtime --timestamp --identifier dev.clack.cli \
        --sign "$CLACK_SIGN_IDENTITY" "$bin"
    codesign --verify --strict "$bin"

    if [ "$arch" = "arm64" ] && [ -x "$bsrc/build/clack-host" ]; then
        local hbin="$stage/usr/local/bin/clack-host"
        cp "$bsrc/build/clack-host" "$hbin"
        chmod 0755 "$hbin"
        strip -x "$hbin"
        check_no_home_paths "$hbin"
        local hmin
        hmin="$(vtool -show-build "$hbin" | awk '$1 == "minos" { print $2; exit }')"
        [ "$hmin" = "$MIN_MACOS" ] || fail "macOS $arch clack-host minos is ${hmin:-unknown}, expected $MIN_MACOS"
        codesign --force --options runtime --timestamp --identifier dev.clack.host \
            --entitlements "$bsrc/compiler/clack-host.entitlements" \
            --sign "$CLACK_SIGN_IDENTITY" "$hbin"
        codesign --verify --strict "$hbin"
    fi

    cp "$SRC"/runtime/clack_* "$stage/usr/local/share/clack/runtime/"
    for doc in LICENSE NOTICE PRIVACY.md; do
        [ -f "$SRC/$doc" ] && cp "$SRC/$doc" "$stage/usr/local/share/clack/$doc"
    done
    chmod 0644 "$stage/usr/local/share/clack/runtime/"*
    for doc in LICENSE NOTICE PRIVACY.md; do [ -f "$stage/usr/local/share/clack/$doc" ] && chmod 0644 "$stage/usr/local/share/clack/$doc"; done

    pkgbuild \
        --root "$stage" \
        --identifier "$pkg_id" \
        --version "$VERSION" \
        --install-location "/" \
        --ownership recommended \
        --min-os-version "$MIN_MACOS" \
        --compression latest \
        "$bdir/$comp_pkg" >/dev/null

    for tpl in distribution.xml welcome.html conclusion.html; do
        sed \
            -e "s|@VERSION@|$VERSION|g" \
            -e "s|@ARCH_LABEL@|$arch_label|g" \
            -e "s|@HOST_ARCH@|$arch|g" \
            -e "s|@PKG_ID@|$pkg_id|g" \
            -e "s|@COMPONENT_PKG@|$comp_pkg|g" \
            "$SRC/installer/macos/$tpl.in" > "$bdir/$tpl"
        check_macos_naming "$bdir/$tpl"
    done
    mv "$bdir/welcome.html" "$res/welcome.html"
    mv "$bdir/conclusion.html" "$res/conclusion.html"
    cp "$SRC/LICENSE" "$res/LICENSE"

    productbuild \
        --distribution "$bdir/distribution.xml" \
        --resources "$res" \
        --package-path "$bdir" \
        --sign "$CLACK_INSTALLER_SIGN_IDENTITY" \
        --timestamp \
        "$OUT/$pkg_name" >/dev/null

    pkgutil --check-signature "$OUT/$pkg_name" >/dev/null
    log "Built & signed $OUT/$pkg_name ($(wc -c < "$OUT/$pkg_name" | tr -d ' ') bytes)"
}

ensure_linux_build_image() {
    local platform="$1"
    local tag="$2"
    if "$LINUX_RUNTIME" run --rm --platform "$platform" "$tag" sh -ec 'command -v gcc >/dev/null && command -v strip >/dev/null && test -f /usr/include/curl/curl.h' >/dev/null 2>&1; then
        return 0
    fi
    log "Preparing Linux build image $tag ($platform)..."
    local ctx="$WORK/img-$platform"
    mkdir -p "$ctx"
    cat > "$ctx/Dockerfile" <<'DOCKER'
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc libc6-dev binutils libcurl4-openssl-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*
DOCKER
    "$LINUX_RUNTIME" build --platform "$platform" -t "$tag" "$ctx" >/dev/null
}

build_linux_installer() {
    local arch="$1"
    local platform="$2"
    local tag="clack-installer-build-u22-$arch"
    local out_name="clack-installer-$VERSION-linux-$arch"
    local bdir="$WORK/linux-$arch"

    command -v "$LINUX_RUNTIME" >/dev/null 2>&1 || fail "$LINUX_RUNTIME is required for Linux builds"
    ensure_linux_build_image "$platform" "$tag"

    log "Building Linux ($arch) native ELF installer -> $out_name"
    mkdir -p "$bdir/out"
    cp -R "$SRC" "$bdir/source"

    "$LINUX_RUNTIME" run --rm --platform "$platform" \
        -v "$bdir:/work" \
        -e "CLACK_VER=$VERSION" \
        -e "CLACK_ARCH=$arch" \
        -e "OUT_NAME=$out_name" \
        "$tag" sh -euc '
            mkdir -p /tmp/clack-build/stage/bin /tmp/clack-build/stage/share/clack/runtime
            cp -R /work/source /tmp/clack-build/source
            cd /tmp/clack-build/source
            ./build.sh >/dev/null
            cp build/clack /tmp/clack-build/stage/bin/clack
            strip -s /tmp/clack-build/stage/bin/clack
            chmod 0755 /tmp/clack-build/stage/bin/clack

            cp runtime/clack_* /tmp/clack-build/stage/share/clack/runtime/
            for doc in LICENSE NOTICE PRIVACY.md; do
                [ -f "$doc" ] && cp "$doc" /tmp/clack-build/stage/share/clack/
            done

            gcc -O2 -std=c11 -Wall -Wextra -Werror -Iinstaller installer/clack_packer.c -o /tmp/clack-build/packer
            set -- "bin/clack:x"
            for f in runtime/clack_*; do
                set -- "$@" "share/clack/runtime/$(basename "$f")"
            done
            for doc in LICENSE NOTICE PRIVACY.md; do
                [ -f "$doc" ] && set -- "$@" "share/clack/$doc"
            done
            /tmp/clack-build/packer /tmp/clack-build/payload.clpk "$CLACK_VER" "linux-$CLACK_ARCH" /tmp/clack-build/stage "$@"

            gcc -Os -s -std=c11 -Wall -Wextra -Werror \
                -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-ident \
                -Iinstaller \
                -DCLACK_PAYLOAD_PATH="\"/tmp/clack-build/payload.clpk\"" \
                installer/clack_installer_unix.c \
                -o "/work/out/$OUT_NAME"
            chmod 0755 "/work/out/$OUT_NAME"
        '

    cp "$bdir/out/$out_name" "$OUT/$out_name"
    chmod 0755 "$OUT/$out_name"
    check_no_home_paths "$OUT/$out_name"
    log "Built $OUT/$out_name ($(wc -c < "$OUT/$out_name" | tr -d ' ') bytes)"
}

build_windows_installer() {
    local out_name="Clack-Setup-$VERSION-windows-x64.exe"
    local bdir="$WORK/windows-x64"
    local bsrc="$bdir/source"
    local stage="$bdir/stage"

    command -v x86_64-w64-mingw32-gcc >/dev/null 2>&1 || fail "x86_64-w64-mingw32-gcc is required for Windows builds"

    log "Building Windows (x64) native Win32 installer -> $out_name"
    mkdir -p "$bsrc" "$stage/bin" "$stage/share/clack/runtime"
    cp -R "$SRC"/. "$bsrc/"

    CC=x86_64-w64-mingw32-gcc "$bsrc/build.sh" >/dev/null
    cp "$bsrc/build/clack.exe" "$stage/bin/clack.exe"
    x86_64-w64-mingw32-strip -s "$stage/bin/clack.exe"
    check_no_home_paths "$stage/bin/clack.exe"

    local -a specs=("bin/clack.exe:x")
    while IFS= read -r line; do
        specs+=("$line")
    done < <(collect_runtime_specs "$stage")

    "$PACKER" "$bdir/payload.clpk" "$VERSION" "windows-x64" "$stage" "${specs[@]}"

    x86_64-w64-mingw32-windres -I "$SRC/installer" "$SRC/installer/clack_setup.rc" -o "$bdir/setup_res.o"
    x86_64-w64-mingw32-gcc -Os -s -std=c11 -Wall -Wextra -Werror \
        -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-ident \
        -static-libgcc \
        -I"$SRC/installer" \
        -DCLACK_PAYLOAD_PATH="\"$bdir/payload.clpk\"" \
        "$SRC/installer/clack_installer_win.c" \
        "$bdir/setup_res.o" \
        -o "$OUT/$out_name" \
        -ladvapi32

    check_no_home_paths "$OUT/$out_name"
    log "Built $OUT/$out_name ($(wc -c < "$OUT/$out_name" | tr -d ' ') bytes)"
}

for target in $TARGETS; do
    case "$target" in
        macos-arm64)  build_macos_pkg arm64  "macOS (Apple Silicon)" ;;
        macos-x86_64) build_macos_pkg x86_64 "macOS (Apple Intel)" ;;
        linux-x86_64) build_linux_installer x86_64 linux/amd64 ;;
        linux-arm64)  build_linux_installer arm64  linux/arm64 ;;
        windows-x64)  build_windows_installer ;;
        *) fail "unknown target: $target" ;;
    esac
done

(
    cd "$OUT"
    shasum -a 256 \
        Clack-*-macos-*.pkg \
        clack-installer-*-linux-* \
        Clack-Setup-*-windows-*.exe 2>/dev/null > SHA256SUMS || true
)

log "All requested installers staged in $OUT"
ls -lh "$OUT"
