#!/usr/bin/env bash
# env!("CARGO_PKG_..") and cfg!(feature = "..") in a package speak of that package, as with cargo, not of the project that uses it.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(cd "$(mktemp -d)" && pwd -P); trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/top/src" "$tmp/low/src"
printf '[package]\nname = "top"\nversion = "1.0.0"\n[features]\ndefault = ["mine"]\n[dependencies]\nlow = { path = "../low" }\n' > "$tmp/top/clack.toml"
printf '[package]\nname = "low"\nversion = "2.5.1"\n[features]\ndefault = [\n  "own",\n  "more",\n]\nother = []\n' > "$tmp/low/clack.toml"
cat > "$tmp/low/src/lib.clack" <<'P'
mod deep;
pub fn says() -> String { format!("{} {} {} {} {} {}", env!("CARGO_PKG_NAME"), env!("CARGO_PKG_VERSION"), cfg!(feature = "own"), cfg!(feature = "more"), cfg!(feature = "other"), cfg!(feature = "mine")) }
pub fn below() -> &'static str { deep::VERSION }
pub fn place() -> &'static str { env!("CARGO_MANIFEST_DIR") }
P
echo 'pub const VERSION: &str = concat!("v", env!("CARGO_PKG_VERSION"));' > "$tmp/low/src/deep.clack"
echo 'fn main() { println!("{} {} {} {}", env!("CARGO_PKG_NAME"), env!("CARGO_PKG_VERSION"), cfg!(feature = "mine"), cfg!(feature = "own")); println!("{}", low::says()); println!("{}", low::below()); println!("{}", low::place().ends_with("/low")); }' > "$tmp/top/src/main.clack"
want=$'top 1.0.0 true false\nlow 2.5.1 true true false false\nv2.5.1\ntrue'
got=$("$clack" run "$tmp/top"); [ "$got" = "$want" ] || { echo "FAIL a package's own name, version and features:"; echo "$got"; exit 1; }
# A new version of the package is seen, also with the cache on.
sed -i.old 's/2\.5\.1/2.6.0/' "$tmp/low/clack.toml"
got=$("$clack" run "$tmp/top"); [ "$got" = "${want//2.5.1/2.6.0}" ] || { echo "FAIL the package's version changed:"; echo "$got"; exit 1; }
echo "ok   a package has its own name, version, folder and features"
