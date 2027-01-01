#!/usr/bin/env bash
# Regressions for Clack 0.10.13:
# - Borrowed receivers/arguments passed to view-returning functions (`gives_views`)
#   snapshot their descriptor without cloning/dropping a temporary copy, preserving
#   left-to-right evaluation order and avoiding use-after-free.
# - Json-taking functions (`reaches_json`), `ensures`-annotated functions, and
#   functions with >32 parameters are excluded from `gives_views` so returned slices
#   are safely owned copies rather than views into mutated Json or dropped params.
set -euo pipefail
clack=${CLACK:-$(cd "$(dirname "$0")/../.." && pwd)/build/clack}
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
export CLACK_CACHE_DIR="$work/cache" ASAN_OPTIONS=detect_leaks=0
cd "$work"
ulimit -c 0

cat << 'CL' > views_uaf.cl
use std::Json;

fn id(n: usize) -> usize { n }
fn pick<'a>(a: &'a str, _b: &'a str) -> &'a str { a }

struct MutLen { n: usize }
impl MutLen {
    fn len(&mut self) -> usize { self.n }
    fn as_str(&mut self) -> &str { "" }
}

struct Named { name: String }

struct WrapJson { j: Json }
impl WrapJson {
    fn keep(&self, t: &str) -> &str {
        change_json(&self.j);
        &t[..3]
    }
}

const PANE_OPTIONS: [&str; 10] = ["a","b","c","d","e","f","g","h","i","j"];

fn churn() {
    let buf: Vec<Vec<u8>> = (0..64).map(|_| vec![0x5a_u8; 1024]).collect();
    drop(buf);
}

fn split_pane_options(stdout: &str, separator: &str) -> Option<[String; 10]> {
    let marker = format!("{separator}\n");
    let parts: Vec<&str> = stdout.splitn(PANE_OPTIONS.len(), marker.as_str()).collect();
    churn();
    let parts: [&str; 10] = parts.try_into().ok()?;
    Some(parts.map(|value| value.strip_suffix('\n').unwrap_or(value).to_string()))
}

fn with_ensures(s: &str, n: usize) -> &str
    requires { n <= s.len() }
    ensures { result.len() == n }
{
    &s[..n]
}

fn take_prefix(s: &str, n: usize) -> &str { &s[..n] }
fn generic_take<T>(s: &str, _x: T) -> &str { &s[..50] }
fn take_with_mut(s: &str, out: &mut Vec<usize>) -> &str {
    out.push(s.len());
    &s[..50]
}
fn take_n(n: usize, s: &str) -> &str { &s[..n] }
fn by_val_str<'a>(a: &'a str, s: String, n: usize) -> &'a str { if s.starts_with("B") { &a[..n] } else { "moved" } }
fn by_val_vec<'a>(a: &'a str, v: Vec<String>, n: usize) -> &'a str { if v[0].starts_with("B") { &a[..n] } else { "moved" } }
fn by_val_struct<'a>(a: &'a str, w: Named, n: usize) -> &'a str { if w.name.starts_with("B") { &a[..n] } else { "moved" } }

fn adv(rest: &mut &str) -> usize {
    *rest = &(*rest)[1..];
    2
}

fn skip_field(rest: &mut &str) -> usize {
    match (*rest).find(',') {
        Some(at) => {
            *rest = &(*rest)[at + 1..];
            at
        }
        None => {
            let n = (*rest).len();
            *rest = "";
            n
        }
    }
}

fn field_head(s: &str, n: usize) -> &str { &s[..n] }

fn make_json() -> Json {
    let j = Json::object();
    j.set("a", Json::str("a".repeat(90)));
    j.set("b", Json::str("b".repeat(90)));
    j
}

fn change_json(j: &Json) -> usize {
    j.set("a", Json::str("z".repeat(90)));
    j.set("b", Json::str("y".repeat(90)));
    j.set("c", Json::str("w".repeat(90)));
    3
}

fn keep_beside_json<'a>(t: &'a str, j: &Json) -> &'a str {
    let _ = change_json(j);
    &t[..3]
}

fn keep_beside_json_swapped<'a>(j: &Json, t: &'a str) -> &'a str {
    let _ = change_json(j);
    &t[..3]
}

fn keep_beside_wrap<'a>(t: &'a str, w: &WrapJson) -> &'a str {
    let _ = change_json(&w.j);
    &t[..3]
}

fn over32(
    _a0: usize, _a1: usize, _a2: usize, _a3: usize, _a4: usize, _a5: usize, _a6: usize, _a7: usize,
    _a8: usize, _a9: usize, _a10: usize, _a11: usize, _a12: usize, _a13: usize, _a14: usize, _a15: usize,
    _a16: usize, _a17: usize, _a18: usize, _a19: usize, _a20: usize, _a21: usize, _a22: usize, _a23: usize,
    _a24: usize, _a25: usize, _a26: usize, _a27: usize, _a28: usize, _a29: usize, _a30: usize, _a31: usize,
    s: &str,
) -> &str {
    &s[..50]
}

fn make_string() -> String {
    let mut s = String::new();
    for i in 0..4 {
        if i > 0 { s.push_str("|"); }
        for _ in 0..100 { s.push('D'); }
    }
    s
}

fn main() {
    let mut dummy = MutLen { n: 1 };
    assert_eq!(dummy.len(), 1);
    assert_eq!(dummy.as_str(), "");

    let mut s = String::new();
    for i in 0..4 {
        if i > 0 { s.push_str("|"); }
        for _ in 0..100 { s.push('A'); }
    }
    let expected_100: String = (0..100).map(|_| 'A').collect();
    let expected_50: String = (0..50).map(|_| 'A').collect();

    // 1. splitn / rsplitn with non-still count, char separator, and .nth()
    let p1: Vec<&str> = s.splitn(id(4), "|").collect();
    churn();
    assert_eq!(p1.len(), 4);
    assert_eq!(p1[0], expected_100.as_str());
    assert_eq!(p1[3], expected_100.as_str());

    let p2: Vec<&str> = s.rsplitn(id(4), "|").collect();
    churn();
    assert_eq!(p2.len(), 4);
    assert_eq!(p2[0], expected_100.as_str());

    let p3: Vec<&str> = s.splitn(id(4), '|').collect();
    churn();
    assert_eq!(p3[1], expected_100.as_str());

    let nth1: &str = s.splitn(id(4), "|").nth(1).unwrap();
    churn();
    assert_eq!(nth1, expected_100.as_str());

    // 2. UltraTerm split_pane_options exact pattern
    let sep = "__ultraterm_pane_options_123456__";
    let uuid = "001ad7ef-98b3-400b-8c08-d0c4f9b39eee";
    let pub_json = format!("{{\"version\":1,\"sessionId\":\"{uuid}\",\"file\":\"/Users/example/.ultraterm/ui-transcripts/{uuid}.jsonl\"}}");
    let stdout = format!("{sep}\n{sep}\ngauss\n{sep}\n{sep}\n{sep}\n{sep}\n{sep}\n{uuid}\n{sep}\n{pub_json}\n{sep}\n");
    let values = split_pane_options(&stdout, sep).expect("ten pane option values");
    assert_eq!(values[2], "gauss");
    assert_eq!(values[7], uuid);
    assert_eq!(values[8], pub_json);

    // 3. strip_prefix / split_once in inner block with non-still arg
    let stripped: &str = { s.strip_prefix(pick("AAAA", "")).unwrap_or(&s) };
    churn();
    assert!(stripped.starts_with("AAAAAAAA"));

    let head_once: &str = { s.split_once(pick("|", ",")).unwrap().0 };
    churn();
    assert_eq!(head_once, expected_100.as_str());

    // 4. User function, generic function, &mut-taking function, and ensures function in inner block
    let u1: &str = { take_prefix(&s, id(50)) };
    churn();
    assert_eq!(u1, expected_50.as_str());

    let u2: &str = { generic_take(&s, id(50)) };
    churn();
    assert_eq!(u2, expected_50.as_str());

    let mut log: Vec<usize> = Vec::new();
    let u3: &str = { take_with_mut(&s, &mut log) };
    churn();
    assert_eq!(u3, expected_50.as_str());
    assert_eq!(log.len(), 1);

    let u4: &str = { with_ensures(&s, id(50)) };
    churn();
    assert_eq!(u4, expected_50.as_str());

    // 5. Over 32 parameters (>31) returning &str
    let u5: &str = {
        over32(0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, &s)
    };
    churn();
    assert_eq!(u5, expected_50.as_str());

    // 6. Temporary String receiver with splitn
    let tmp_parts: Vec<&str> = make_string().splitn(id(4), "|").collect();
    churn();
    assert!(tmp_parts[0].starts_with("DDDDDDDD"));

    // 7. Left-to-right evaluation order for borrowed texts, fields, receivers, parser loop, and scalars
    let a = String::from("aaaa|aaaa");
    let b = String::from("bbbb|bbbb");
    let mut cur: &str = &a;
    assert_eq!(take_prefix(cur, { cur = &b; 3 }), "aaa");
    assert_eq!(cur, "bbbb|bbbb");

    let mut cur2: &str = &a;
    assert_eq!(cur2.strip_prefix({ cur2 = &b; "aa" }), Some("aa|aaaa"));
    assert_eq!(cur2, "bbbb|bbbb");

    let pa = Named { name: String::from("aaaaaa") };
    let pb = Named { name: String::from("bbbbbb") };
    let mut p = &pa;
    assert_eq!(take_prefix(&p.name, { p = &pb; 3 }), "aaa");
    assert_eq!(p.name, "bbbbbb");

    let mut rest: &str = "abcd";
    assert_eq!(take_prefix(rest, adv(&mut rest)), "ab");
    assert_eq!(rest, "bcd");

    let csv = String::from("one,two,three");
    let mut cursor: &str = &csv;
    let mut parsed: Vec<&str> = Vec::new();
    while !cursor.is_empty() {
        parsed.push(field_head(cursor, skip_field(&mut cursor)));
    }
    assert_eq!(parsed.len(), 3);
    assert_eq!(parsed[0], "one");
    assert_eq!(parsed[1], "two");
    assert_eq!(parsed[2], "three");

    let abc = String::from("abcdefghij");
    let mut n: usize = 3;
    let ord = take_n(n, { n = 7; &abc });
    assert_eq!(ord, "abc");
    assert_eq!(n, 7);

    // 8. Json interior mutability alongside view-returning functions
    let j1 = make_json();
    let rj1: &str = { keep_beside_json(j1.get("a").as_str(), &j1) };
    churn();
    assert_eq!(rj1, "aaa");

    let j2 = make_json();
    let rj2: &str = { keep_beside_json_swapped(&j2, j2.get("a").as_str()) };
    churn();
    assert_eq!(rj2, "aaa");

    let wj = WrapJson { j: make_json() };
    let rj3: &str = { keep_beside_wrap(wj.j.get("a").as_str(), &wj) };
    churn();
    assert_eq!(rj3, "aaa");

    let wj2 = WrapJson { j: make_json() };
    let rj4: &str = { wj2.keep(wj2.j.get("a").as_str()) };
    churn();
    assert_eq!(rj4, "aaa");

    let j3 = make_json();
    let rj5: &str = { take_prefix(j3.get("a").as_str(), change_json(&j3)) };
    churn();
    assert_eq!(rj5, "aaa");

    let j4 = make_json();
    let rj6: Vec<&str> = j4.get("a").as_str().splitn(change_json(&j4), "x").collect();
    churn();
    assert_eq!(rj6.len(), 1);
    assert!(rj6[0].starts_with("aaaaaa"));

    // 9. .as_str() and statement-free block forms (matching views.h cut_from)
    let as1: &str = { take_prefix(s.as_str(), id(50)) };
    churn();
    assert_eq!(as1, expected_50.as_str());

    let as2: &str = { take_prefix((&s).as_str(), id(50)) };
    churn();
    assert_eq!(as2, expected_50.as_str());

    let as3: &str = { take_prefix({ s.as_str() }, id(50)) };
    churn();
    assert_eq!(as3, expected_50.as_str());

    let named_s = Named { name: s.clone() };
    let as4: &str = { take_prefix(named_s.name.as_str(), id(50)) };
    churn();
    assert_eq!(as4, expected_50.as_str());

    let vec_s = vec![s.clone()];
    let as5: &str = { take_prefix(vec_s[0].as_str(), id(50)) };
    churn();
    assert_eq!(as5, expected_50.as_str());

    let as6: &str = { s.as_str().strip_prefix(pick("AAAA", "")).unwrap_or(&s) };
    churn();
    assert!(as6.starts_with("AAAAAAAA"));

    let as7: Vec<&str> = s.as_str().splitn(id(4), "|").collect();
    churn();
    assert_eq!(as7[0], expected_100.as_str());

    let as8: &str = { take_prefix({ &s }, id(50)) };
    churn();
    assert_eq!(as8, expected_50.as_str());

    // 10. By-value owned arguments in view-returning functions still preserve move/reassignment order
    let mut o_str: String = "B".repeat(200);
    let bv1 = by_val_str("AAAAAAAA", o_str, { o_str = "C".repeat(200); churn(); 4 });
    assert_eq!(bv1, "AAAA");
    assert!(o_str.starts_with("CCC"));

    let mut o_vec: Vec<String> = vec!["B".repeat(200)];
    let bv2 = by_val_vec("AAAAAAAA", o_vec, { o_vec = vec!["C".repeat(200)]; churn(); 4 });
    assert_eq!(bv2, "AAAA");
    assert!(o_vec[0].starts_with("CCC"));

    let mut o_st = Named { name: "B".repeat(200) };
    let bv3 = by_val_struct("AAAAAAAA", o_st, { o_st = Named { name: "C".repeat(200) }; churn(); 4 });
    assert_eq!(bv3, "AAAA");
    assert!(o_st.name.starts_with("CCC"));

    println!("all views uaf checks passed");
}
CL

asan=""
printf 'int main(void){return 0;}\n' > t.c
if "${CC:-cc}" -fsanitize=address,undefined t.c -o t 2>/dev/null && ./t 2>/dev/null; then
    asan="$work/asan_cc"
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=address,undefined -fno-sanitize=pointer-overflow,nonnull-attribute -g\n' "${CC:-cc}" > "$asan"
    chmod +x "$asan"
fi

for mode in "" "--release" "--release --opt-size"; do
    for cc in "" "$asan"; do
        [ -z "$cc" ] && env "$clack" build --no-cache $mode views_uaf.cl -o views_uaf_bin || env CC="$cc" "$clack" build --no-cache $mode views_uaf.cl -o views_uaf_bin
        out="$(./views_uaf_bin)"
        [ "$out" = "all views uaf checks passed" ] || { echo "FAIL mode='$mode' cc='$cc' got='$out'"; exit 1; }
    done
done

echo 'ok   v0.10.13 fixes (borrowed view snapshot, eval order, Json, ensures, >32 params)'
