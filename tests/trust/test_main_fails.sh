#!/usr/bin/env bash
# `fn main() -> Result<T, E>`: a program that fails says why, as Rust's do, and ends with 1. What succeeds says nothing.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-main.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
ends() {  # the exit code, what is said, the program
    local said code=0
    printf '%s\n' "$3" > "$tmp/m.cl"
    said=$("$clack" run "$tmp/m.cl" 2>&1) || code=$?
    [ "$code" = "$1" ] && [ "$said" = "$2" ] || { echo "FAIL $3"; echo "  code $code, said: $said"; bad=1; }
}
none='Error: Os { code: 2, kind: NotFound, message: "No such file or directory" }'
ends 1 "$none" 'fn main() -> std::io::Result<()> { std::fs::read("/none/x")?; Ok(()) }'
ends 1 "$none" 'use std::io; fn main() -> Result<(), io::Error> { if std::env::args().count() > 5 { return Ok(()); } std::fs::read("/none/x")?; Ok(()) }'
ends 1 "$none" 'fn main() -> Result<(), Box<dyn std::error::Error>> { std::fs::read("/none/x")?; Ok(()) }'
ends 1 "$none" '#[tokio::main] async fn main() -> Result<(), std::io::Error> { tokio::fs::read("/none/x").await?; Ok(()) }'
ends 1 'Error: E { n: 4 }' '#[derive(Debug)] struct E { n: i32 } fn main() -> Result<(), E> { Err(E { n: 4 }) }'
ends 3 '' '#[derive(Debug)] enum E { A } fn main() -> Result<i32, E> { if std::env::args().count() > 5 { return Err(E::A); } Ok(3) }'
ends 0 'fine' 'fn main() -> std::io::Result<()> { println!("fine"); Ok(()) }'
ends 1 'a text as it is' 'fn main() -> Result<(), String> { Err("a text as it is".to_string()) }'
[ $bad = 0 ] && echo "ok   main says why it failed"
exit $bad
