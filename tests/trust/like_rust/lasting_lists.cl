use std::collections::HashMap;
#[derive(Debug, Clone, PartialEq)]
enum Kind { Plain, Num(i32), Named { a: u8 } }
#[derive(Debug)]
struct Row { name: &'static str, parts: &'static [&'static str], kind: Kind, n: Option<u16> }
const LABELS: &[(&str, i32)] = &[("one", 1), ("two", 2)];
const ROWS: &[Row] = &[Row { name: "a", parts: &["x", "y"], kind: Kind::Num(3), n: Some(4) }, Row { name: "b", parts: &[], kind: Kind::Named { a: 9 }, n: None }, Row { name: "c", parts: &["z"], kind: Kind::Plain, n: None }];
const FIX: [u8; 4] = [1, 2, 3, 1 + 3];
const BIG: [u16; 300] = [7; 300];
const NEST: &[&[u8]] = &[b"ab", &[1, 2, 3], b""];
const fn twice(n: u32) -> u32 { n * 2 }
const MADE: &[u32] = &[twice(4), twice(5)];
static ST: &[Row] = &[Row { name: "s", parts: &["q"], kind: Kind::Plain, n: Some(1) }];
struct Holder { b: &'static [u8], r: Option<&'static Row> }
impl Holder { const D: &'static [u8] = b"dflt"; fn new(x: bool) -> Self { Holder { b: if x { b"yes" } else { Self::D }, r: if x { ROWS.get(1) } else { ROWS.last() } } } }
fn label(n: i32) -> Option<&'static str> { LABELS.iter().find(|(_, k)| *k == n).map(|(s, _)| *s) }
fn row(n: usize) -> &'static Row { &ROWS[n] }
fn list(n: usize) -> &'static [&'static str] { ROWS[n].parts }
const fn n_of() -> i32 { 5 }
fn three(n: i32) -> &'static [i32] { if n == 0 { return &[9, 8]; } let r: &'static [i32] = &[5, 6, 7]; r }
fn num() -> &'static i32 { &41 }
fn opt() -> &'static Option<i32> { &None }
fn fixed() -> &'static [u8; 4] { &FIX }
fn made() -> &'static [u32] { MADE }
fn main() {
    println!("{:?} {:?}", label(2), label(3));
    println!("{:?} {:?} {:?}", row(0), list(0), list(1));
    println!("{:?} {:?} {:?}", three(0), three(1), num());
    println!("{:?} {:?} {:?}", opt(), fixed(), made());
    println!("{:?} {} {}", NEST, BIG.len(), BIG[299]);
    for h in [Holder::new(true), Holder::new(false)] { println!("{:?} {:?}", h.b, h.r); }
    let mut mine = FIX; mine[0] = 50; println!("{:?} {:?}", mine, FIX);
    let mut v = ROWS[0].kind.clone(); if let Kind::Num(n) = &mut v { *n += 1; } println!("{:?} {:?}", v, ROWS[0].kind);
    let f = |x: bool| -> &'static [u8] { if x { b"closure" } else { b"" } };
    println!("{:?} {}", f(true), f(false).len());
    let mut m: HashMap<&str, &'static [u8]> = HashMap::new(); m.insert("k", b"value"); println!("{:?}", m.get("k").map(|b| b.len()));
    let all: Vec<&'static [u8]> = vec![b"p", b"qq"]; println!("{:?}", all);
    println!("{}", ST[0].parts[0]);
    let owned = b"bytes".to_vec(); println!("{:?} {}", owned, &owned == b"bytes");
    let arr: [u8; 3] = *b"abc"; println!("{:?}", arr);
    for c in b"hi" { print!("{} ", c); } println!();
    let mut w = FIX.to_vec(); w.push(1); let mut s = FIX; s.sort_by(|a, b| b.cmp(a)); println!("{:?} {:?} {:?}", w, s, FIX);
}
