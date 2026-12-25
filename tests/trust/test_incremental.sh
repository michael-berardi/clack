#!/usr/bin/env bash
# `clack check` after an edit looks only at what the edit can have changed (compiler/slice.c), and says what a check of everything says.
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=$PWD/build/clack; HERE=$PWD/tests/trust/incremental; WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache
P=$WORK/p; mkdir -p "$P/src"
fresh() {
  printf 'name = "p"\nversion = "0.1.0"\nentry = "src/main.cl"\n' > "$P/clack.toml"
  cat > "$P/src/main.cl" <<'T'
mod shapes;
mod words;
use shapes::Shape;
const WIDE: i64 = 4;
fn twice(n: i64) -> i64 { n * 2 }
fn size() -> i64 { twice(WIDE) }
fn main() {
    let s = Shape::new(size());
    let kept = words::first("a b".to_string());
    println!("{} {} {}", s.area(), kept, words::count("a b"));
}
T
  cat > "$P/src/shapes.cl" <<'T'
pub struct Shape { side: i64 }
impl Shape {
    pub fn new(side: i64) -> Shape { Shape { side } }
    pub fn area(&self) -> i64 { self.side * self.side }
}
T
  cat > "$P/src/words.cl" <<'T'
pub fn longer<'a>(a: &'a str, b: &'a str) -> &'a str { if a.len() > b.len() { a } else { b } }
pub fn first(s: String) -> String { let t = longer(&s, "x"); t.to_string() }
pub fn count(s: &str) -> usize { s.split(' ').count() }
T
}
# says WANT TEXT: the check ends with 0 or 1, its output has TEXT, and so does a check of everything
says() {
  local got=0; "$CLACK" check -v "$P" > "$WORK/out" 2>&1 || got=$?
  [ $got = "$1" ] || { cat "$WORK/out"; echo "FAIL $3: $got"; exit 1; }
  grep -qF -- "$2" "$WORK/out" || { cat "$WORK/out"; echo "FAIL $3: no '$2'"; exit 1; }
  got=0; "$CLACK" check --no-cache "$P" > "$WORK/all" 2>&1 || got=$?
  [ $got = "$1" ] || { cat "$WORK/all"; echo "FAIL $3: a check of everything gives $got"; exit 1; }
}
edit() { python3 - "$P/src/$1" "$2" "$3" <<'T'
import sys
s=open(sys.argv[1]).read(); assert sys.argv[2] in s,sys.argv[2]; open(sys.argv[1],'w').write(s.replace(sys.argv[2],sys.argv[3],1))
T
}
fresh; says 0 "checked all 8 functions" first
says 0 "checked 0 of 8" unchanged
edit main.cl "n * 2" "n * 3"; says 0 "checked 1 of 8" "the inside of a function"
edit main.cl "n * 3" "n * true"; says 1 "main.cl:5" "a fault"
says 1 "main.cl:5" "the fault is still there"
edit main.cl "n * true" "n * 3"; says 0 "checked 0 of 8" "as it was before the fault"
edit main.cl "twice(n: i64)" "twice(n: i32)"; says 1 "main.cl:" "another parameter type: its caller, and itself"
edit main.cl "twice(n: i32)" "twice(n: i64)"
edit shapes.cl "side: i64 }" "side: i32 }"; says 1 "shapes.cl:" "another field type"
edit shapes.cl "side: i32 }" "side: i64 }"
edit shapes.cl "pub fn area" "pub fn surface"; says 1 "main.cl:10" "a method has another name, in another file"
edit shapes.cl "pub fn surface" "pub fn area"
edit main.cl "WIDE: i64" "WIDE: bool"; says 1 "main.cl:" "a constant of another type"
edit main.cl "WIDE: bool" "WIDE: i64"
edit words.cl "pub fn count" "fn gone() {} pub fn count"; says 0 "of 9" "one more function"
edit words.cl "fn gone() {} " ""; says 0 "of 8" "one less"
# What a function lends decides what its callers may do: the edit is in `longer`, the fault in `first`.
edit words.cl "let t = longer(&s, \"x\"); t.to_string()" "let t = longer(&s, \"x\"); drop(s); t.to_string()"; says 1 "words.cl:2" "used after it was dropped"
edit words.cl "drop(s); " ""; says 0 "" "and back"
edit words.cl "{ if a.len() > b.len() { a } else { b } }" "{ let _ = a; b }"; says 0 "" "lends less"
# A file that is written again with the same words is no edit; one that is gone is a fault.
cp "$P/src/words.cl" "$WORK/w"; rm "$P/src/words.cl"; says 1 "" "a file is gone"
cp "$WORK/w" "$P/src/words.cl"; says 0 "checked 0 of 8" "and there again"
# Of the same length, and with the old time of change.
touch -r "$P/src/main.cl" "$WORK/then"
edit main.cl "Shape::new(size())" "Shape::new(sise())"; touch -r "$WORK/then" "$P/src/main.cl"; says 1 "main.cl:8" "same length, same time"
edit main.cl "sise()" "size()"
# What is read with env! and include_str! is a part of the question.
edit main.cl "fn main() {" 'const NOTE: &str = include_str!("note.txt"); fn main() { println!("{}{}", NOTE, WIDE);'
says 1 "" "the file to include is not there"; echo hello > "$P/src/note.txt"; says 0 "" "now it is"; rm "$P/src/note.txt"; says 1 "" "and gone again"
# what is only there for tests is read, too
fresh; printf '#[cfg(test)]\nmod tests { #[test] fn fine() { assert_eq!(super::count("a"), 1); } }\n' >> "$P/src/words.cl"; says 0 "checked all" "a test"
edit words.cl "assert_eq!(super::count(\"a\"), 1);" "let s = Shape { 0 };"; says 1 "words.cl:5" "a test that cannot be read"
edit words.cl "let s = Shape { 0 };" "let s = 1;"; says 0 "" "and one that can"
# what takes a closure is checked where it is called, and so is what calls that, if it takes one, too
fresh
cat >> "$P/src/words.cl" <<'T'
fn pick(all: &[i64], fits: &dyn Fn(&i64) -> bool) -> i64 { let mut best = 0; for n in all { if fits(n) { best = *n; } } best }
fn each(all: &[i64], twist: &dyn Fn(&i64) -> bool) -> i64 { pick(all, &|n| twist(n)) + 1 }
pub fn odd(all: &[i64]) -> i64 { each(all, &|n| *n % 2 == 1) }
T
edit main.cl 'words::count("a b"));' 'words::count("a b")); println!("{}", words::odd(&[1, 2]));'
says 0 "" "functions that take a closure"
edit words.cl "let mut best = 0;" "let best = 0;"; says 1 "words.cl:4" "a fault in a function that is only checked two calls further"
edit words.cl "let best = 0;" "let mut best = 0;"; says 0 "" "and it is gone"
edit words.cl "fn pick(all" "fn pick(zq: i64, all"; says 1 "words.cl:5" "another parameter there"
edit words.cl "fn pick(zq: i64, all" "fn pick(all"; says 0 "" "and it is gone, too"
# Random edits, against a check of everything.
for p in datetime sqlite pty; do
  python3 "$HERE/edits.py" "$CLACK" "$PWD/library/$p" 5 60 "$WORK/e" > "$WORK/out" 2>&1 || { cut -c1-900 "$WORK/out"; echo "FAIL edits of $p"; exit 1; }
done
echo "incremental: ok"
