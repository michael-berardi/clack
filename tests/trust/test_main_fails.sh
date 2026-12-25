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
ends 1 'why' "fn main() -> Result<(), &'static str> { Err(\"why\") }"
ends 1 'why' 'type S = String; fn main() -> Result<(), S> { Err("why".to_string()) }'
ends 1 "$none" 'type Res = Result<(), std::io::Error>; fn main() -> Res { std::fs::read("/none/x")?; Ok(()) }'
ends 5 '' 'type Code = i32; fn main() -> Code { 5 }'
# What is no Result has nothing to say, whatever its name.
ends 3 'bye' 'fn main() -> ! { println!("bye"); std::process::exit(3) }'
ends 7 '' 'type Code = u32; fn main() -> Code { 7 }'
ends 7 '' 'type Code = u16; type Mine = Code; fn main() -> Mine { 7 }'
ends 1 '' 'type Fine = bool; fn main() -> Fine { true }'
ends 0 'x' 'struct Done { n: i32 } fn main() -> Done { println!("x"); Done { n: 4 } }'
ends 0 'x' 'fn main() -> Vec<i32> { println!("x"); vec![1] }'
ends 0 'x' 'fn main() -> String { println!("x"); "s".to_string() }'
ends 1 "$none" 'mod own { pub type Res<T> = Result<T, std::io::Error>; pub type Unit = Res<()>; } use own::Unit as Mine; fn main() -> Mine { std::fs::read("/none/x")?; Ok(()) }'
ends 1 "$none" 'type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>; fn main() -> Result<()> { std::fs::read("/none/x")?; Ok(()) }'
ends 1 'Error: Error' 'fn main__body() -> i32 { 3 } fn main() -> Result<(), std::fmt::Error> { assert_eq!(main__body(), 3); Err(std::fmt::Error) }'
# Who calls a `main` gets what it gives, and nothing is said.
ends 0 'true' 'use std::cell::Cell; thread_local! { static N: Cell<i32> = Cell::new(0); } fn main() -> Result<(), std::fmt::Error> { N.with(|n| n.set(n.get() + 1)); if N.with(|n| n.get()) > 1 { return Err(std::fmt::Error); } println!("{}", main().is_err()); Ok(()) }'
printf '%s\n' 'pub struct Quiet { pub n: i32 }' '#[derive(Debug)] pub struct Loud { pub n: i32 }' 'pub fn main() -> Result<(), Quiet> { Err(Quiet { n: 1 }) }' 'pub mod more { pub fn main() -> Result<(), super::Loud> { Err(super::Loud { n: 1 }) } }' > "$tmp/cli.cl"
ends 0 'true true' 'mod cli; fn main() { println!("{} {}", cli::main().is_err(), cli::more::main().is_err()); }'
[ $bad = 0 ] && echo "ok   main says why it failed"
exit $bad
