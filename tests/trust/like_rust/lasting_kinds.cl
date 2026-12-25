use std::fmt;
#[derive(Debug, Clone, Copy, PartialEq)]
struct P { x: f64, y: f64 }
const SHAPE: &[P] = &[P { x: 0.5, y: -1.25 }, P { x: 1e3, y: 2.0 }];
const TABLE: [[u8; 3]; 2] = [[1, 2, 3], [4, 5, 6]];
const MASK: u8 = 1 << 3;
const MASKS: &[u8] = &[MASK, !MASK, MASK | 1, 0xff];
const PAIR: (&str, &[i64]) = ("p", &[-1, i64::MAX, i64::MIN]);
const CH: &[char] = &['a', '\u{1F600}', '\''];
const FLAGS: &[bool] = &[true, false];
const DEEP: &[&[&str]] = &[&["a"], &[], &["b", "c\"\n"]];
const OPTS: &[Option<&[u8]>] = &[Some(b"q"), None];
trait Named { const NAMES: &'static [&'static str]; fn all(&self) -> &'static [&'static str] { Self::NAMES } }
struct A; struct B;
impl Named for A { const NAMES: &'static [&'static str] = &["a1", "a2"]; }
impl Named for B { const NAMES: &'static [&'static str] = &["b1"]; }
fn names<T: Named>(t: &T) -> &'static [&'static str] { t.all() }
struct W(&'static [P]);
impl fmt::Display for W { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { for p in self.0 { write!(f, "<{} {}>", p.x, p.y)?; } Ok(()) } }
fn sum(v: &[u8]) -> u32 { v.iter().map(|b| *b as u32).sum() }
fn keep(out: &mut Vec<&'static [u8]>, n: i32) { if n > 0 { out.push(b"more"); } else { out.push(&TABLE[1]); } }
fn main() {
    println!("{} {:?} {:?}", W(SHAPE), TABLE, MASKS);
    println!("{:?} {:?} {:?} {:?} {:?}", PAIR, CH, FLAGS, DEEP, OPTS);
    println!("{:?} {:?}", names(&A), names(&B));
    println!("{}", sum(&TABLE[1]) + sum(b"\x00\xff"));
    let mut out = Vec::new(); keep(&mut out, 1); keep(&mut out, 0); println!("{:?}", out);
    let t: Vec<std::thread::JoinHandle<usize>> = (0..4).map(|i| std::thread::spawn(move || DEEP[i % 3].len())).collect();
    println!("{:?}", t.into_iter().map(|h| h.join().unwrap()).collect::<Vec<_>>());
    let r: &'static P = &P { x: 1.0, y: 2.0 }; let s = std::thread::spawn(move || r.x + r.y); println!("{}", s.join().unwrap());
    let e: &[String] = &[]; println!("{}", e.len());
}
