#!/usr/bin/env bash
# What a C function needs: #[cfg(target_os)], #[link_name] with its texts, bytes and callbacks, and on a Mac Objective-C messages.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-c-args.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
cat > "$tmp/a.cl" <<'CL'
#[cfg(target_os = "macos")] const HERE: i32 = 1;
#[cfg(target_os = "linux")] const HERE: i32 = 2;
#[cfg(target_os = "windows")] const HERE: i32 = 3;
#[cfg(target_os = "windows")] struct Gone { x: NoSuchType }
extern "C" {
    #[axiom] #[link_name("strlen")] fn length(s: &str) -> usize;
    #[axiom] #[link_name("memchr")] fn find(bytes: &Vec<u8>, byte: i32, n: usize) -> usize;
    #[axiom] #[link_name("abs")] fn small(n: i32) -> i32;
    #[axiom] #[link_name("abs")] fn wide(n: i64) -> i32;
}
fn main() {
    let bytes: Vec<u8> = vec![1u8, 2u8, 3u8];
    let text = String::from("four");
    unsafe {
        println!("{} {} {}", HERE > 0, length("hello"), length(&text));
        println!("{} {} {}", find(&bytes, 2, 3) != 0, small(-4), wide(-5));
    }
}
CL
"$clack" build -o "$tmp/a" "$tmp/a.cl" > "$tmp/log" 2>&1 || { echo "FAIL build"; cat "$tmp/log"; exit 1; }
[ "$("$tmp/a" | tr '\n' ' ')" = "true 5 4 true 4 5 " ] && echo "ok   cfg, link_name, texts and bytes" || { echo "FAIL output"; "$tmp/a"; exit 1; }
printf 'extern "C" { #[axiom] #[link_name("strlen")] fn length(s: &str) -> usize; }\nfn main() { unsafe { println!("{}", length("a\\0b")); } }\n' > "$tmp/nul.cl"
"$clack" build -o "$tmp/nul" "$tmp/nul.cl" > "$tmp/log" 2>&1 || { echo "FAIL build"; cat "$tmp/log"; exit 1; }
if "$tmp/nul" > "$tmp/log" 2>&1 || ! grep -q "NUL byte" "$tmp/log"; then echo "FAIL a NUL inside is not refused"; cat "$tmp/log"; exit 1; fi
echo "ok   a text with a NUL inside is refused"
refuse() {  # what, what the message says, a program
  echo "$3" > "$tmp/r.cl"
  if "$clack" build -o "$tmp/r" "$tmp/r.cl" > "$tmp/log" 2>&1 || ! grep -q "$2" "$tmp/log"; then echo "FAIL $1"; cat "$tmp/log"; exit 1; fi
}
decl='extern "C" { #[axiom] #[link_name("signal")] fn on(sig: i32, handler: fn(i32)) -> usize; }'
refuse "a callback of another type" "a callback is the name" "$decl fn h(x: i64) {} fn main() { unsafe { on(1, h); } }"
refuse "a callback that returns something" "a callback is the name" "$decl fn h(x: i32) -> i32 { x } fn main() { unsafe { on(1, h); } }"
refuse "a call outside unsafe" CL3103 "$decl fn h(x: i32) {} fn main() { on(1, h); }"
refuse "a link name that is no symbol" CL5003 'extern "C" { #[axiom] #[link_name("a b")] fn f(); } fn main() {}'
echo "ok   refused"
if [ "$(uname -s)" = Darwin ]; then
  mkdir -p "$tmp/objc/src"
  printf '[package]\nname = "objc"\nversion = "0.1.0"\nlink_libs = ["objc"]\n' > "$tmp/objc/clack.toml"
  cat > "$tmp/objc/src/main.clack" <<'CL'
extern "C" {
    #[axiom] #[link_name("objc_getClass")] fn class_of(name: &str) -> usize;
    #[axiom] #[link_name("sel_registerName")] fn selector(name: &str) -> usize;
    #[axiom] #[link_name("objc_msgSend")] fn send(to: usize, what: usize) -> usize;
    #[axiom] #[link_name("objc_msgSend")] fn send_bool(to: usize, what: usize, of: usize) -> bool;
}
fn main() {
    unsafe {
        let class = class_of("NSObject");
        let one = send(send(class, selector("alloc")), selector("init"));
        println!("{} {}", one != 0, send_bool(one, selector("isKindOfClass:"), class));
        send(one, selector("release"));
    }
}
CL
  "$clack" build -o "$tmp/o" "$tmp/objc" > "$tmp/log" 2>&1 || { echo "FAIL build of messages"; cat "$tmp/log"; exit 1; }
  [ "$("$tmp/o")" = "true true" ] && echo "ok   Objective-C messages" || { echo "FAIL messages"; "$tmp/o"; exit 1; }
fi
