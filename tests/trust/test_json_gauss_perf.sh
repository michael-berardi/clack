#!/usr/bin/env bash
# JSON: what shares memory behaves like a copy, the fast writer and reader give the same bytes and messages as before, and `clack -e` with
# from_str, fs::walk and process::sh. Ends with times; OLD=<another clack> shows those of its programs, too.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack=${CLACK:-$root/build/clack}; case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
OLD=${OLD:-}; case "$OLD" in ''|/*) ;; *) OLD="$PWD/$OLD";; esac
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0
ulimit -c 0
fail() { echo "FAIL $*"; exit 1; }
cc=${CC:-cc}; printf 'int main(void){return 0;}\n' > "$tmp/t.c"; asan=; tsan=
"$cc" -fsanitize=address,undefined "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null && asan=1
"$cc" -fsanitize=thread "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null && tsan=1

# 1. Views against copies that share nothing, with changes in any order, on one thread and on several
cat > "$tmp/views.c" <<'C_END'
/* Copies of parts of Json values against copies that share nothing: the same changes in both, in any order, and the originals go at any time. */
#include "clack_rt.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define S(x) ((ClackString){(char *)(x), strlen(x), 0})
static _Thread_local unsigned long long r = 88172645463325252ull;
static unsigned rnd(unsigned n) { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (unsigned)(r % n); }
static ClackJson *made(int d) {
    char k[400];
    switch (rnd(d > 0 ? 9 : 5)) {
    case 0: return clack_json_null(); case 1: return clack_json_bool(rnd(2)); case 2: return clack_json_int((int64_t)(r * 7) >> rnd(60)); case 3: return clack_json_float(rnd(1000) / 8.0 + 0.0625);
    case 4: { int n = snprintf(k, sizeof k, "t%u\"\\\n%u", rnd(9), rnd(99999)); if (!rnd(4)) { memset(k + n, 'x', 300); k[n + 300] = 0; } return clack_json_str(S(k)); }
    case 5: case 6: { ClackJson *v = clack_json_array(); for (int n = rnd(d > 2 ? 30 : 7); n; --n) clack_json_array_push(v, made(d - 1)); return v; }
    default: { ClackJson *v = clack_json_object(); for (int n = rnd(d > 2 ? 40 : 7); n; --n) { snprintf(k, 32, "k%u%s", rnd(50), rnd(9) ? "" : "\"\n"); clack_json_object_set(v, S(k), made(d - 1)); } return v; }
    }
}
static ClackJson *apart(const ClackJson *v) { ClackString s = clack_json_stringify(v); ClackJson *p = clack_json_parse(s, NULL); assert(p); clack_str_drop(&s); return p; }
static void same(ClackJson *a, ClackJson *b) {
    ClackString p = clack_json_stringify(a), q = clack_json_stringify(b);
    if (!clack_str_eq(p, q)) { printf("%.300s\n%.300s\n", p.data, q.data); abort(); }
    clack_str_drop(&p); clack_str_drop(&q); assert(clack_json_eq(a, b) && clack_json_eq(b, a));
}
enum { MANY = 12 };
static ClackJson *is[MANY], *should[MANY];
static ClackJson *big(void) { ClackJson *v, *p; do { v = made(4); p = apart(v); clack_json_free(v); if (p->kind < 5 || p->len < 8) { clack_json_free(p); p = NULL; } } while (!p); return p; }
static void down(ClackJson **x, ClackJson **y) { while ((*x)->kind >= 5 && (*x)->len && rnd(3)) { unsigned i = rnd((unsigned)(*x)->len); *x = clack_json_at(*x, i); *y = clack_json_at(*y, i); assert((*x)->kind == (*y)->kind && (*x)->len == (*y)->len); } }
static void change(ClackJson *x, ClackJson *y) {
    down(&x, &y); ClackJson *n = made(2), *m = apart(n); char k[32]; snprintf(k, 32, "k%u", rnd(60));
    if (x->kind == CLACK_JSON_ARRAY) { if (x->len && rnd(2)) { size_t i = rnd((unsigned)x->len); clack_json_array_set(x, i, n); clack_json_array_set(y, i, m); } else { clack_json_array_push(x, n); clack_json_array_push(y, m); } }
    else if (x->kind == CLACK_JSON_OBJECT && rnd(3)) { clack_json_object_set(x, S(k), n); clack_json_object_set(y, S(k), m); assert(clack_json_object_has(x, S(k))); }
    else { if (x->kind == CLACK_JSON_OBJECT) assert(clack_json_object_remove(x, S(k)) == clack_json_object_remove(y, S(k))); clack_json_free(n); clack_json_free(m); }
}
/* Two threads, each with its own value, which began as one: what one of them changes, the other never sees. */
static ClackJson *shared;
static void *reads(void *own) {
    ClackJson *v = own; ClackString was = clack_json_stringify(v); r = (unsigned long long)(uintptr_t)v | 1;
    for (int i = 0; i < 60; ++i) {
        ClackJson *c = clack_json_clone(v), *x = v, *y = v; down(&x, &y); ClackJson *part = clack_json_clone(x);
        ClackString s = clack_json_stringify(v), t = clack_json_stringify(c); assert(clack_str_eq(s, was) && clack_str_eq(t, was)); clack_str_drop(&s); clack_str_drop(&t);
        if (i & 1) { ClackJson *d = apart(c); change(c, d); same(c, d); clack_json_free(d); }
        ClackJson *o = shared; for (int k = 0; k < 4 && o->kind >= 5 && o->len; ++k) o = clack_json_at(o, rnd((unsigned)o->len));
        clack_json_free(part); clack_json_free(c);
    }
    clack_str_drop(&was); clack_json_free(v); return NULL;
}
int main(void) {
    for (int round = 0; round < 3000; ++round) {
        for (int i = 0; i < MANY; ++i) if (!is[i] && !rnd(3)) { is[i] = big(); should[i] = apart(is[i]); }
        for (int step = 0; step < 12; ++step) {
            int i = (int)rnd(MANY), j = (int)rnd(MANY); if (!is[i]) continue;
            unsigned how = rnd(8);
            if (how < 3) change(is[i], should[i]);
            else if (how < 6 && i != j) { ClackJson *x = is[i], *y = should[i]; if (rnd(3)) down(&x, &y); ClackJson *c = clack_json_clone(x), *d = apart(y); if (is[j]) { clack_json_free(is[j]); clack_json_free(should[j]); } is[j] = c; should[j] = d; }
            else if (how == 6) { clack_json_free(is[i]); clack_json_free(should[i]); is[i] = should[i] = NULL; }
            else if (i != j && is[j] && is[j]->kind == CLACK_JSON_ARRAY) { clack_json_array_push(is[j], clack_json_clone(is[i])); clack_json_array_push(should[j], apart(should[i])); }
            if (is[j] && !rnd(4)) { same(is[j], should[j]); ClackVec a = clack_json_keys(is[j]), b = clack_json_keys(should[j]); assert(a.len == b.len); for (size_t k = 0; k < a.len; ++k) { clack_str_drop((ClackString *)(void *)a.data + k); clack_str_drop((ClackString *)(void *)b.data + k); } clack_vec_drop(&a); clack_vec_drop(&b); }
        }
        for (int i = 0; i < MANY; ++i) if (is[i]) { ClackString s = clack_json_stringify(is[i]); bool large = s.len > 400000; clack_str_drop(&s); same(is[i], should[i]); if (large) { clack_json_free(is[i]); clack_json_free(should[i]); is[i] = should[i] = NULL; } }
    }
    for (int i = 0; i < MANY; ++i) if (is[i]) { clack_json_free(is[i]); clack_json_free(should[i]); }
    for (int round = 0; round < 60; ++round) {
        pthread_t t[4]; ClackJson *mine = big(), *model = apart(mine); shared = apart(mine);
        ClackJson *common = clack_json_clone(shared); clack_json_free(shared); shared = common;
        for (int i = 0; i < 4; ++i) assert(!pthread_create(&t[i], NULL, reads, clack_json_clone(mine)));
        for (int i = 0; i < 6; ++i) { change(mine, model); same(mine, model); }
        clack_json_free(mine); clack_json_free(model);
        for (int i = 0; i < 4; ++i) pthread_join(t[i], NULL);
        clack_json_free(shared);
    }
    puts("ok");
    return 0;
}
C_END
views() {
  "$cc" -std=c11 -g -Wall -Wextra -Werror -Wno-unused-parameter "-I$root/runtime" "$@" "$tmp/views.c" "$root/runtime/clack_rt.c" -lm -lpthread -o "$tmp/views"
  [ "$("$tmp/views" 2>&1 | tee "$tmp/log" | head -40)" = ok ] || { head -60 "$tmp/log"; fail "views $*"; }
}
views -O2
[ -z "$asan" ] || views -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined
[ -z "$tsan" ] || views -O1 -fsanitize=thread
echo "ok   views of Json are copies to whoever looks"

# 2. The same in the language, and what the typed writer and reader give
cat > "$tmp/sem.cl" <<'CL_END'
fn touch(j: &Json) { j.push(std::Json::int(99)); }
fn build() -> Json {
    let mut s = String::from("{\"model\":\"m\",\"messages\":[");
    for i in 0..60 { if i > 0 { s.push(','); } s.push_str(&format!("{{\"role\":\"user\",\"n\":{},\"content\":\"{}\",\"parts\":[1,[2,3]]}}", i, "x".repeat(100))); }
    s.push_str("],\"e\":[],\"o\":{}}");
    std::json::parse(&s).unwrap()
}
fn inner() -> Json { let d = build(); let v = d.get("messages"); v.clone() }
fn main() {
    let mut obj = build();
    let mut v = obj.get("messages");
    let w = v.clone();
    v.push(std::Json::str("mine"));
    println!("{} {} {}", obj.get("messages").len(), v.len(), w.len());
    obj.get("messages").push(std::Json::int(1)); touch(obj.get("messages"));
    println!("{} {} {}", obj.get("messages").len(), v.len(), w.len());
    w.at(3).set("n", std::Json::str("changed")); w.at(3).get("parts").at(1).push(std::Json::int(4));
    println!("{} {} {}", obj.get("messages").at(3).get("n").to_string(), v.at(3).get("n").to_string(), w.at(3).stringify().len());
    let a = inner(); let b = a.clone(); let c = b.at(5).clone(); a.at(5).remove("role");
    println!("{} {} {} {}", a.at(5).has("role"), b.at(5).has("role"), c.has("role"), b == a);
    println!("{} {}", c.get("content").as_str().len(), b.at(59).keys().len());
    let mut all: Vec<Json> = Vec::new();
    for i in 0..50 { let mut d = b.clone(); if i % 2 == 0 { d.push(std::Json::int(i)); } all.push(d); b.push(std::Json::int(i)); }
    let mut n = 0usize; for d in all.iter() { n += d.len(); } println!("{} {}", n, b.len());
    let t = obj.clone(); let h = std::task::spawn_blocking(move || { let mut k = 0usize; for i in 0..200 { k += t.get("messages").at(i % 60).get("content").as_str().len(); } k });
    for i in 0..50 { obj.get("messages").push(std::Json::int(i)); }
    println!("{:?} {}", h.await, obj.get("messages").len());
    obj.set("messages", obj.get("messages").clone()); println!("{}", std::crypto::sha256::str(std::json::stringify_canonical(obj)));
}
CL_END
cat > "$tmp/sem.txt" <<'TXT_END'
60 61 60
61 61 60
3 3 162
false true true false
100 4
4250 110
Ok(20000) 111
c7fb7af383988e583945865006bc6b8312291d5e6022393c7457143e5aa8f3b2
TXT_END
cat > "$tmp/typed.cl" <<'CL_END'
use serde::{Serialize, Deserialize};
use std::collections::HashMap;
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
struct In { #[serde(default)] x: i32, #[serde(alias = "why", alias = "y2")] y: f64 }
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq)]
#[serde(tag = "kind")]
enum Tagged { A { one: u8 }, B(In), C }
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq)]
enum Out { Unit, New(i64), Two(u8, String), Named { #[serde(skip_serializing_if = "Option::is_none")] a: Option<u8>, b: bool } }
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq)]
struct Rec {
    #[serde(skip_serializing_if = "Option::is_none")] first: Option<u32>,
    id: u64, ts: i64, #[serde(rename = "odd \"name\"\t\\")] text: String, ok: bool, f: f64, g: f32, tags: Vec<String>,
    #[serde(skip_serializing_if = "Vec::is_empty", default)] more: Vec<In>,
    #[serde(flatten)] inner: In, last: Option<String>, t: Tagged, o: Out, m: HashMap<String, i32>, c: char, abc: u8, abd: i16,
    #[serde(flatten)] rest: HashMap<String, serde_json::Value>,
}
#[derive(Serialize, Deserialize, Debug, PartialEq)]
struct Few { #[serde(skip_serializing_if = "Option::is_none")] a: Option<u8>, #[serde(skip_serializing_if = "Option::is_none")] b: Option<u8> }
fn rec(i: u64, text: String) -> Rec {
    let mut m = HashMap::new(); m.insert("k".to_string(), i as i32);
    let mut rest = HashMap::new(); if i % 3 == 0 { rest.insert("zz".to_string(), serde_json::Value::Null); }
    let t = match i % 3 { 0 => Tagged::A { one: 1 }, 1 => Tagged::B(In { x: 2, y: 0.5 }), _ => Tagged::C };
    let o = match i % 5 { 0 => Out::Unit, 1 => Out::New(-5), 2 => Out::Two(1, "é\u{1}".to_string()), 3 => Out::Named { a: None, b: true }, _ => Out::Named { a: Some(3), b: false } };
    let mut more = Vec::new(); if i % 2 == 0 { more.push(In { x: 1, y: 1e300 }); }
    Rec { first: if i % 4 == 0 { Some(1) } else { None }, id: i.wrapping_mul(0x9E3779B97F4A7C15) >> (i % 64), ts: (i.wrapping_mul(0x9E3779B97F4A7C15) as i64) >> (i % 63), text: text, ok: i % 2 == 0, f: f64::from_bits(i.wrapping_mul(0x9E3779B97F4A7C15)), g: i as f32 / 7.0, tags: vec!["a".to_string(), "".to_string()], more: more, inner: In { x: 9, y: 1e-7 }, last: None, t: t, o: o, m: m, c: 'ß', abc: 7, abd: -8, rest: rest }
}
fn main() {
    let odd = ["\"", "\\", "\n", "\u{1f}", "\u{7f}", "é", "😀", "\u{0}", " ", "~"];
    let mut h = 0u64;
    for n in 0..70u64 { for at in 0..n + 1 {
        let mut s = String::new(); for k in 0..n { s.push((97 + (k % 26) as u8) as char); }
        let t = format!("{}{}{}", &s[..at as usize], odd[((n + at) % 10) as usize], &s[at as usize..]);
        let r = rec(n * 71 + at, t);
        let j = match serde_json::to_string(&r) { Ok(j) => j, Err(e) => { println!("{}", e); continue; } };
        let p = serde_json::to_string_pretty(&r).unwrap();
        for b in j.bytes() { h = (h ^ b as u64).wrapping_mul(0x100000001b3); } for b in p.bytes() { h = (h ^ b as u64).wrapping_mul(0x100000001b3); }
        if r.f.is_finite() { let x: Rec = serde_json::from_str(&j).unwrap(); assert!(x == r, "{}", j); let y: Rec = serde_json::from_str(&p).unwrap(); assert!(y == r); let z: Rec = serde_json::from_str(&j.replace(",", ", ").replace(":", ": ")).unwrap_or(r.clone()); assert!(z.id == r.id); }
        for cut in 0..8u64 { let end = (n * 13 + at * 7 + cut * 97) as usize % j.len(); if j.is_char_boundary(end) { let e: Result<Rec, serde_json::Error> = serde_json::from_str(&j[..end]); let m = format!("{:?}", e.is_err()) + &match e { Ok(_) => String::new(), Err(e) => e.to_string() }; for b in m.bytes() { h = (h ^ b as u64).wrapping_mul(0x100000001b3); } } }
        if n == 20 && at % 7 == 0 { println!("{}\n{}", j, p); }
    } }
    println!("{}", h);
    println!("{} {} {}", serde_json::to_string(&Few { a: None, b: None }).unwrap(), serde_json::to_string(&Few { a: None, b: Some(1) }).unwrap(), serde_json::to_string_pretty(&Few { a: Some(1), b: Some(1) }).unwrap());
    for s in ["{\"x\":1,\"y\":1,\"y\":2}", "{\"y2\":1,\"x\":3}", "{\"why\":1.5}", "{\"x\":1}", "{\"x\":01,\"y\":1}", "{\"x\":-0,\"y\":1}", "{\"x\":1,}", "{\"x\":1 ,\"y\" :2}", "{\"x\":2147483648,\"y\":1}", "{\"x\":1.0,\"y\":1}", "{\"x\":1,\"y\":123456789012345678901234567890}", "{\"x\":1,\"y\":0.1234567890123456789012}", "{\"x\":1,\"y\":1e400}", "{\"\\u0078\":4,\"y\":-1e-3}", "[1,2]", "[1]", "[1,2,3]", "{\"x\":1,\"y\":2}x", "{\"x\":99999999999999999999,\"y\":2}", "{\"x\":123456789,\"y\":12345678}"] {
        let r: Result<In, serde_json::Error> = serde_json::from_str(s); match r { Ok(v) => println!("{:?}", v), Err(e) => println!("{}", e) }
    }
}
CL_END
# The hash is of what Clack 0.10.13 wrote.
runs() {
  "$@" -o "$tmp/sem" "$tmp/sem.cl" > "$tmp/log" 2>&1 && "$tmp/sem" > "$tmp/out" 2>&1 || { head -40 "$tmp/log" "$tmp/out"; fail "Json program: $*"; }
  diff "$tmp/sem.txt" "$tmp/out" || fail "Json program: $*"
  "$@" -o "$tmp/typed" "$tmp/typed.cl" > "$tmp/log" 2>&1 && "$tmp/typed" > "$tmp/out" 2>&1 || { head -40 "$tmp/log" "$tmp/out"; fail "typed program: $*"; }
  [ "$(cksum < "$tmp/out")" = "1187297519 3064" ] || { tail -30 "$tmp/out"; fail "typed program: $*"; }
}
runs "$clack" build
runs "$clack" build --release
if [ -n "$asan" ]; then
  printf '#!/bin/sh\nexec %s "$@" -fsanitize=address,undefined -fno-sanitize-recover=undefined -g\n' "$cc" > "$tmp/cc-asan"; chmod +x "$tmp/cc-asan"
  CC="$tmp/cc-asan" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-asan" runs "$clack" build
fi
echo "ok   Json and typed JSON, debug, release and sanitizers"

# 3. clack -e
cd "$tmp"; mkdir -p tree/b/c tree/a; touch tree/b/c/z tree/b/y tree/a.txt tree/a/x; ln -s ../b tree/a/loop; ln -s . tree/self
says() { local want=$1; shift; local got; got=$("$clack" -e "$@" 2>&1) || true; [ "$got" = "$want" ] || fail "-e $1: $got"; }
says '"x" 2' 'let v = serde_json::from_str("{\"a\":[1,{\"b\":\"x\"}]}")?; println!("{} {}", v["a"][1]["b"], v["a"].as_array().unwrap().len());'
says '7 1 2' 'let n: i64 = serde_json::from_str("7").unwrap(); let w: Vec<u8> = serde_json::from_str("[1]").unwrap(); let v = serde_json::from_str("[2]").unwrap(); println!("{} {} {}", n, w[0], v[0]);'
says 'EOF while parsing a list at line 1 column 2' 'let e = serde_json::from_str("[1").unwrap_err(); println!("{}", e);'
echo 'fn main() { let v = serde_json::from_str("1").unwrap(); println!("{}", v); }' > strict.cl
if "$clack" check strict.cl > log 2>&1 || ! grep -q CL3003 log; then fail "a file that does not say the type"; fi
says 'tree/a tree/a.txt tree/a/loop tree/a/x tree/b tree/b/c tree/b/c/z tree/b/y tree/self' 'println!("{}", std::fs::walk("tree")?.join(" "));'
says "Err(\"walk directory 'absent': No such file or directory\")" 'println!("{:?}", std::fs::walk("absent"));'
deep=deep; for _ in $(seq 20); do deep=$deep/d/d/d/d/d/d/d/d/d/d/d/d/d; done; mkdir -p "$deep"
says 'true' 'println!("{}", std::fs::walk("deep").unwrap_err().ends_with("folders more than 256 deep"));'
says 'out|err|3|false' 'let r = std::process::sh("echo out; echo err >&2; exit 3"); println!("{}|{}|{}|{}", r.stdout.trim(), r.stderr.trim(), r.code, r.ok);'
echo "ok   -e, walk and sh"

# 4. Times. A view must not cost what a copy does.
cat > "$tmp/bench_typed.cl" <<'CL_END'
use serde::{Serialize, Deserialize};
#[derive(Serialize, Deserialize, Clone)]
struct Rec { id: u64, ts: i64, level: String, message: String, latency: f64, ok: bool, tags: Vec<String> }
fn main() {
    let mut all: Vec<Rec> = Vec::new();
    for i in 0..20000 { all.push(Rec { id: i as u64, ts: 1700000000000 + i as i64, level: "info".to_string(), message: format!("request number {} was served without trouble", i), latency: i as f64 / 8.0, ok: i % 2 == 0, tags: vec!["a".to_string(), "beta".to_string()] }); }
    let mut n = 0usize;
    let t = std::time::monotonic_ns();
    for _ in 0..20 { n += serde_json::to_string(&all).unwrap().len(); }
    let w = std::time::monotonic_ns() - t;
    let s = serde_json::to_string(&all).unwrap();
    let t = std::time::monotonic_ns();
    for _ in 0..20 { let r: Vec<Rec> = serde_json::from_str(&s).unwrap(); n += r.len(); }
    let r = std::time::monotonic_ns() - t;
    println!("bytes {} write_us {} read_us {} n {}", s.len(), w / 20000, r / 20000, n);
}
CL_END
cat > "$tmp/bench_get.cl" <<'CL_END'
fn main() {
    let mut s = String::from("{\"model\":\"m\",\"messages\":[");
    for i in 0..200 { if i > 0 { s.push(','); } s.push_str(&format!("{{\"role\":\"user\",\"content\":\"{}\"}}", "x".repeat(4096))); }
    s.push_str("]}");
    let mut obj = std::json::parse(&s).unwrap();
    let mut n = 0usize;
    let t = std::time::monotonic_ns();
    for i in 0..2000 { let v = obj.get("messages").clone(); n += v.len(); }
    let d = std::time::monotonic_ns() - t;
    println!("bytes {} get_ns {} n {}", s.len(), d / 2000, n);
}
CL_END
for which in ${OLD:+"$OLD"} "$clack"; do for b in typed get; do
  "$which" build --release -o "$tmp/$b" "$tmp/bench_$b.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "bench $b"; }
  best=$(for _ in 1 2 3 4 5; do "$tmp/$b"; done | sort -k4n | head -1); echo "     $("$which" --version) $b: $best"
done; done
ns=$(echo "$best" | sed 's/.*get_ns \([0-9]*\).*/\1/'); [ "$ns" -lt 5000 ] || fail "a copy of 824 KB of Json took $ns ns"
echo "ok   times"
