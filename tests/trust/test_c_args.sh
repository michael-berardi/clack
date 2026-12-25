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
for how in "" "--release"; do
  "$clack" build $how -o "$tmp/raw" "$root/tests/trust/raw_pointers.cl" > "$tmp/log" 2>&1 || { echo "FAIL raw_pointers.cl $how"; cat "$tmp/log"; exit 1; }
  "$tmp/raw" | diff "$root/tests/trust/raw_pointers.txt" - || { echo "FAIL raw_pointers.cl $how"; exit 1; }
done
echo "ok   raw pointers"
decl='extern "C" { #[axiom] #[link_name("memset")] fn set(to: *mut u8, byte: i32, n: usize) -> *mut u8; } struct P { a: *mut i64 }'
handed="handed to a C function"
refuse "a read through one outside unsafe" CL3103 "$decl fn f(p: *const usize) -> usize { *p } fn main() {}"
refuse "a write through one outside unsafe" CL3103 "$decl fn f(p: *mut i64) { *p = 3; } fn main() {}"
refuse "a read through one in an option outside unsafe" CL3103 "$decl fn f(o: Option<*mut i64>) -> i64 { match o { Some(p) => *p, None => 0 } } fn main() {}"
echo "$decl fn f(p: &P) -> i64 { unsafe { *p.a } } fn main() { let mut n = 1u8; unsafe { let p = set(&mut n, 7, 1); println!(\"{}\", *p); *p = 9; println!(\"{}\", *p); } }" > "$tmp/through.cl"
[ "$("$clack" run "$tmp/through.cl" 2>&1 | tr '\n' ' ')" = "7 9 " ] && echo "ok   what an address says is read and written in unsafe" || { echo "FAIL through one"; "$clack" run "$tmp/through.cl"; exit 1; }
refuse "the address of a variable that is kept" "$handed" "$decl fn main() { let mut n = 1; let p = &mut n as *mut i32; }"
refuse "the address of a list that is kept" "$handed" "$decl fn main() { let v = vec![1u8]; let p = v.as_ptr(); }"
len='extern "C" { #[axiom] fn strlen(p: *const u8) -> usize; }'
refuse "a named address of a list that grows before the call" "$handed" "$len fn main() { let mut a = vec![65u8, 0]; let q = a.as_ptr(); a.push(1); let n = unsafe { strlen(q) }; }"
refuse "a named address that is used again after the list is gone" "$handed" "$len fn main() { let a = vec![65u8, 0]; let q = a.as_ptr(); let n = unsafe { strlen(q) }; drop(a); let m = unsafe { strlen(q) }; }"
refuse "a named address of what has another meaning at the call" "$handed" "$len fn main() { let a = b\"abc\\0\"; let q = a.as_ptr(); let a = 1; let n = unsafe { strlen(q) }; println!(\"{}\", a); }"
"$clack" run "$root/tests/trust/address_named.cl" 2>&1 | diff "$root/tests/trust/address_named.txt" - && echo "ok   a named address that is handed on in the next call" || { echo "FAIL address_named.cl"; exit 1; }
refuse "the address of a variable that is returned" "$handed" "$decl fn f(n: &mut i32) -> *mut i32 { n as *mut i32 } fn main() {}"
refuse "a list that is only lent, to be written" CL3008 "$decl fn f(v: &Vec<u8>) { unsafe { set(v.as_mut_ptr(), 1, 1); } } fn main() {}"
refuse "one to a type that is not there" "no type of this name" "$decl fn f(p: *const Nope) {} fn main() {}"
refuse "one that is given to C outside unsafe" CL3103 "$decl fn main() { let mut n = 1u8; set(&mut n as *mut u8, 0, 1); }"
echo "ok   what cannot be done with a raw pointer is refused"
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
# With options for C the whole headers of the system are read, which have a `struct rlimit` of their own: the program's is another.
mkdir -p "$tmp/tags/src"
printf '[package]\nname = "tags"\nversion = "0.1.0"\n[build]\nc_flags = ["-DNOTHING=1"]\n' > "$tmp/tags/clack.toml"
cat > "$tmp/tags/src/main.clack" <<'CL'
#[derive(Clone, Debug, PartialEq)]
struct rlimit { rlim_cur: u64, names: Vec<String> }
#[derive(Clone, Copy, Debug)]
enum timeval { Never, At(u64) }
struct div_t<T> { quot: T }
fn main() {
    let a = rlimit { rlim_cur: 3, names: vec!["a".to_string()] };
    let all = vec![a.clone(), a];
    println!("{:?} {:?} {:?} {}", all[0], timeval::At(2), timeval::Never, div_t { quot: 4 }.quot);
}
CL
"$clack" build -o "$tmp/t" "$tmp/tags" > "$tmp/log" 2>&1 || { echo "FAIL build of types named as C's"; cat "$tmp/log"; exit 1; }
[ "$("$tmp/t")" = 'rlimit { rlim_cur: 3, names: ["a"] } At(2) Never 4' ] && echo "ok   types named as those of C's headers" || { echo "FAIL types named as C's"; "$tmp/t"; exit 1; }
